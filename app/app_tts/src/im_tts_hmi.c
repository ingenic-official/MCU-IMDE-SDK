/*
 * HMI boundary and playback control plane of the TTS app: the UI <-> app protocol in both directions
 * plus the command-driven playback state machine (play/pause/resume/stop).
 *
 * Inbound: the UI posts an IM_HMI_TYPE_TTS command to the service queue via
 * the typed senders below; the handler runs on the HMI service thread. Lightweight
 * controls and directory browsing are handled directly here; synthesis remains on the algorithm
 * worker. Directory browsing is synchronous and may briefly occupy the HMI service thread.
 * Outbound: small UI messages and browse results share the same UI queue.
 * Session lifecycle (init/deinit) and the worker's terminal state transition stay in im_tts_app.c.
 */
#include <stdio.h>
#include "im_log.h"

#include "hmi_service.h"
#include "im_tts_types.h"
#include "im_tts_app.h"
#include "im_tts_text_select.h"
#include "im_af_player.h"
#include "im_tts_player.h"
#include "im_tts_hmi.h"

/* Commands/events select the payload. HMI owns only its copy, including on send failure. */
int im_tts_app_send_msg_to_ui(im_tts_ui_cmd_t event,
                             const im_tts_ui_msg_t *status,
                             const im_tts_ui_browse_result_t *result)
{
    im_hmi_msg_t msg = {0};

    msg.msg_type = IM_HMI_TYPE_TTS;
    msg.cmd = (uint32_t)event;
    if (msg.cmd > IM_TTS_UI_CMD_BROWSE_ERROR) {
        return -1;
    }
    if (event == IM_TTS_UI_CMD_LIST_READY || event == IM_TTS_UI_CMD_LIST_EMPTY ||
        event == IM_TTS_UI_CMD_DIR_LIST_READY || event == IM_TTS_UI_CMD_DIR_LIST_EMPTY ||
        event == IM_TTS_UI_CMD_SRC_UNAVAILABLE || event == IM_TTS_UI_CMD_BROWSE_ERROR) {
        if (result == NULL) {
            return -1;
        }
        msg.data = (void *)result;
        msg.len = sizeof(*result);
    } else if (event == IM_TTS_UI_CMD_ENGINE_ERROR || event == IM_TTS_UI_CMD_PARAM_APPLIED ||
               event == IM_TTS_UI_CMD_PARAM_ERROR || event == IM_TTS_UI_CMD_ERROR ||
               event == IM_TTS_UI_CMD_PLAY_CONTROL_ERROR) {
        if (status == NULL) {
            return -1;
        }
        msg.data = (void *)status;
        msg.len = sizeof(*status);
    }
    return im_send_message_to_ui(msg) ? 0 : -1;
}

int im_tts_ui_send_msg_to_service(im_tts_app_cmd_t cmd,
                                  const im_tts_app_request_t *request)
{
    im_hmi_msg_t msg = {0};

    msg.msg_type = IM_HMI_TYPE_TTS;
    msg.cmd = (uint32_t)cmd;
    if (msg.cmd > IM_TTS_APP_CMD_DEINIT) {
        return -1;
    }
    if (cmd == IM_TTS_APP_CMD_PLAY || cmd == IM_TTS_APP_CMD_BROWSE) {
        if (request == NULL) {
            return -1;
        }
        msg.data = (void *)request;
        msg.len = sizeof(*request);
    }
    return im_send_msg_to_service(msg) ? 0 : -1;
}

/* Service FIFO barrier: preceding controls/browses are finished before this runs.
 * Joining the worker finishes the other producer. EXIT_APP is therefore enqueued
 * after every old UI result. The UI stays responsive and drains that queue while
 * teardown runs; it must never synchronously wait for us while holding the LVGL lock. */
static void im_tts_hmi_app_deinit(void)
{
    im_tts_app_deinit();
    if (im_tts_app_send_msg_to_ui(IM_TTS_UI_CMD_EXIT_APP, NULL, NULL) == 0) {
        IM_LOGI("tts_app: release barrier queued");
    }
}

/*
 * PLAY: revalidate the path, then publish the file into the single slot the algorithm worker reads.
 * The worker takes over from here; PLAY_STARTED and the terminal event come back from it later.
 */
static void im_tts_hmi_play_start(const im_tts_play_request_t *request)
{
    im_tts_app_ctx_t *app = im_tts_app_get_context();

    /* The path came from the UI; revalidate it against the partition before use. */
    if (!im_tts_path_in_source(request->src, request->path)) {
        im_tts_app_send_msg_to_ui(IM_TTS_UI_CMD_ERROR,
                                 &(im_tts_ui_msg_t){ .result = IM_TTS_ERR_BAD_PATH }, NULL);
        return;
    }
    IM_LOGI("tts_app: play request file=%s", request->path);

    /* Publish the file into the single slot; the worker starts once it sees PLAYING. */
    os_mutex_lock(&app->lock);
    snprintf(app->play_file, sizeof(app->play_file), "%s", request->path);
    app->play_state = IM_TTS_PLAY_PLAYING;
    os_mutex_unlock(&app->lock);
}

/*
 * STOP: publish STOPPING (the worker unwinds the running playback on it) and stop the player so its bounded
 * writes and waits return promptly. PLAY_STOPPED comes from the worker's terminal handler
 * (im_tts_app_thread() in im_tts_app.c) once the playback really ended. A repeat stop while
 * already stopping or idle is ignored.
 */
static void im_tts_hmi_play_stop(void)
{
    im_tts_app_ctx_t *app = im_tts_app_get_context();

    /* Single volatile word: no lock needed; only the pause/resume rollback does a read-modify-write. */
    app->play_state = IM_TTS_PLAY_STOPPING;
    (void)im_af_player_stop(g_im_tts_player.handle);
    IM_LOGI("tts_app: stop requested");
}

/*
 * PAUSE: apply PAUSED as the target so the worker stops feeding at the next check, then ask the player.
 * On failure the previous state is restored.
 */
static void im_tts_hmi_play_pause(void)
{
    im_tts_app_ctx_t *app = im_tts_app_get_context();
    int ret;

    app->play_state = IM_TTS_PLAY_PAUSED;   /* Stop feeding subsequent text segments. */
    ret = im_tts_player_pause();
    if (ret != IM_TTS_ERR_NONE) {
        if (app->play_state == IM_TTS_PLAY_PAUSED) {
            app->play_state = IM_TTS_PLAY_PLAYING;
        }
        im_tts_app_send_msg_to_ui(IM_TTS_UI_CMD_PLAY_CONTROL_ERROR,
                                 &(im_tts_ui_msg_t){ .result = ret }, NULL);
        return;
    }
    /* Publish the visible state only after the player confirms the pause. */
    im_tts_app_send_msg_to_ui(IM_TTS_UI_CMD_PLAY_PAUSED, NULL, NULL);
}

/* RESUME: the mirror of pause; on failure the playback returns to PAUSED. */
static void im_tts_hmi_play_resume(void)
{
    im_tts_app_ctx_t *app = im_tts_app_get_context();

    app->play_state = IM_TTS_PLAY_PLAYING;   /* Target: the worker may feed again. */

    if (im_af_player_resume(g_im_tts_player.handle) != IM_AF_OK) {
        if (app->play_state == IM_TTS_PLAY_PLAYING) {
            app->play_state = IM_TTS_PLAY_PAUSED;   /* Restore: the resume did not take. */
        }
        im_tts_app_send_msg_to_ui(IM_TTS_UI_CMD_PLAY_CONTROL_ERROR,
                                 &(im_tts_ui_msg_t){ .result = IM_TTS_ERR_PLAYER }, NULL);
        return;
    }
    /* IMAF commits resume before returning; EVENT_RESUMED is not guaranteed on every path. */
    g_im_tts_player.paused = false;
    im_tts_app_send_msg_to_ui(IM_TTS_UI_CMD_PLAY_RESUMED, NULL, NULL);
}

static void im_tts_hmi_browse(const im_tts_browse_request_t *request)
{
    int ret;

    /* Browse is independent of synthesis, so it runs here instead of serializing on the worker. */
    ret = im_tts_text_select_browse(request);
    if (ret != 0) {
        /* Report the rejection with the browse identity so the UI clears the right busy flag. */
        im_tts_app_send_msg_to_ui(IM_TTS_UI_CMD_BROWSE_ERROR, NULL,
                                 &(im_tts_ui_browse_result_t){
                                     .result = ret, .browse_id = request->browse_id,
                                     .kind = request->kind, .cursor = request->cursor });
    }
    return;
}

void im_tts_service_hmi_handler(const im_hmi_msg_t *msg)
{
    im_tts_app_ctx_t *app = im_tts_app_get_context();
    const im_tts_app_request_t *request;
    bool request_cmd;

    if (msg == NULL || msg->msg_type != IM_HMI_TYPE_TTS) {
        return;
    }

    /* DEINIT must run even after the UI requested STOP or init failed. */
    if (msg->cmd != IM_TTS_APP_CMD_DEINIT && app->app_state != IM_TTS_APP_RUNNING) {
        return;
    }

    if (msg->cmd > IM_TTS_APP_CMD_DEINIT) {
        IM_LOGW("tts_app: unknown hmi cmd %u", (unsigned)msg->cmd);
        return;
    }
    request_cmd = (msg->cmd == IM_TTS_APP_CMD_PLAY || msg->cmd == IM_TTS_APP_CMD_BROWSE);
    if (request_cmd ? (msg->data == NULL || msg->len != sizeof(*request))
                    : (msg->data != NULL || msg->len != 0u)) {
        IM_LOGW("tts_app: drop malformed request cmd=%u", (unsigned)msg->cmd);
        return;
    }
    request = (const im_tts_app_request_t *)msg->data;

    switch (msg->cmd) {
    case IM_TTS_APP_CMD_DEINIT:
        im_tts_hmi_app_deinit();
        break;
    case IM_TTS_APP_CMD_PLAY:
        im_tts_hmi_play_start(&request->play);
        break;
    case IM_TTS_APP_CMD_PAUSE:
        im_tts_hmi_play_pause();
        break;
    case IM_TTS_APP_CMD_RESUME:
        im_tts_hmi_play_resume();
        break;
    case IM_TTS_APP_CMD_STOP:
        im_tts_hmi_play_stop();
        break;
    case IM_TTS_APP_CMD_BROWSE:
        im_tts_hmi_browse(&request->browse);
        break;
    default:
        break;
    }
}
