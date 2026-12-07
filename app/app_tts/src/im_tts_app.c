/*
 * TTS app runtime: session lifecycle (init/deinit), the playback worker, and the synthesis pump.
 * The HMI boundary - inbound request API, playback state machine, and app -> UI event sender - lives in
 * im_tts_hmi.c; both files share the context declared in im_tts_app.h.
 *
 * Each page session runs one worker thread, which owns the SDK engine and the synthesis/PCM pump. The
 * HMI service thread executes the request handlers in im_tts_hmi.c directly, including the playback
 * state transitions and the player-control calls; this file only settles a playback's terminal outcome.
 */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "im_log.h"

#include <os/semaphore.h>
#include <os/thread.h>
#include "time_statistics.h"

#include "hmi_service.h"
#include "im_tts_alg.h"
#include "im_tts_text_select.h"
#include "im_tts_player.h"
#include "im_tts_app.h"
#include "im_tts_hmi.h"

#define IM_TTS_APP_THREAD_STACK          (256u * 1024u)
#define IM_TTS_PLAYBACK_WAIT_TIMEOUT_MS  60000u
#define IM_TTS_SEGMENT_MAX_BYTES         60u

static im_tts_app_ctx_t g_im_tts_app;

/*
 * Private to this translation unit: the engine/thread lifecycle and the playback's terminal outcome.
 * None of these fields is ever touched by the HMI boundary in im_tts_hmi.c.
 */
typedef struct {
    bool          initialized;         /* mutex/exit semaphore are set up once and reused for every session. */
    semaphore_t   thread_exited;       /* Posted by the app thread just before it deletes itself. */
    int           alg_synth_event;     /* IM_TTS_UI_CMD_* for the terminal event. */
    int           alg_synth_result;
} im_tts_app_internal_t;

static im_tts_app_internal_t g_im_tts_app_internal;

static void im_tts_app_thread(void *arg);

/* ------------------------------------------------------------------ */
/* Public interfaces                                                    */
/* ------------------------------------------------------------------ */

im_tts_app_ctx_t *im_tts_app_get_context(void)
{
    return &g_im_tts_app;
}

/*
 * Start a page session: set up the primitives once, reset the per-session state, and create the
 * playback worker. It loads the engine as its first action; the caller keeps running (the UI
 * shows the loading state) and is told the outcome through ENGINE_READY/ERROR.
 */
int im_tts_app_init(void)
{
    if (g_im_tts_app.app_state != IM_TTS_APP_INIT) {
        /* The UI must finish the RELEASE/RELEASED handshake before starting again. */
        return IM_TTS_ERR_BUSY;
    }
    if (!g_im_tts_app_internal.initialized) {
        os_mutex_init(&g_im_tts_app.lock);
        os_semaphore_init(&g_im_tts_app_internal.thread_exited, 0u);
        g_im_tts_app_internal.initialized = true;
    }

    /* Reset the per-session state; no worker exists yet, so plain writes are enough. */
    g_im_tts_app.play_state = IM_TTS_PLAY_IDLE;
    g_im_tts_app.target_speed = IM_TTS_SPEED_DEFAULT;
    g_im_tts_app.target_tone = 0u;

    if (im_tts_player_init() == IM_TTS_ERR_PLAYER) {
        IM_LOGE("tts_app: player init failed");
        return IM_TTS_ERR_PLAYER;
    }

    /* Publish RUNNING before the worker can start; engine loading happens on the worker. */
    g_im_tts_app.app_state = IM_TTS_APP_RUNNING;

    if (os_thread_create("im_tts_app", IM_TTS_APP_THREAD_STACK, im_tts_app_thread, NULL) == NULL) {
        IM_LOGE("tts_app: create session threads failed");
        im_tts_player_deinit();
        g_im_tts_app.app_state = IM_TTS_APP_INIT;
        return IM_TTS_ERR_ENGINE;
    }
    IM_LOGI("tts_app: session started");
    return 0;
}

/* End the page session: cancel browse, ask the worker to quit, and wait for it to exit. */
int im_tts_app_deinit(void)
{
    if (g_im_tts_app.app_state == IM_TTS_APP_INIT) {
        return 0;
    }
    im_tts_text_select_cancel();
    /* Publish STOP before waiting: player writes/waits and the app thread exit on this state. */
    g_im_tts_app.app_state = IM_TTS_APP_STOP;

    /* Wait for worker cleanup and release the player before marking the session idle. */
    os_semaphore_wait(&g_im_tts_app_internal.thread_exited);
    im_tts_player_deinit();   /* Drop the shared player so the next page re-inits its own config. */
    g_im_tts_app.app_state = IM_TTS_APP_INIT;

    IM_LOGI("tts_app: session deinitialized");
    return 0;
}

/* ------------------------------------------------------------------ */
/* Playback worker (synthesis thread)                                   */
/* ------------------------------------------------------------------ */

/* Apply the latest speed/voice through the SDK before the next segment. Runs on the synthesis thread. */
static void im_tts_alg_apply_params(im_tts_alg_cfg_t *applied_params)
{
    im_tts_alg_cfg_t params = im_tts_alg_get_default_cfg();

    os_mutex_lock(&g_im_tts_app.lock);
    params.speed = g_im_tts_app.target_speed;
    params.tone_id = g_im_tts_app.target_tone;
    os_mutex_unlock(&g_im_tts_app.lock);
    if (params.speed < IM_TTS_SPEED_MIN || params.speed > IM_TTS_SPEED_MAX) {
        params.speed = IM_TTS_SPEED_DEFAULT;
    }
    if (params.speed == applied_params->speed && params.tone_id == applied_params->tone_id) {
        return;
    }

    if (im_tts_alg_set_param(&params) != 0) {
        im_tts_app_send_msg_to_ui(IM_TTS_UI_CMD_PARAM_ERROR,
                                 &(im_tts_ui_msg_t){ .result = IM_TTS_ERR_ENGINE,
                                                     .speed = params.speed,
                                                     .tone_id = params.tone_id }, NULL);
        return;
    }
    /* SDK calls stay outside lock; a newer UI target is compared at the next segment. */
    *applied_params = params;
    im_tts_app_send_msg_to_ui(IM_TTS_UI_CMD_PARAM_APPLIED,
                             &(im_tts_ui_msg_t){ .speed = params.speed,
                                                 .tone_id = params.tone_id }, NULL);
}

/*
 * One playback: read and synthesize text chunks, pump PCM through the alg callback, wait for
 * completion, and hand the terminal outcome to the worker state finalizer. Runs on the app thread.
 */
static void im_tts_app_play_file(uint32_t synth_time_stage, im_tts_alg_cfg_t *applied_params)
{
    const char *play_file = g_im_tts_app.play_file;
    im_tts_text_reader_t reader = {0};
    int event = IM_TTS_UI_CMD_ERROR;
    int result = 0;
    int ret;

    IM_LOGI("tts_app: play file=%s", play_file);

    reader.file = fopen(play_file, "rb");
    if (reader.file == NULL) {
        IM_LOGE("tts_app: open text failed: %s", play_file);
        result = IM_TTS_ERR_OPEN_TEXT;
        goto finish;
    }
    if (im_tts_player_open() != 0) {
        result = IM_TTS_ERR_PLAYER;
        goto finish;
    }
    while (1) {
        uint32_t time_stage = synth_time_stage;
        const char *text;
        size_t seg_len;

        while (g_im_tts_app.play_state == IM_TTS_PLAY_PAUSED &&
               g_im_tts_app.app_state != IM_TTS_APP_STOP) {
            os_msleep(10);
        }
        if (g_im_tts_app.play_state == IM_TTS_PLAY_STOPPING ||
            g_im_tts_app.app_state == IM_TTS_APP_STOP)
            goto finish;
        ret = im_tts_text_read_chunk(&reader, IM_TTS_SEGMENT_MAX_BYTES,
                                     &text, &seg_len);
        if (ret < 0) {
            result = ret;
            goto finish;
        }
        if (ret == 0) {
            break;
        }
        im_tts_alg_apply_params(applied_params);
        /* Wall time includes PCM writes and waits for player buffer space. */
        im_time_stats_start(time_stage);
        ret = im_tts_alg_process(text, seg_len);
        im_time_stats_end(time_stage);
        if (ret != 0) {
            result = (g_im_tts_app.play_state == IM_TTS_PLAY_STOPPING ||
                      g_im_tts_app.app_state == IM_TTS_APP_STOP) ? 0 : ret;
            goto finish;
        }
    }
    if (g_im_tts_app.play_state == IM_TTS_PLAY_STOPPING ||
        g_im_tts_app.app_state == IM_TTS_APP_STOP)
        goto finish;
    ret = im_tts_player_drain(IM_TTS_PLAYBACK_WAIT_TIMEOUT_MS);
    if (ret == 0) {
        event = IM_TTS_UI_CMD_PLAY_COMPLETE;
        IM_LOGI("tts_app: playback complete");
    } else {
        result = ret;
    }

finish:
    im_tts_player_close();
    if (reader.file != NULL) {
        fclose(reader.file);
    }
    /* A user stop overrides any other outcome; judged once here instead of at every step. */
    if (g_im_tts_app.play_state == IM_TTS_PLAY_STOPPING ||
        g_im_tts_app.app_state == IM_TTS_APP_STOP) {
        event = IM_TTS_UI_CMD_PLAY_STOPPED;
        result = 0;
    }
    g_im_tts_app_internal.alg_synth_event = event;
    g_im_tts_app_internal.alg_synth_result = result;
}

/*
 * im_tts_app thread: owns the engine and the PCM pump for one session. It loads the engine first, runs
 * the playbacks published by the HMI service thread, and finally releases the engine before it exits.
 */
static void im_tts_app_thread(void *arg)
{
    int ret;
    int event;
    int result;
    int time_stats_module;
    uint32_t synth_time_stage = 0u;
    im_tts_alg_cfg_t applied_params;

    (void)arg;
    /* No caller joins this session thread; reclaim its OS object on self-delete. */
    os_thread_detach(NULL);

    time_stats_module = im_time_stats_register_module("tts");
    if (time_stats_module >= 0) {
        synth_time_stage = im_time_stats_add_stage((uint16_t)time_stats_module, "synth_play");
    }

    ret = im_tts_alg_init();
    if (ret != 0) {
        /* Engine never came up: report it, then skip the playback loop and go straight to the tail. */
        IM_LOGE("tts_app: engine init failed");
        im_tts_app_send_msg_to_ui(IM_TTS_UI_CMD_ENGINE_ERROR,
                                 &(im_tts_ui_msg_t){ .result = ret }, NULL);
        goto out;
    }
    /* Init applied the SDK defaults; retain this snapshot across files in the same session. */
    applied_params = im_tts_alg_get_default_cfg();
    im_tts_app_send_msg_to_ui(IM_TTS_UI_CMD_ENGINE_READY, NULL, NULL);

    /* Poll idle/error states; a new PLAY request publishes PLAYING. */
    while (g_im_tts_app.app_state == IM_TTS_APP_RUNNING) {
        if (g_im_tts_app.play_state == IM_TTS_PLAY_IDLE ||
            g_im_tts_app.play_state == IM_TTS_PLAY_ERROR) {
            os_msleep(5);
            continue;
        }
        im_tts_app_play_file(synth_time_stage, &applied_params);

        /* Settle playback state and forward the terminal event. */
        event = g_im_tts_app_internal.alg_synth_event;
        result = g_im_tts_app_internal.alg_synth_result;
        g_im_tts_app.play_state = (event == IM_TTS_UI_CMD_ERROR) ? IM_TTS_PLAY_ERROR
                                                           : IM_TTS_PLAY_IDLE;
        IM_LOGI("tts_app: playback finished event=%d result=%d", event, result);
        im_tts_app_send_msg_to_ui(event, &(im_tts_ui_msg_t){ .result = result }, NULL);
    }

out:
    im_tts_alg_deinit();       /* Safe after a failed init: it only tears down what was created. */
    if (time_stats_module >= 0) {
        im_time_stats_unregister_module(time_stats_module);
    }
    IM_LOGI("tts_app: app thread closed");
    os_semaphore_post(&g_im_tts_app_internal.thread_exited);
    os_thread_delete(NULL);
}
