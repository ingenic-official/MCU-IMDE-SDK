/* TTS UI event area: handle buttons, sliders, and HMI events; business state remains in the app. */
#include <stdio.h>
#include <string.h>
#include "im_log.h"
#include "lv_port_lvgl_mutex.h"
#include "ui_common.h"
#include "im_status_bar.h"
#include "im_tts_app.h"
#include "im_tts_hmi.h"
#include "im_af_player.h"
#include "json_utils.h"
#include "im_tts_text_select.h"
#include "im_tts_ui.h"
#include "im_tts_ui_internal.h"

#define IM_TTS_VOLUME_JSON_PATH "/fs/system/volume.json"

/* UI levels 0..10 map to the shared IMAF software output gain percentage. */
static const uint32_t g_im_tts_ui_volume_gain[IM_TTS_VOLUME_MAX + 1u] = {
    0u, 10u, 30u, 50u, 70u, 80u, 90u, 100u, 115u, 130u, 150u
};

static uint32_t im_tts_ui_volume_gain_percent(uint32_t level)
{
    return g_im_tts_ui_volume_gain[level];
}

static bool im_tts_ui_playback_controls_active(void);
static bool im_tts_ui_playback_in_progress(void);
static int im_tts_ui_speed_apply(void);
static void im_tts_ui_speed_commit(void);
static void im_tts_ui_volume_commit(void);

int im_tts_ui_speed_index_from_value(float speed)
{
    int index;
    int best_index = 0;
    float best_diff = 100.0f;

    for (index = 0; index <= IM_TTS_SPEED_STEP_COUNT; index++) {
        float diff = im_tts_ui_speed_value(index) - speed;

        if (diff < 0.0f) {
            diff = -diff;
        }
        if (diff < best_diff) {
            best_diff = diff;
            best_index = index;
        }
    }

    return best_index;
}

void im_tts_ui_tone_event_cb(lv_event_t *e)
{
    im_tts_ui_context_t *ui = im_tts_ui_context();
    im_tts_app_ctx_t *app = im_tts_app_get_context();
    lv_obj_t *dropdown = lv_event_get_target(e);
    char selected[32];

    if (ui->leaving || !im_tts_ui_valid(dropdown) || app->app_state != IM_TTS_APP_RUNNING) {
        return;
    }
    ui->tone_index = lv_dropdown_get_selected(dropdown);
    memset(selected, 0, sizeof(selected));
    lv_dropdown_get_selected_str(dropdown, selected, sizeof(selected));
    os_mutex_lock(&app->lock);
    app->target_tone = ui->tone_index;
    os_mutex_unlock(&app->lock);
    IM_LOGI("im_tts_ui: tone select index=%u name=%s",
           (unsigned)ui->tone_index, selected);
}

void im_tts_ui_main_event_cb(lv_event_t *e)
{
    im_tts_ui_context_t *ui = im_tts_ui_context();

    im_tts_app_request_t request = {0};

    (void)e;

    if (ui->leaving || ui->play_state == IM_TTS_PLAY_STOPPING) {
        return;
    }
    if (ui->play_state == IM_TTS_PLAY_PLAYING ||
        ui->play_state == IM_TTS_PLAY_PAUSED) {
        (void)im_tts_ui_send_msg_to_service(IM_TTS_APP_CMD_STOP, NULL);
        ui->play_state = IM_TTS_PLAY_STOPPING;
        ui->status_id = IM_TTS_TXT_STOPPING;
        im_tts_ui_render();
        return;
    }
    if (ui->play_state != IM_TTS_PLAY_IDLE && ui->play_state != IM_TTS_PLAY_ERROR) {
        return;
    }
    if (ui->selected_path[0] == '\0') {
        ui->status_id = IM_TTS_ERR_NO_SELECTION;
        im_tts_ui_render();
        return;
    }

    /* Flush a slider change whose debounce timer has not fired before the first segment. */
    im_tts_ui_speed_commit();
    request.play.src = ui->src;
    snprintf(request.play.path, sizeof(request.play.path), "%s", ui->selected_path);
    if (im_tts_ui_send_msg_to_service(IM_TTS_APP_CMD_PLAY, &request) != 0) {
        ui->status_id = IM_TTS_TXT_ERR_PLAY;
        im_tts_ui_render();
        return;
    }

    ui->play_state = IM_TTS_PLAY_PLAYING;
    ui->status_id = IM_TTS_TXT_PLAYING;
    im_tts_ui_render();
}

void im_tts_ui_second_event_cb(lv_event_t *e)
{
    im_tts_ui_context_t *ui = im_tts_ui_context();
    im_tts_app_cmd_t cmd;

    (void)e;
    if (ui->leaving) {
        return;
    }
    if (ui->play_state == IM_TTS_PLAY_PLAYING) {
        cmd = IM_TTS_APP_CMD_PAUSE;
    } else if (ui->play_state == IM_TTS_PLAY_PAUSED) {
        cmd = IM_TTS_APP_CMD_RESUME;
    } else {
        return;
    }
    /* Queue acceptance is not playback confirmation; keep the visible state until the reply. */
    if (im_tts_ui_send_msg_to_service(cmd, NULL) != 0) {
        ui->status_id = IM_TTS_ERR_BUSY;
        IM_LOGE("im_tts_ui: queue playback control failed cmd=%d", cmd);
    }
}

static bool im_tts_ui_playback_controls_active(void)
{
    im_tts_ui_context_t *ui = im_tts_ui_context();

    return (ui->play_state == IM_TTS_PLAY_PLAYING ||
            ui->play_state == IM_TTS_PLAY_PAUSED);
}

static bool im_tts_ui_playback_in_progress(void)
{
    im_tts_ui_context_t *ui = im_tts_ui_context();

    return im_tts_ui_playback_controls_active() ||
           ui->play_state == IM_TTS_PLAY_STOPPING;
}



static int im_tts_ui_speed_apply(void)
{
    im_tts_ui_context_t *ui = im_tts_ui_context();
    im_tts_app_ctx_t *app = im_tts_app_get_context();

    if (app->app_state != IM_TTS_APP_RUNNING) {
        return -1;
    }
    os_mutex_lock(&app->lock);
    app->target_speed = im_tts_ui_speed_value(ui->speed_index);
    os_mutex_unlock(&app->lock);
    IM_LOGD("im_tts_ui: speed target idx=%d", ui->speed_index);
    return 0;
}

/* Publish the slider value; on failure restore the last applied value and report it. Shared by the
 * debounce timer and the release event so the two entry points cannot drift apart. */
static void im_tts_ui_speed_commit(void)
{
    im_tts_ui_context_t *ui = im_tts_ui_context();

    if (im_tts_ui_speed_apply() == 0) {
        im_tts_ui_refresh_speed();
        return;
    }
    ui->speed_index = ui->speed_applied_index;
    ui->status_id = IM_TTS_TXT_ERR_PARAM;
    if (im_tts_ui_valid(ui->speed_slider)) {
        lv_slider_set_value(ui->speed_slider, ui->speed_index, LV_ANIM_OFF);
    }
    im_tts_ui_render();
}

void im_tts_ui_speed_timer_cb(lv_timer_t *timer)
{
    im_tts_ui_context_t *ui = im_tts_ui_context();

    (void)timer;

    if (ui->leaving) {
        return;
    }
    if (ui->speed_timer != NULL) {
        lv_timer_pause(ui->speed_timer);
    }
    im_tts_ui_speed_commit();
}

void im_tts_ui_speed_event_cb(lv_event_t *e)
{
    im_tts_ui_context_t *ui = im_tts_ui_context();

    lv_event_code_t code = lv_event_get_code(e);

    if (ui->leaving || !im_tts_ui_valid(ui->speed_slider)) {
        return;
    }

    if (code == LV_EVENT_VALUE_CHANGED) {
        ui->speed_index = (int)lv_slider_get_value(ui->speed_slider);
        /* Update only the speed control; a full-page redraw would amplify preparation stalls. */
        im_tts_ui_refresh_speed();
        if (ui->speed_timer != NULL) {
            lv_timer_reset(ui->speed_timer);
            lv_timer_resume(ui->speed_timer);
        }
        return;
    }
    if (code == LV_EVENT_RELEASED) {
        /* Ensure the final setting is delivered on release. */
        if (ui->speed_timer != NULL) {
            lv_timer_pause(ui->speed_timer);
        }
        ui->speed_index = (int)lv_slider_get_value(ui->speed_slider);
        im_tts_ui_speed_commit();
    }
}

/* The persisted volume becomes the session's starting level. */
void im_tts_ui_volume_restore(void)
{
    im_tts_ui_context_t *ui = im_tts_ui_context();
    cJSON *root = json_load(IM_TTS_VOLUME_JSON_PATH);
    const cJSON *item = cJSON_GetObjectItem(cJSON_GetObjectItem(root, "audio"), "volume_out");
    int gain = cJSON_IsNumber(item) ? item->valueint : 100;
    uint32_t level;

    json_release(root);
    for (level = 0; level < IM_TTS_VOLUME_MAX; level++) {
        int midpoint = (int)(g_im_tts_ui_volume_gain[level] + g_im_tts_ui_volume_gain[level + 1]) / 2;

        if (gain <= midpoint) {
            break;
        }
    }
    ui->volume = level;
    ui->volume_applied = level;
}

/* Persist the accepted level; only called on release, never from the drag path. */
static void im_tts_ui_volume_save(void)
{
    const im_tts_ui_context_t *ui = im_tts_ui_context();
    cJSON *root = json_load(IM_TTS_VOLUME_JSON_PATH);
    cJSON *audio;

    if (root == NULL) {
        IM_LOGE("tts_ui: get volume config failed");
        return;
    }
    audio = cJSON_GetObjectItem(root, "audio");
    if (!cJSON_IsObject(audio)) {
        cJSON_DeleteItemFromObject(root, "audio");
        audio = cJSON_AddObjectToObject(root, "audio");
    }
    if (audio != NULL) {
        cJSON_DeleteItemFromObject(audio, "volume_out");
    }
    if (audio == NULL ||
        cJSON_AddNumberToObject(audio, "volume_out", im_tts_ui_volume_gain_percent(ui->volume_applied)) == NULL ||
        json_save(IM_TTS_VOLUME_JSON_PATH, root) != 0) {
        IM_LOGE("tts_ui: save volume config failed");
    }
    json_release(root);
}

/* The shared player owns the global volume, so the UI applies the slider level directly and keeps
 * the last accepted value only to restore the slider when a call fails. */
int im_tts_ui_volume_apply(void)
{
    im_tts_ui_context_t *ui = im_tts_ui_context();
    uint32_t gain;

    if (ui->volume > IM_TTS_VOLUME_MAX) {
        return -1;
    }
    gain = im_tts_ui_volume_gain_percent(ui->volume);
    if (im_af_player_set_volume(gain) != IM_AF_OK) {
        return -1;
    }
    ui->volume_applied = ui->volume;
    IM_LOGD("im_tts_ui: volume applied %lu gain=%u",
           (unsigned long)ui->volume, (unsigned)gain);
    return 0;
}

/* Deliver the slider level; on failure restore the last accepted value. Shared by the debounce
 * timer and the release event so the two entry points cannot drift apart. */
static void im_tts_ui_volume_commit(void)
{
    im_tts_ui_context_t *ui = im_tts_ui_context();

    if (im_tts_ui_volume_apply() != 0) {
        ui->volume = ui->volume_applied;
        ui->status_id = IM_TTS_TXT_ERR_PARAM;
        if (im_tts_ui_valid(ui->volume_slider)) {
            lv_slider_set_value(ui->volume_slider, (int32_t)ui->volume, LV_ANIM_OFF);
        }
    }
    im_tts_ui_render();
}

void im_tts_ui_volume_timer_cb(lv_timer_t *timer)
{
    im_tts_ui_context_t *ui = im_tts_ui_context();

    (void)timer;

    if (ui->leaving) {
        return;
    }
    if (ui->volume_timer != NULL) {
        lv_timer_pause(ui->volume_timer);
    }
    im_tts_ui_volume_commit();
}

void im_tts_ui_volume_event_cb(lv_event_t *e)
{
    im_tts_ui_context_t *ui = im_tts_ui_context();

    lv_event_code_t code = lv_event_get_code(e);

    if (ui->leaving || !im_tts_ui_valid(ui->volume_slider)) {
        return;
    }
    if (code == LV_EVENT_VALUE_CHANGED) {
        ui->volume = (uint32_t)lv_slider_get_value(ui->volume_slider);
        im_tts_ui_render();
        if (ui->volume_timer != NULL) {
            lv_timer_reset(ui->volume_timer);
            lv_timer_resume(ui->volume_timer);
        }
        return;
    }
    if (code == LV_EVENT_RELEASED) {
        if (ui->volume_timer != NULL) {
            lv_timer_pause(ui->volume_timer);
        }
        ui->volume = (uint32_t)lv_slider_get_value(ui->volume_slider);
        im_tts_ui_volume_commit();
        im_tts_ui_volume_save();
    }
}

static void im_tts_ui_on_list_ready(const im_tts_ui_browse_result_t *evt)
{
    im_tts_ui_context_t *ui = im_tts_ui_context();
    int slot = im_tts_ui_pager_store(&ui->files, evt);

    ui->files_busy = false;
    ui->files_empty = false;
    if (!im_tts_ui_files_show(slot)) {
        ui->status_id = IM_TTS_TXT_ERR_LIST_DISPLAY;
        return;
    }
    if (!im_tts_ui_playback_in_progress()) {
        ui->play_state = IM_TTS_PLAY_IDLE;
        ui->status_id = IM_TTS_TXT_READY;
    }
}

static void im_tts_ui_on_list_empty(const im_tts_ui_browse_result_t *evt)
{
    im_tts_ui_context_t *ui = im_tts_ui_context();

    ui->files_busy = false;
    if (evt->cursor == 0u) {
        im_tts_ui_pager_reset(&ui->files);
        im_tts_ui_files_clear_rows();
        ui->files_empty = true;
        im_tts_ui_set_label_text(ui->count_label, "-");
    } else if (ui->files.view >= 0 && ui->files.valid[ui->files.view] &&
               evt->cursor == (uint32_t)ui->row_count) {
        ui->files.has_more[ui->files.view] = false;
        (void)im_tts_ui_files_show(ui->files.view);
    }
    if (!im_tts_ui_playback_in_progress()) {
        ui->play_state = IM_TTS_PLAY_IDLE;
        ui->status_id = ui->files_empty ? IM_TTS_TXT_LIST_EMPTY : IM_TTS_TXT_READY;
    }
}

static void im_tts_ui_on_dir_list_ready(const im_tts_ui_browse_result_t *evt)
{
    im_tts_ui_context_t *ui = im_tts_ui_context();
    int slot = im_tts_ui_pager_store(&ui->dirs, evt);

    ui->dirs_busy = false;
    ui->dirs_empty = false;
    ui->dir_txt_known = true;
    ui->dir_txt_error = false;
    ui->dir_has_txt = (evt->txt_present != 0);
    im_tts_ui_dirs_show(slot);
}

static void im_tts_ui_on_dir_list_empty(const im_tts_ui_browse_result_t *evt)
{
    im_tts_ui_context_t *ui = im_tts_ui_context();

    ui->dirs_busy = false;
    if (evt->cursor == 0u) {
        im_tts_ui_pager_reset(&ui->dirs);
        im_tts_ui_dirs_clear_rows();
        ui->dirs_empty = true;
    }
    ui->dir_txt_known = true;
    ui->dir_txt_error = false;
    ui->dir_has_txt = (evt->txt_present != 0);
}

static void im_tts_ui_on_src_unavailable(const im_tts_ui_browse_result_t *evt)
{
    im_tts_ui_context_t *ui = im_tts_ui_context();
    bool file_batch = (evt->kind == IM_TTS_BROWSE_FILES);

    ui->files_busy = false;
    ui->dirs_busy = false;
    if (file_batch && evt->cursor == 0u) {
        im_tts_ui_pager_reset(&ui->files);
        im_tts_ui_files_clear_rows();
        ui->files_empty = true;
    }
    if (!file_batch) {
        ui->dir_txt_known = false;
        ui->dir_txt_error = true;
        ui->dir_has_txt = false;
    }
    if (!im_tts_ui_playback_in_progress()) {
        ui->play_state = IM_TTS_PLAY_IDLE;
        ui->status_id = IM_TTS_TXT_SD_UNAVAILABLE;
    }
}

static void im_tts_ui_on_play_started(void)
{
    im_tts_ui_context_t *ui = im_tts_ui_context();

    ui->play_state = IM_TTS_PLAY_PLAYING;
    ui->status_id = IM_TTS_TXT_PLAYING;
}

static void im_tts_ui_on_play_paused(void)
{
    im_tts_ui_context_t *ui = im_tts_ui_context();

    ui->play_state = IM_TTS_PLAY_PAUSED;
    ui->status_id = IM_TTS_TXT_PAUSED;
    IM_LOGI("im_tts_ui: play paused");
}

static void im_tts_ui_on_play_resumed(void)
{
    im_tts_ui_context_t *ui = im_tts_ui_context();

    ui->play_state = IM_TTS_PLAY_PLAYING;
    ui->status_id = IM_TTS_TXT_PLAYING;
    IM_LOGI("im_tts_ui: play resumed");
}

static bool im_tts_ui_on_param_applied(const im_tts_ui_msg_t *evt)
{
    im_tts_ui_context_t *ui = im_tts_ui_context();
    int applied = im_tts_ui_speed_index_from_value(evt->speed);

    ui->speed_applied_index = applied;
    ui->tone_applied_index = evt->tone_id;
    if (applied == ui->speed_index && evt->tone_id == ui->tone_index &&
        ui->status_id == IM_TTS_TXT_ERR_PARAM) {
        ui->status_id = IM_TTS_TXT_READY;
        return true;
    }
    return false;
}

static void im_tts_ui_on_param_error(const im_tts_ui_msg_t *evt)
{
    im_tts_ui_context_t *ui = im_tts_ui_context();
    im_tts_app_ctx_t *app = im_tts_app_get_context();

    /* Keep the existing value matching for replies to earlier selections. */
    if (im_tts_ui_speed_index_from_value(evt->speed) != ui->speed_index ||
        evt->tone_id != ui->tone_index) {
        return;
    }
    /* Keep the direct target consistent with the existing UI rollback. */
    ui->speed_index = ui->speed_applied_index;
    ui->tone_index = ui->tone_applied_index;
    os_mutex_lock(&app->lock);
    app->target_speed = im_tts_ui_speed_value(ui->speed_index);
    app->target_tone = ui->tone_index;
    os_mutex_unlock(&app->lock);
    if (im_tts_ui_valid(ui->speed_slider)) {
        lv_slider_set_value(ui->speed_slider, ui->speed_index, LV_ANIM_OFF);
    }
    if (im_tts_ui_valid(ui->tone_dd)) {
        lv_dropdown_set_selected(ui->tone_dd, ui->tone_index);
    }
    ui->status_id = IM_TTS_TXT_ERR_PARAM;
    IM_LOGE("im_tts_ui: parameter apply failed result=%d", evt->result);
}

static void im_tts_ui_on_engine_ready(void)
{
    im_tts_ui_context_t *ui = im_tts_ui_context();

    ui->engine_state = IM_TTS_ENGINE_READY;
    IM_LOGI("im_tts_ui: engine ready");
    if (ui->play_state == IM_TTS_PLAY_IDLE) {
        ui->status_id = IM_TTS_TXT_ENGINE_READY;
    }
}

static void im_tts_ui_on_engine_error(const im_tts_ui_msg_t *evt)
{
    im_tts_ui_context_t *ui = im_tts_ui_context();

    ui->engine_state = IM_TTS_ENGINE_ERROR;
    IM_LOGE("im_tts_ui: engine prepare failed result=%d", evt->result);
    if (ui->play_state != IM_TTS_PLAY_PLAYING) {
        ui->play_state = IM_TTS_PLAY_IDLE;
        ui->status_id = evt->result < 0 ? evt->result : IM_TTS_TXT_ERR_PLAY;
    }
}

static void im_tts_ui_on_play_complete(void)
{
    im_tts_ui_context_t *ui = im_tts_ui_context();

    ui->play_state = IM_TTS_PLAY_IDLE;
    ui->status_id = IM_TTS_TXT_COMPLETE;
}

static void im_tts_ui_on_play_stopped(void)
{
    im_tts_ui_context_t *ui = im_tts_ui_context();

    ui->play_state = IM_TTS_PLAY_IDLE;
    ui->status_id = IM_TTS_TXT_STOPPED;
}

static void im_tts_ui_on_play_control_error(const im_tts_ui_msg_t *evt)
{
    im_tts_ui_context_t *ui = im_tts_ui_context();

    /* The UI still shows the last confirmed state, so a rejection needs no visual rollback. */
    ui->status_id = evt->result < 0 ? evt->result : IM_TTS_TXT_ERR_PLAY;
    IM_LOGE("im_tts_ui: playback control failed ret=%d state=%d",
           evt->result, (int)ui->play_state);
}

static void im_tts_ui_on_error(const im_tts_ui_msg_t *evt)
{
    im_tts_ui_context_t *ui = im_tts_ui_context();

    /* A playback error does not clear the text-browse area. */
    ui->play_state = IM_TTS_PLAY_ERROR;
    ui->status_id = evt->result < 0 ? evt->result : IM_TTS_TXT_ERR_PLAY;
}

static void im_tts_ui_on_browse_error(const im_tts_ui_browse_result_t *evt)
{
    im_tts_ui_context_t *ui = im_tts_ui_context();
    bool file_batch = (evt->kind == IM_TTS_BROWSE_FILES);

    if (file_batch) {
        ui->files_busy = false;
    } else {
        ui->dirs_busy = false;
        ui->dir_txt_known = false;
        ui->dir_txt_error = true;
        ui->dir_has_txt = false;
    }
    if (file_batch && evt->cursor == 0u) {
        im_tts_ui_pager_reset(&ui->files);
        im_tts_ui_files_clear_rows();
        ui->files_empty = true;
    }
    if (!im_tts_ui_playback_in_progress()) {
        ui->play_state = IM_TTS_PLAY_ERROR;
        ui->status_id = evt->result < 0 ? evt->result : IM_TTS_TXT_ERR_PLAY;
    }
}

void im_tts_ui_hmi_handler(const im_hmi_msg_t *msg)
{
    im_tts_ui_context_t *ui = im_tts_ui_context();

    const im_tts_ui_msg_t *status;
    const im_tts_ui_browse_result_t *browse;
    uint32_t payload_len = 0u;
    bool browse_event;
    bool file_batch;
    bool redraw = true;

    if (msg == NULL || msg->msg_type != IM_HMI_TYPE_TTS) {
        return;
    }

    /* Classify once for both payload validation and stale browse filtering. */
    if (msg->cmd > IM_TTS_UI_CMD_BROWSE_ERROR) {
        IM_LOGW("im_tts_ui: unknown ui message cmd=%u", (unsigned)msg->cmd);
        return;
    }
    browse_event = (msg->cmd == IM_TTS_UI_CMD_LIST_READY || msg->cmd == IM_TTS_UI_CMD_LIST_EMPTY ||
                    msg->cmd == IM_TTS_UI_CMD_DIR_LIST_READY || msg->cmd == IM_TTS_UI_CMD_DIR_LIST_EMPTY ||
                    msg->cmd == IM_TTS_UI_CMD_SRC_UNAVAILABLE || msg->cmd == IM_TTS_UI_CMD_BROWSE_ERROR);
    if (browse_event) {
        payload_len = sizeof(*browse);
    } else if (msg->cmd == IM_TTS_UI_CMD_ENGINE_ERROR || msg->cmd == IM_TTS_UI_CMD_PARAM_APPLIED ||
               msg->cmd == IM_TTS_UI_CMD_PARAM_ERROR || msg->cmd == IM_TTS_UI_CMD_ERROR ||
               msg->cmd == IM_TTS_UI_CMD_PLAY_CONTROL_ERROR) {
        payload_len = sizeof(*status);
    }
    if (msg->len != payload_len ||
        (payload_len == 0u ? msg->data != NULL : msg->data == NULL)) {
        IM_LOGW("im_tts_ui: drop malformed ui message cmd=%u len=%u",
                (unsigned)msg->cmd, (unsigned)msg->len);
        return;
    }
    /* A payload-free marker follows all old results in the same UI queue. */
    if (msg->cmd == IM_TTS_UI_CMD_EXIT_APP) {
        lv_port_lvgl_mutex_lock();
        if (ui->leaving && ui->release_queued) {
            ui->released = true;
        }
        lv_port_lvgl_mutex_unlock();
        return;
    }
    status = (const im_tts_ui_msg_t *)msg->data;
    browse = (const im_tts_ui_browse_result_t *)msg->data;
    /* Use the same lock as LVGL updates to validate page lifetime and prevent late events from touching old widgets. */
    lv_port_lvgl_mutex_lock();
    if (ui->leaving || !im_tts_ui_valid(ui->page)) {
        lv_port_lvgl_mutex_unlock();
        return;
    }

    if (browse_event) {
        file_batch = (browse->kind == IM_TTS_BROWSE_FILES);
        /* Accept only the current browse job's result; discard all old batches. */
        if (file_batch) {
            if (browse->browse_id != ui->files_browse_id) {
                lv_port_lvgl_mutex_unlock();
                return;
            }
        } else {
            if (browse->browse_id != ui->dirs_browse_id || !ui->dir_open) {
                lv_port_lvgl_mutex_unlock();
                return;
            }
        }
    }

    switch (msg->cmd) {
    case IM_TTS_UI_CMD_LIST_READY:
        im_tts_ui_on_list_ready(browse);
        break;
    case IM_TTS_UI_CMD_LIST_EMPTY:
        im_tts_ui_on_list_empty(browse);
        break;
    case IM_TTS_UI_CMD_DIR_LIST_READY:
        im_tts_ui_on_dir_list_ready(browse);
        break;
    case IM_TTS_UI_CMD_DIR_LIST_EMPTY:
        im_tts_ui_on_dir_list_empty(browse);
        break;
    case IM_TTS_UI_CMD_SRC_UNAVAILABLE:
        im_tts_ui_on_src_unavailable(browse);
        break;
    case IM_TTS_UI_CMD_PLAY_STARTED:
        redraw = (ui->play_state == IM_TTS_PLAY_PLAYING &&
                  ui->status_id != IM_TTS_TXT_PLAYING);
        if (redraw) {
            im_tts_ui_on_play_started();
        }
        break;
    case IM_TTS_UI_CMD_PLAY_PAUSED:
        redraw = (ui->play_state == IM_TTS_PLAY_PLAYING);
        if (redraw) {
            im_tts_ui_on_play_paused();
        }
        break;
    case IM_TTS_UI_CMD_PLAY_RESUMED:
        redraw = (ui->play_state == IM_TTS_PLAY_PAUSED);
        if (redraw) {
            im_tts_ui_on_play_resumed();
        }
        break;
    case IM_TTS_UI_CMD_PARAM_APPLIED:
        redraw = im_tts_ui_on_param_applied(status);
        break;
    case IM_TTS_UI_CMD_PARAM_ERROR:
        im_tts_ui_on_param_error(status);
        break;
    case IM_TTS_UI_CMD_ENGINE_READY:
        im_tts_ui_on_engine_ready();
        break;
    case IM_TTS_UI_CMD_ENGINE_ERROR:
        im_tts_ui_on_engine_error(status);
        break;
    case IM_TTS_UI_CMD_PLAY_COMPLETE:
        im_tts_ui_on_play_complete();
        break;
    case IM_TTS_UI_CMD_PLAY_STOPPED:
        im_tts_ui_on_play_stopped();
        break;
    case IM_TTS_UI_CMD_PLAY_CONTROL_ERROR:
        im_tts_ui_on_play_control_error(status);
        redraw = false;
        break;
    case IM_TTS_UI_CMD_ERROR:
        im_tts_ui_on_error(status);
        break;
    case IM_TTS_UI_CMD_BROWSE_ERROR:
        im_tts_ui_on_browse_error(browse);
        break;
    default:
        redraw = false;
        break;
    }
    if (redraw) {
        im_tts_ui_render();
    }

    lv_port_lvgl_mutex_unlock();
}
