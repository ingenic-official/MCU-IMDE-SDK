/*
 * TTS PCM stream adapter for the shared IMAF player.
 *
 * IMAF is a process-wide service shared with the audio/face applications. Nothing initializes it at
 * boot, so this module brings it up in im_tts_player_init() (called from im_tts_app_init())
 * and keeps it resident for the page session; im_tts_player_deinit() tears it down on leave.
 */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include "im_log.h"

#include <os/thread.h>

#include "im_af_player.h"
#include "im_tts_player.h"
#include "im_tts_app.h"
#include "im_tts_types.h"

#define IM_TTS_PLAYER_SAMPLE_RATE       16000u
#define IM_TTS_PLAYER_CHANNELS          1u
#define IM_TTS_PLAYER_BITS_PER_SAMPLE  16u
#define IM_TTS_PLAYER_BUFFER_MS         800u
#define IM_TTS_PLAYER_START_MS          200u
#define IM_TTS_PLAYER_RESUME_MS         100u
#define IM_TTS_PLAYER_WRITE_TIMEOUT_MS  20u
#define IM_TTS_PLAYER_WRITE_CHUNK       4096u
#define IM_TTS_PLAYER_STATE_WAIT_MS     300u
#define IM_TTS_PLAYER_WAIT_STEP_MS      10u

/*
 * The single player context. The type and the extern declaration live in im_tts_player.h; 'handle' is
 * written by the synthesis thread in open()/close() and only read by the control thread while a job is
 * running, so it needs no extra lock.
 */
im_tts_player_ctx_t g_im_tts_player = {
    .handle = IM_AF_PLAYER_INVALID_HANDLE,
};

/* Fixed per-session configuration, prepared by init and reused by every open. */
static im_af_player_stream_cfg_t g_im_tts_player_stream_cfg;
static im_af_player_task_cfg_t g_im_tts_player_task_cfg;
static bool g_im_tts_player_config_ready;

/* 16 kHz/mono/16-bit output; shared by the one-time service init and every per-job stream. */
static const im_af_pcm_format_t g_im_tts_player_format = {
    .sample_rate_hz = IM_TTS_PLAYER_SAMPLE_RATE,
    .channels = IM_TTS_PLAYER_CHANNELS,
    .bits_per_sample = IM_TTS_PLAYER_BITS_PER_SAMPLE,
    .sample_format = IM_AF_SAMPLE_S16LE,
};

static void im_tts_player_event_cb(im_af_player_handle_t handle,
                                   im_af_player_event_t event,
                                   void *user_data)
{
    im_tts_player_ctx_t *ctx = (im_tts_player_ctx_t *)user_data;

    (void)handle;
    if (ctx == NULL) {
        return;
    }
    switch (event) {
    case IM_AF_PLAYER_EVENT_COMPLETE:
        ctx->complete = true;
        break;
    case IM_AF_PLAYER_EVENT_PAUSED:
        ctx->paused = true;
        break;
    case IM_AF_PLAYER_EVENT_RESUMED:
        ctx->paused = false;
        break;
    case IM_AF_PLAYER_EVENT_STOPPED:
    case IM_AF_PLAYER_EVENT_ERROR:
        ctx->error = true;
        break;
    default:
        break;
    }
}

/* Cancellation is owned by the app; PAUSED still permits writes for the current segment. */
static bool im_tts_get_app_ctx(void)
{
    const im_tts_app_ctx_t *app = im_tts_app_get_context();

    return app->play_state == IM_TTS_PLAY_STOPPING || app->app_state == IM_TTS_APP_STOP;
}

/*
 * Wait until *flag reaches 'want'. When pause_friendly is set, time spent paused
 * does not consume the budget. Returns 0 on success, BUSY when stopped, AUDIO on a
 * player error, and TIMEOUT when the deadline expires.
 */
static int im_tts_player_wait_flag(const volatile bool *flag, bool want,
                                   uint32_t timeout_ms, bool pause_friendly)
{
    uint32_t idle_ms = 0u;

    while (idle_ms < timeout_ms) {
        if (*flag == want) {
            return IM_TTS_ERR_NONE;
        }
        if (im_tts_get_app_ctx()) {
            return IM_TTS_ERR_BUSY;
        }
        if (g_im_tts_player.error) {
            return IM_TTS_ERR_PLAYER;
        }
        if (pause_friendly && g_im_tts_player.paused) {
            idle_ms = 0u;
        } else {
            idle_ms += IM_TTS_PLAYER_WAIT_STEP_MS;
        }
        os_msleep(IM_TTS_PLAYER_WAIT_STEP_MS);
    }
    return *flag == want ? IM_TTS_ERR_NONE : IM_TTS_ERR_TIMEOUT;
}

/*
 * Prepare TTS stream/task configuration even when another app already initialized IMAF.
 * Bring up the shared service only if needed; repeated init does not open a stream or reset playback.
 * Returns IM_TTS_ERR_NONE on success, IM_TTS_ERR_PLAYER on configuration or service-init failure.
 */
int im_tts_player_init(void)
{
    im_af_player_cfg_t player_cfg;
    int ret;

    g_im_tts_player_config_ready = false;
    ret = im_af_player_stream_cfg_set_default(&g_im_tts_player_stream_cfg);
    if (ret != IM_AF_OK) {
        return IM_TTS_ERR_PLAYER;
    }
    g_im_tts_player_stream_cfg.pcm_input_format = g_im_tts_player_format;
    g_im_tts_player_stream_cfg.start_threshold_ms = IM_TTS_PLAYER_START_MS;
    g_im_tts_player_stream_cfg.resume_threshold_ms = IM_TTS_PLAYER_RESUME_MS;
    g_im_tts_player_stream_cfg.overflow_policy = IM_AF_PLAYER_OVERFLOW_BLOCK;
    g_im_tts_player_stream_cfg.underflow_policy = IM_AF_PLAYER_UNDERFLOW_WAIT;

    ret = im_af_player_task_cfg_set_default(&g_im_tts_player_task_cfg);
    if (ret != IM_AF_OK) {
        return IM_TTS_ERR_PLAYER;
    }
    g_im_tts_player_task_cfg.name = "tts_app";
    g_im_tts_player_task_cfg.pri = IM_AF_PLAYER_PRI_HIGH;
    g_im_tts_player_task_cfg.auto_start = true;   /* open_stream starts the worker for us. */
    g_im_tts_player_task_cfg.auto_close = true;   /* IMAF releases the task on complete/stop/error. */
    g_im_tts_player_task_cfg.event_cb = im_tts_player_event_cb;
    g_im_tts_player_task_cfg.user_data = &g_im_tts_player;

    g_im_tts_player_config_ready = true;

    if (im_af_player_is_initialized()) {
        return IM_TTS_ERR_NONE;
    }
    ret = im_af_player_cfg_default(&player_cfg);
    if (ret != IM_AF_OK) {
        return IM_TTS_ERR_PLAYER;
    }
    player_cfg.output_format = g_im_tts_player_format;
    player_cfg.stream_buffer_ms = IM_TTS_PLAYER_BUFFER_MS;
    player_cfg.stream_start_threshold_ms = IM_TTS_PLAYER_START_MS;
    ret = im_af_player_init(&player_cfg);
    if (ret != IM_AF_OK) {
        IM_LOGE("tts_app: IMAF init failed ret=%d", ret);
        return IM_TTS_ERR_PLAYER;
    }
    IM_LOGI("tts_app: IMAF player initialized by tts");
    return IM_TTS_ERR_NONE;
}

int im_tts_player_open(void)
{
    im_af_player_handle_t handle = IM_AF_PLAYER_INVALID_HANDLE;
    int ret;

    if (!g_im_tts_player_config_ready) {
        return IM_TTS_ERR_PLAYER;
    }
    g_im_tts_player.complete = false;
    g_im_tts_player.error = false;
    g_im_tts_player.paused = false;
    g_im_tts_player.handle = IM_AF_PLAYER_INVALID_HANDLE;

    ret = im_af_player_open_stream(&g_im_tts_player_stream_cfg,
                                    &g_im_tts_player_task_cfg, &handle);
    if (ret != IM_AF_OK) {
        IM_LOGE("tts_app: IMAF open stream failed ret=%d", ret);
        return IM_TTS_ERR_PLAYER;
    }
    g_im_tts_player.handle = handle;
    return IM_TTS_ERR_NONE;
}

int im_tts_player_write(const int16_t *samples, uint32_t sample_count)
{
    uint32_t done = 0u;

    if (samples == NULL || sample_count == 0u) {
        return IM_TTS_ERR_NONE;
    }
    if (im_tts_get_app_ctx()) {
        return IM_TTS_ERR_PLAYER;
    }

    while (done < sample_count) {
        uint32_t chunk = sample_count - done;
        uint32_t bytes;
        int ret;

        if (chunk > IM_TTS_PLAYER_WRITE_CHUNK) {
            chunk = IM_TTS_PLAYER_WRITE_CHUNK;
        }
        bytes = chunk * (uint32_t)sizeof(samples[0]);
        while (!im_tts_get_app_ctx()) {
            ret = im_af_player_write(g_im_tts_player.handle, samples + done, bytes,
                                     IM_TTS_PLAYER_WRITE_TIMEOUT_MS);
            if (ret == (int)bytes) {
                break;
            }
            if (ret == IM_AF_ERR_NOT_READY || ret == IM_AF_ERR_TIMEOUT ||
                ret == IM_AF_ERR_OVERFLOW) {
                continue;
            }
            g_im_tts_player.error = true;
            IM_LOGE("tts_app: IMAF PCM write failed ret=%d", ret);
            return IM_TTS_ERR_PLAYER;
        }
        if (im_tts_get_app_ctx()) {
            return IM_TTS_ERR_PLAYER;
        }
        done += chunk;
    }
    return IM_TTS_ERR_NONE;
}

/* Mark end-of-stream and wait for the queued PCM to finish playing. */
int im_tts_player_drain(uint32_t timeout_ms)
{
    if (im_af_player_set_eos(g_im_tts_player.handle) != IM_AF_OK) {
        return IM_TTS_ERR_PLAYER;
    }
    return im_tts_player_wait_flag(&g_im_tts_player.complete, true,
                                   timeout_ms, true);
}

int im_tts_player_pause(void)
{
    im_af_player_task_state_t state;
    int ret;

    ret = im_af_player_get_state(g_im_tts_player.handle, &state);
    if (ret != IM_AF_OK) {
        return IM_TTS_ERR_PLAYER;
    }
    if (state != IM_AF_PLAYER_RUNNING &&
        state != IM_AF_PLAYER_PAUSED) {
        return IM_TTS_ERR_BUSY;
    }

    ret = im_af_player_pause(g_im_tts_player.handle);
    if (ret != IM_AF_OK) {
        return ret == IM_AF_ERR_BAD_STATE
                   ? IM_TTS_ERR_BUSY : IM_TTS_ERR_PLAYER;
    }
    ret = im_tts_player_wait_flag(&g_im_tts_player.paused, true,
                                  IM_TTS_PLAYER_STATE_WAIT_MS, false);
    return ret == IM_TTS_ERR_TIMEOUT ? IM_TTS_ERR_BUSY : ret;
}

int im_tts_player_close(void)
{
    im_af_player_handle_t handle = g_im_tts_player.handle;

    g_im_tts_player.handle = IM_AF_PLAYER_INVALID_HANDLE;
    /* App init must succeed before playback or teardown can call close. */
    /* IMAF treats invalid and already auto-closed handles as successfully closed. */
    (void)im_af_player_close(handle);
    return IM_TTS_ERR_NONE;
}

/*
 * Release the shared player service when the page session ends. The stream task is already closed
 * by then, so this only tears the service down; the next page owner initializes it with its own
 * configuration, matching how the audio and face applications manage the same service.
 */
void im_tts_player_deinit(void)
{
    int ret;

    g_im_tts_player_config_ready = false;

    ret = im_af_player_deinit();
    if (ret != IM_AF_OK) {
        IM_LOGE("tts_app: IMAF deinit failed ret=%d", ret);
    }
}
