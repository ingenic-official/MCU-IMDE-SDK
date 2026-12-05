/* TTS UI main page: create widgets, maintain page state, and convert user actions into app requests. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "im_log.h"
#include "lv_port_lvgl_mutex.h"
#include "ui_common.h"
#include "im_status_bar.h"
#include "im_tts_app.h"
#include "im_tts_hmi.h"
#include "im_tts_text_select.h"
#include "im_tts_ui.h"
#include "im_tts_ui_internal.h"

static const char *const g_speed_labels[IM_TTS_UI_SPEED_MARK_COUNT] = {
    "0.75×", "1.0×", "1.25×", "1.5×", "1.75×", "2.0×"
};

static const char *const g_tone_options[2] = {
    "女声\n男声",
    "Female\nMale"
};

static const char *const g_texts[IM_TTS_TXT_MAX][2] = {
    [IM_TTS_TXT_TITLE]              = {"文本朗读", "Text Reader"},
    [IM_TTS_TXT_SOURCE]             = {"存储来源", "Storage"},
    [IM_TTS_TXT_CHOOSE_DIR]         = {"选择目录", "Folder"},
    [IM_TTS_TXT_FILES]              = {"文本文件", "Text files"},
    [IM_TTS_TXT_SELECTED]           = {"已选择:", "Selected: "},
    [IM_TTS_TXT_NONE]               = {"未选择", "None"},
    [IM_TTS_TXT_READY]              = {"待播放", "Ready"},
    [IM_TTS_TXT_STARTING]           = {"正在启动...", "Starting..."},
    [IM_TTS_TXT_PLAYING]            = {"正在朗读", "Playing"},
    [IM_TTS_TXT_PAUSING]            = {"正在暂停...", "Pausing..."},
    [IM_TTS_TXT_PAUSED]             = {"已暂停", "Paused"},
    [IM_TTS_TXT_RESUMING]           = {"正在继续...", "Resuming..."},
    [IM_TTS_TXT_STOPPING]           = {"正在停止...", "Stopping..."},
    [IM_TTS_TXT_STOPPED]            = {"已停止", "Stopped"},
    [IM_TTS_TXT_COMPLETE]           = {"播放完成", "Finished"},
    [IM_TTS_TXT_ENGINE_LOADING]     = {"正在准备引擎...", "Preparing engine..."},
    [IM_TTS_TXT_ENGINE_READY]       = {"引擎就绪", "Engine ready"},
    [IM_TTS_TXT_ENGINE_ERROR]       = {"引擎准备失败", "Engine preparation failed"},
    [IM_TTS_TXT_LOADING]            = {"正在读取...", "Loading..."},
    [IM_TTS_TXT_LIST_EMPTY]         = {"此目录没有 TXT 文件", "No TXT files in this folder"},
    [IM_TTS_TXT_ERR_LIST_DISPLAY]   = {"文件列表显示失败", "Cannot display file list"},
    [IM_TTS_TXT_DIR_EMPTY]          = {"此目录没有子目录", "No subfolders here"},
    [IM_TTS_TXT_DIR_TXT_CHECKING]   = {"正在检查 TXT 文件...", "Checking TXT files..."},
    [IM_TTS_TXT_DIR_TXT_FOUND]      = {"包含 TXT 文件", "TXT files found"},
    [IM_TTS_TXT_DIR_TXT_NONE]       = {"没有 TXT 文件", "No TXT files"},
    [IM_TTS_TXT_DIR_TXT_ERROR]      = {"TXT 文件检查失败", "Cannot check TXT files"},
    [IM_TTS_TXT_SD_UNAVAILABLE]     = {"SD 不可用", "SD unavailable"},
    [IM_TTS_TXT_LOAD_NEXT]          = {"加载下一批...", "Load next batch..."},
    [IM_TTS_TXT_LOAD_PREV]          = {"加载上一批...", "Load previous batch..."},
    [IM_TTS_TXT_RANGE_MORE]         = {"第 %u-%u 项", "%u-%u"},
    [IM_TTS_TXT_RANGE_TOTAL]        = {"共 %u 项", "%u items"},
    [IM_TTS_TXT_PLAY]               = {"开始播放", "Start"},
    [IM_TTS_TXT_STOP]               = {"停止", "Stop"},
    [IM_TTS_TXT_PAUSE]              = {"暂停", "Pause"},
    [IM_TTS_TXT_RESUME]             = {"继续", "Resume"},
    [IM_TTS_TXT_SPEED]              = {"语速", "Speed"},
    [IM_TTS_TXT_VOLUME]             = {"音量", "Volume"},
    [IM_TTS_TXT_TONE]               = {"音色", "Tone"},
    [IM_TTS_TXT_DIR_TITLE]          = {"选择目录", "Choose folder"},
    [IM_TTS_TXT_DIR_UP]             = {"上一级", "Parent folder"},
    [IM_TTS_TXT_DIR_CANCEL]         = {"取消", "Cancel"},
    [IM_TTS_TXT_DIR_CONFIRM]        = {"使用此目录", "Use this folder"},
    [IM_TTS_TXT_ERR_PARAM]          = {"参数设置失败", "Parameter change failed"},
    [IM_TTS_TXT_ERR_PLAY]           = {"播放失败", "Playback failed"},
};


/* Shared errors are indexed by -result; holes fall back to playback failure. */
static const char *const g_error_texts[][2] = {
    [-IM_TTS_ERR_OPEN_TEXT]        = {"文本读取失败", "Cannot read the text file"},
    [-IM_TTS_ERR_NO_FILE]          = {"文本读取失败", "Cannot read the text file"},
    [-IM_TTS_ERR_TEXT_EMPTY]       = {"文本为空", "Text is empty"},
    [-IM_TTS_ERR_TEXT_INVALID]     = {"文本格式不支持", "Unsupported text encoding"},
    [-IM_TTS_ERR_NAME_TOO_LONG]    = {"文件名过长", "File name too long"},
    [-IM_TTS_ERR_OPEN_DIR]         = {"目录不可用", "Folder unavailable"},
    [-IM_TTS_ERR_BAD_PATH]         = {"路径无效", "Invalid path"},
    [-IM_TTS_ERR_PLAYER]           = {"音频输出失败", "Audio output failed"},
    [-IM_TTS_ERR_ENGINE]           = {"TTS 合成失败", "TTS synthesis failed"},
    [-IM_TTS_ERR_BUSY]             = {"有任务未完成", "Another task is still running"},
    [-IM_TTS_ERR_NO_SELECTION]     = {"请先选择文件", "Select a file first"},
    [-IM_TTS_ERR_NOT_READY]        = {"引擎未就绪", "Engine not ready"},
    [-IM_TTS_ERR_TIMEOUT]          = {"播放超时", "Playback timed out"},
};

static im_tts_ui_context_t g_im_tts_ui = {
    .src = IM_TTS_SRC_FROM_FLASH,
    .play_state = IM_TTS_PLAY_IDLE,
    .engine_state = IM_TTS_ENGINE_LOADING,
    .lang = IM_TTS_UI_LANG_ZH,
    .status_id = IM_TTS_TXT_LOADING,
    .speed_index = IM_TTS_UI_SPEED_DEFAULT_INDEX,
    .speed_applied_index = IM_TTS_UI_SPEED_DEFAULT_INDEX,
    .volume = IM_TTS_VOLUME_DEFAULT,
    .volume_applied = IM_TTS_VOLUME_DEFAULT,
    .tone_index = 0u,
    .tone_applied_index = 0u,
    .leaving = false,
    .released = true,
};

im_tts_ui_context_t *im_tts_ui_context(void) {
    return &g_im_tts_ui;
}

bool im_tts_ui_browse_allowed(void)
{
    im_tts_ui_context_t *ui = im_tts_ui_context();

    /* Prepare the next text during playback; while STOPPING, avoid changing page selection during cleanup. */
    return !ui->leaving && ui->play_state != IM_TTS_PLAY_STOPPING;
}

const char *im_tts_ui_speed_label(int index) {
    if (index < 0 || index >= IM_TTS_UI_SPEED_MARK_COUNT) {
        return "";
    }
    return g_speed_labels[index];
}

static void im_tts_ui_format_speed(int index, char *buf, size_t buf_size)
{
    int hundredths;

    if (index < 0) {
        index = 0;
    } else if (index > IM_TTS_SPEED_STEP_COUNT) {
        index = IM_TTS_SPEED_STEP_COUNT;
    }
    hundredths = (int)(IM_TTS_SPEED_MIN * 100.0f + 0.5f) +
                 (index * (int)(IM_TTS_SPEED_STEP * 100.0f + 0.5f));
    if ((hundredths % 10) == 0) {
        snprintf(buf, buf_size, "%d.%d×", hundredths / 100,
                 (hundredths / 10) % 10);
    } else {
        snprintf(buf, buf_size, "%d.%02d×", hundredths / 100,
                 hundredths % 100);
    }
}

static void im_tts_ui_cleanup(void);
static void im_tts_ui_leave_session(bool return_home);
static void im_tts_ui_delete_event_cb(lv_event_t *e);
static void im_tts_ui_back_event_cb(lv_event_t *e);
static void im_tts_ui_lang_event_cb(lv_event_t *e);
static void im_tts_ui_build_toolbar(lv_obj_t *parent);
static void im_tts_ui_build_source(lv_obj_t *parent);
static void im_tts_ui_build_settings(lv_obj_t *parent);
static void im_tts_ui_build_controls(lv_obj_t *parent);
static void im_tts_ui_build_widgets(lv_obj_t *page);

const char *im_tts_ui_text(int id)
{
    im_tts_ui_context_t *ui = im_tts_ui_context();

    if (id < 0) {
        /* Validate the error code before using its magnitude as an array index. */
        if (id > -(int)(sizeof(g_error_texts) / sizeof(g_error_texts[0])) &&
            g_error_texts[-id][ui->lang] != NULL) {
            return g_error_texts[-id][ui->lang];
        }
        return g_texts[IM_TTS_TXT_ERR_PLAY][ui->lang];
    }
    if (id >= IM_TTS_TXT_MAX || g_texts[id][ui->lang] == NULL) {
        return "";
    }
    return g_texts[id][ui->lang];
}

bool im_tts_ui_valid(lv_obj_t *obj)
{
    return (obj != NULL) && lv_obj_is_valid(obj);
}

lv_obj_t *im_tts_ui_label(lv_obj_t *parent, const char *text)
{
    lv_obj_t *label = lv_label_create(parent);

    lv_label_set_text(label, text);
    lv_obj_set_style_text_font(label, &jz_ui_font_16, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(IM_TTS_UI_COLOR_TEXT), 0);
    return label;
}

lv_obj_t *im_tts_ui_row(lv_obj_t *parent, lv_coord_t height)
{
    lv_obj_t *row = lv_obj_create(parent);

    lv_obj_set_width(row, lv_pct(100));
    lv_obj_set_height(row, height);
    lv_obj_set_style_pad_all(row, 0, 0);
    lv_obj_set_style_border_width(row, 0, 0);
    lv_obj_set_style_radius(row, 0, 0);
    lv_obj_set_style_bg_opa(row, LV_OPA_0, 0);
    lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);
    return row;
}

lv_obj_t *im_tts_ui_button(lv_obj_t *parent, const char *text,
                               lv_coord_t width, lv_coord_t height,
                               lv_event_cb_t cb, lv_obj_t **out_label)
{
    lv_obj_t *btn = lv_btn_create(parent);
    lv_obj_t *label;

    if (width > 0) {
        lv_obj_set_width(btn, width);
    }
    lv_obj_set_height(btn, height);
    lv_obj_set_style_radius(btn, 6, 0);
    lv_obj_set_style_bg_color(btn, lv_color_hex(IM_TTS_UI_COLOR_PRIMARY), 0);
    lv_obj_set_style_shadow_width(btn, 0, 0);
    lv_obj_set_style_pad_all(btn, 4, 0);
    if (cb != NULL) {
        lv_obj_add_event_cb(btn, cb, LV_EVENT_CLICKED, NULL);
    }

    label = lv_label_create(btn);
    lv_label_set_text(label, text);
    lv_obj_set_style_text_font(label, &jz_ui_font_16, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(0xffffff), 0);
    lv_obj_center(label);

    if (out_label != NULL) {
        *out_label = label;
    }
    return btn;
}

void im_tts_ui_set_label_text(lv_obj_t *label, const char *text)
{
    const char *current;

    if (!im_tts_ui_valid(label)) {
        return;
    }
    current = lv_label_get_text(label);
    if (text != NULL && current != NULL && strcmp(current, text) == 0) {
        return;
    }
    lv_label_set_text(label, text);
}

lv_obj_t *im_tts_ui_list_row(lv_obj_t *parent, bool with_dot,
                                 lv_event_cb_t cb, const void *user_data,
                                 lv_obj_t **out_label)
{
    lv_obj_t *row = lv_btn_create(parent);
    lv_obj_t *label;

    lv_obj_set_width(row, lv_pct(100));
    lv_obj_set_height(row, IM_TTS_UI_LIST_ROW_H);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_all(row, 6, 0);
    lv_obj_set_style_pad_column(row, 10, 0);
    lv_obj_set_style_radius(row, 5, 0);
    lv_obj_set_style_bg_opa(row, LV_OPA_0, 0);
    lv_obj_set_style_shadow_width(row, 0, 0);
    lv_obj_set_style_border_width(row, 0, 0);
    lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);
    if (cb != NULL) {
        lv_obj_add_event_cb(row, cb, LV_EVENT_CLICKED, (void *)user_data);
    }

    if (with_dot) {
        lv_obj_t *dot = lv_obj_create(row);

        lv_obj_set_size(dot, 16, 16);
        lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_border_width(dot, 2, 0);
        lv_obj_set_style_border_color(dot, lv_color_hex(0xaebfce), 0);
        lv_obj_set_style_bg_opa(dot, LV_OPA_0, 0);
        lv_obj_set_style_pad_all(dot, 0, 0);
        lv_obj_clear_flag(dot, LV_OBJ_FLAG_SCROLLABLE);
    }

    label = im_tts_ui_label(row, "");
    lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
    lv_obj_set_flex_grow(label, 1);
    if (out_label != NULL) {
        *out_label = label;
    }
    return row;
}

void im_tts_ui_highlight(lv_obj_t *row)
{
    im_tts_ui_context_t *ui = im_tts_ui_context();

    lv_obj_t *dot;

    if (im_tts_ui_valid(ui->selected_row)) {
        lv_obj_set_style_bg_opa(ui->selected_row, LV_OPA_0, 0);
        dot = lv_obj_get_child(ui->selected_row, 0);
        if (dot != NULL) {
            lv_obj_set_style_bg_opa(dot, LV_OPA_0, 0);
        }
    }
    ui->selected_row = row;
    if (im_tts_ui_valid(row)) {
        lv_obj_set_style_bg_opa(row, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(row, lv_color_hex(IM_TTS_UI_COLOR_SELECT), 0);
        dot = lv_obj_get_child(row, 0);
        if (dot != NULL) {
            lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
            lv_obj_set_style_bg_color(dot, lv_color_hex(IM_TTS_UI_COLOR_PRIMARY), 0);
        }
    }
}

static void im_tts_ui_render_source(void) {
    im_tts_ui_context_t *ui = im_tts_ui_context();

    /* Title and language buttons. */
    im_tts_ui_set_label_text(ui->title, im_tts_ui_text(IM_TTS_TXT_TITLE));
    if (im_tts_ui_valid(ui->lang_zh) && im_tts_ui_valid(ui->lang_en)) {
        lv_obj_set_style_text_color(ui->lang_zh,
                                    lv_color_hex(ui->lang == IM_TTS_UI_LANG_ZH ?
                                                 IM_TTS_UI_COLOR_PRIMARY : IM_TTS_UI_COLOR_MUTED), 0);
        lv_obj_set_style_text_color(ui->lang_en,
                                    lv_color_hex(ui->lang == IM_TTS_UI_LANG_EN ?
                                                 IM_TTS_UI_COLOR_PRIMARY : IM_TTS_UI_COLOR_MUTED), 0);
    }

    /* Source and confirmed directory: the displayed path and browse directory share one state. */
    im_tts_ui_set_label_text(ui->source_label, im_tts_ui_text(IM_TTS_TXT_SOURCE));
    if (im_tts_ui_valid(ui->source_dd)) {
        lv_dropdown_set_selected(ui->source_dd, (uint16_t)ui->src);
    }
    im_tts_ui_set_label_text(ui->path_label, ui->files_dir);
    im_tts_ui_set_label_text(ui->dir_btn_label, im_tts_ui_text(IM_TTS_TXT_CHOOSE_DIR));
    im_tts_ui_set_label_text(ui->files_label, im_tts_ui_text(IM_TTS_TXT_FILES));

    if (im_tts_ui_valid(ui->count_label)) {
        if (ui->files_busy) {
            lv_label_set_text(ui->count_label, im_tts_ui_text(IM_TTS_TXT_LOADING));
        } else if (ui->files.view < 0 || !ui->files.valid[ui->files.view]) {
            lv_label_set_text(ui->count_label, "-");
        }
        /* Other cases are filled with range text by im_tts_ui_files_show. */
    }
}

static void im_tts_ui_render_status(void) {
    im_tts_ui_context_t *ui = im_tts_ui_context();

    /* Selected item, status, and voice selector area. */
    im_tts_ui_set_label_text(ui->selected_label, im_tts_ui_text(IM_TTS_TXT_SELECTED));
    im_tts_ui_set_label_text(ui->selected_value,
                          ui->selected_name[0] != '\0' ?
                          ui->selected_name : im_tts_ui_text(IM_TTS_TXT_NONE));

    /*
     * Status text priority: parameter error > playing > engine loading/error > browse/playback results.
     * Engine state is independent of playback state; loading must not make the UI appear startable.
     */
    if (ui->status_id == IM_TTS_TXT_ERR_PARAM) {
        im_tts_ui_set_label_text(ui->state_label, im_tts_ui_text(ui->status_id));
    } else if (ui->play_state == IM_TTS_PLAY_PLAYING) {
        im_tts_ui_set_label_text(ui->state_label, im_tts_ui_text(IM_TTS_TXT_PLAYING));
    } else if (ui->play_state == IM_TTS_PLAY_PAUSED) {
        im_tts_ui_set_label_text(ui->state_label, im_tts_ui_text(IM_TTS_TXT_PAUSED));
    } else if (ui->play_state == IM_TTS_PLAY_STOPPING) {
        im_tts_ui_set_label_text(ui->state_label, im_tts_ui_text(IM_TTS_TXT_STOPPING));
    } else if (ui->engine_state == IM_TTS_ENGINE_LOADING) {
        im_tts_ui_set_label_text(ui->state_label,
                              im_tts_ui_text(IM_TTS_TXT_ENGINE_LOADING));
    } else if (ui->engine_state == IM_TTS_ENGINE_ERROR) {
        im_tts_ui_set_label_text(ui->state_label,
                              im_tts_ui_text(IM_TTS_TXT_ENGINE_ERROR));
    } else if (ui->engine_state == IM_TTS_ENGINE_READY &&
               (ui->status_id == IM_TTS_TXT_READY ||
                ui->status_id == IM_TTS_TXT_LIST_EMPTY)) {
        im_tts_ui_set_label_text(ui->state_label,
                              im_tts_ui_text(IM_TTS_TXT_ENGINE_READY));
    } else {
        im_tts_ui_set_label_text(ui->state_label, im_tts_ui_text(ui->status_id));
    }
    im_tts_ui_set_label_text(ui->tone_label, im_tts_ui_text(IM_TTS_TXT_TONE));
    if (im_tts_ui_valid(ui->tone_dd)) {
        lv_dropdown_set_selected(ui->tone_dd, ui->tone_index);
    }
}

static void im_tts_ui_render_play(void) {
    im_tts_ui_context_t *ui = im_tts_ui_context();
    bool can_edit = (ui->play_state == IM_TTS_PLAY_IDLE || ui->play_state == IM_TTS_PLAY_ERROR);
    bool active = (ui->play_state == IM_TTS_PLAY_PLAYING ||
                    ui->play_state == IM_TTS_PLAY_PAUSED);
    bool stopping = (ui->play_state == IM_TTS_PLAY_STOPPING);
    bool can_play = can_edit && (ui->engine_state == IM_TTS_ENGINE_READY) &&
                    (ui->selected_path[0] != '\0');

    /* Primary button: shared by start/stop; change text/color only and keep its size stable. */
    if (im_tts_ui_valid(ui->main_btn)) {
        if (stopping) {
            im_tts_ui_set_label_text(ui->main_label, im_tts_ui_text(IM_TTS_TXT_STOPPING));
            lv_obj_set_style_bg_color(ui->main_btn, lv_color_hex(IM_TTS_UI_COLOR_STOP), 0);
            lv_obj_add_state(ui->main_btn, LV_STATE_DISABLED);
        } else if (active) {
            im_tts_ui_set_label_text(ui->main_label, im_tts_ui_text(IM_TTS_TXT_STOP));
            lv_obj_set_style_bg_color(ui->main_btn, lv_color_hex(IM_TTS_UI_COLOR_STOP), 0);
            lv_obj_clear_state(ui->main_btn, LV_STATE_DISABLED);
        } else {
            im_tts_ui_set_label_text(ui->main_label, im_tts_ui_text(IM_TTS_TXT_PLAY));
            lv_obj_set_style_bg_color(ui->main_btn, lv_color_hex(IM_TTS_UI_COLOR_PRIMARY), 0);
            if (can_play) {
                lv_obj_clear_state(ui->main_btn, LV_STATE_DISABLED);
            } else {
                lv_obj_add_state(ui->main_btn, LV_STATE_DISABLED);
            }
        }
    }
}

static void im_tts_ui_render_pause(void) {
    im_tts_ui_context_t *ui = im_tts_ui_context();

    /*
     * Secondary button: pause while playing and resume while paused; disable it in transition
     * and other states. Change its label only after control-layer confirmation; do not show resume early.
     */
    if (im_tts_ui_valid(ui->second_btn)) {
        if (ui->play_state == IM_TTS_PLAY_PLAYING) {
            im_tts_ui_set_label_text(ui->second_label, im_tts_ui_text(IM_TTS_TXT_PAUSE));
            lv_obj_clear_state(ui->second_btn, LV_STATE_DISABLED);
        } else if (ui->play_state == IM_TTS_PLAY_PAUSED) {
            im_tts_ui_set_label_text(ui->second_label, im_tts_ui_text(IM_TTS_TXT_RESUME));
            lv_obj_clear_state(ui->second_btn, LV_STATE_DISABLED);
        } else {
            im_tts_ui_set_label_text(ui->second_label, im_tts_ui_text(IM_TTS_TXT_PAUSE));
            lv_obj_add_state(ui->second_btn, LV_STATE_DISABLED);
        }
    }
}

static void im_tts_ui_render_speed(void) {
    im_tts_ui_context_t *ui = im_tts_ui_context();
    char speed_text[16];
    int nearest_mark;
    int i;

    /* Speed immediately reflects the user's choice; playback confirmation is only for background synchronization. */
    im_tts_ui_set_label_text(ui->speed_label, im_tts_ui_text(IM_TTS_TXT_SPEED));
    im_tts_ui_format_speed(ui->speed_index, speed_text, sizeof(speed_text));
    im_tts_ui_set_label_text(ui->speed_value, speed_text);
    if (im_tts_ui_valid(ui->speed_slider)) {
        lv_obj_clear_state(ui->speed_slider, LV_STATE_DISABLED);
        if ((int)lv_slider_get_value(ui->speed_slider) != ui->speed_index) {
            lv_slider_set_value(ui->speed_slider, ui->speed_index, LV_ANIM_OFF);
        }
        nearest_mark = (ui->speed_index + (IM_TTS_UI_SPEED_MARK_STEP / 2)) /
                       IM_TTS_UI_SPEED_MARK_STEP;
        if (nearest_mark >= IM_TTS_UI_SPEED_MARK_COUNT) {
            nearest_mark = IM_TTS_UI_SPEED_MARK_COUNT - 1;
        }
        for (i = 0; i < IM_TTS_UI_SPEED_MARK_COUNT && i < IM_TTS_UI_ROW_POOL; i++) {
            if (im_tts_ui_valid(ui->speed_ticks[i])) {
                lv_obj_set_style_text_color(ui->speed_ticks[i],
                                            lv_color_hex(i == nearest_mark ?
                                                         0x2a63ad : 0x7890a6), 0);
            }
        }
    }
}

static void im_tts_ui_render_volume(void) {
    im_tts_ui_context_t *ui = im_tts_ui_context();

    /* Match the settings page: ten selectable levels plus mute at level zero. */
    im_tts_ui_set_label_text(ui->volume_label, im_tts_ui_text(IM_TTS_TXT_VOLUME));
    if (im_tts_ui_valid(ui->volume_value)) {
        char text[16];

        snprintf(text, sizeof(text), "%u/10", (unsigned)ui->volume);
        lv_label_set_text(ui->volume_value, text);
    }
    if (im_tts_ui_valid(ui->volume_slider)) {
        lv_obj_clear_state(ui->volume_slider, LV_STATE_DISABLED);
        if ((uint32_t)lv_slider_get_value(ui->volume_slider) != ui->volume) {
            lv_slider_set_value(ui->volume_slider, (int32_t)ui->volume, LV_ANIM_OFF);
        }
    }
}

static void im_tts_ui_render_browse_controls(void) {
    im_tts_ui_context_t *ui = im_tts_ui_context();
    bool browse_allowed = im_tts_ui_browse_allowed();
    int i;

    /* Continue browsing and preselecting the next text during playback; lock it during stop cleanup and page exit. */
    if (im_tts_ui_valid(ui->source_dd)) {
        if (browse_allowed) {
            lv_obj_clear_state(ui->source_dd, LV_STATE_DISABLED);
        } else {
            lv_obj_add_state(ui->source_dd, LV_STATE_DISABLED);
        }
    }
    if (im_tts_ui_valid(ui->dir_btn)) {
        if (browse_allowed) {
            lv_obj_clear_state(ui->dir_btn, LV_STATE_DISABLED);
        } else {
            lv_obj_add_state(ui->dir_btn, LV_STATE_DISABLED);
        }
    }
    for (i = 0; i < ui->row_count; i++) {
        if (!im_tts_ui_valid(ui->rows[i].obj)) {
            continue;
        }
        if (browse_allowed) {
            lv_obj_clear_state(ui->rows[i].obj, LV_STATE_DISABLED);
        } else {
            lv_obj_add_state(ui->rows[i].obj, LV_STATE_DISABLED);
        }
    }
    for (i = 0; i < ui->dir_row_count && i < IM_TTS_UI_ROW_POOL; i++) {
        if (im_tts_ui_valid(ui->dir_rows[i])) {
            if (browse_allowed) {
                lv_obj_clear_state(ui->dir_rows[i], LV_STATE_DISABLED);
            } else {
                lv_obj_add_state(ui->dir_rows[i], LV_STATE_DISABLED);
            }
        }
    }
}

static void im_tts_ui_render_empty_lists(void) {
    im_tts_ui_context_t *ui = im_tts_ui_context();

    /* Empty-directory message: show it only for a real empty result, never hide an error as "no subdirectories". */
    if (im_tts_ui_valid(ui->list_empty)) {
        if (ui->files_empty && !ui->files_busy) {
            lv_obj_clear_flag(ui->list_empty, LV_OBJ_FLAG_HIDDEN);
            lv_label_set_text(ui->list_empty,
                              ui->status_id == IM_TTS_TXT_SD_UNAVAILABLE ?
                              im_tts_ui_text(IM_TTS_TXT_SD_UNAVAILABLE) :
                              im_tts_ui_text(IM_TTS_TXT_LIST_EMPTY));
        } else {
            lv_obj_add_flag(ui->list_empty, LV_OBJ_FLAG_HIDDEN);
            lv_label_set_text(ui->list_empty, im_tts_ui_text(IM_TTS_TXT_LIST_EMPTY));
        }
    }
    if (im_tts_ui_valid(ui->dir_list_empty)) {
        lv_label_set_text(ui->dir_list_empty, im_tts_ui_text(IM_TTS_TXT_DIR_EMPTY));
        if (ui->dirs_empty && !ui->dirs_busy) {
            lv_obj_clear_flag(ui->dir_list_empty, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(ui->dir_list_empty, LV_OBJ_FLAG_HIDDEN);
        }
    }
}

static void im_tts_ui_render_directory(void) {
    im_tts_ui_context_t *ui = im_tts_ui_context();
    bool dir_at_root = (strcmp(ui->dir_candidate, im_tts_source_root(ui->src)) == 0);

    /* Popup: candidate path, parent availability, and confirmation always reflect the current candidate directory. */
    if (im_tts_ui_valid(ui->dir_dialog)) {
        if (ui->dir_open) {
            lv_obj_clear_flag(ui->dir_dialog, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(ui->dir_dialog, LV_OBJ_FLAG_HIDDEN);
        }
    }
    im_tts_ui_set_label_text(ui->dir_candidate_label, ui->dir_candidate);
    im_tts_ui_set_label_text(ui->dir_title_label, im_tts_ui_text(IM_TTS_TXT_DIR_TITLE));
    im_tts_ui_set_label_text(ui->dir_up_label, im_tts_ui_text(IM_TTS_TXT_DIR_UP));
    if (ui->dir_txt_error) {
        im_tts_ui_set_label_text(ui->dir_txt_status_label,
                                 im_tts_ui_text(IM_TTS_TXT_DIR_TXT_ERROR));
    } else if (!ui->dir_txt_known) {
        im_tts_ui_set_label_text(ui->dir_txt_status_label,
                                 im_tts_ui_text(IM_TTS_TXT_DIR_TXT_CHECKING));
    } else if (!ui->dir_has_txt) {
        im_tts_ui_set_label_text(ui->dir_txt_status_label,
                                 im_tts_ui_text(IM_TTS_TXT_DIR_TXT_NONE));
    } else {
        im_tts_ui_set_label_text(ui->dir_txt_status_label,
                                 im_tts_ui_text(IM_TTS_TXT_DIR_TXT_FOUND));
    }
    if (im_tts_ui_valid(ui->dir_up_btn)) {
        if (dir_at_root || !ui->dir_open) {
            lv_obj_add_state(ui->dir_up_btn, LV_STATE_DISABLED);
        } else {
            lv_obj_clear_state(ui->dir_up_btn, LV_STATE_DISABLED);
        }
    }
}

void im_tts_ui_render(void) {
    if (!im_tts_ui_valid(im_tts_ui_context()->page)) {
        return;
    }
    im_tts_ui_render_source();
    im_tts_ui_render_status();
    im_tts_ui_render_play();
    im_tts_ui_render_pause();
    im_tts_ui_render_speed();
    im_tts_ui_render_volume();
    im_tts_ui_render_browse_controls();
    im_tts_ui_render_empty_lists();
    im_tts_ui_render_directory();
}

/* Dragging the speed slider redraws only the speed controls, not the whole page. */
void im_tts_ui_refresh_speed(void)
{
    if (!im_tts_ui_valid(im_tts_ui_context()->page)) {
        return;
    }
    im_tts_ui_render_speed();
}

/* Voice options change with language; refresh them separately, outside the high-frequency state redraw path. */
void im_tts_ui_refresh_tone_options(void)
{
    im_tts_ui_context_t *ui = im_tts_ui_context();

    if (!im_tts_ui_valid(ui->tone_dd)) {
        return;
    }
    lv_dropdown_set_options(ui->tone_dd, g_tone_options[ui->lang]);
    lv_dropdown_set_selected(ui->tone_dd, ui->tone_index);
}

static void im_tts_ui_cleanup(void)
{
    im_tts_ui_context_t *ui = im_tts_ui_context();

    /* Cancel timers on page exit so callbacks cannot target deleted widgets. */
    if (ui->speed_timer != NULL) {
        lv_timer_del(ui->speed_timer);
        ui->speed_timer = NULL;
    }
    if (ui->volume_timer != NULL) {
        lv_timer_del(ui->volume_timer);
        ui->volume_timer = NULL;
    }
    ui->page = NULL;
    ui->title = NULL;
    ui->lang_zh = NULL;
    ui->lang_en = NULL;
    ui->source_label = NULL;
    ui->source_dd = NULL;
    ui->path_label = NULL;
    ui->dir_btn = NULL;
    ui->dir_btn_label = NULL;
    ui->files_label = NULL;
    ui->count_label = NULL;
    ui->list = NULL;
    ui->list_empty = NULL;
    ui->selected_label = NULL;
    ui->selected_value = NULL;
    ui->state_label = NULL;
    ui->tone_dd = NULL;
    ui->tone_label = NULL;
    ui->main_btn = NULL;
    ui->main_label = NULL;
    ui->second_btn = NULL;
    ui->second_label = NULL;
    ui->speed_label = NULL;
    ui->speed_value = NULL;
    ui->speed_slider = NULL;
    memset(ui->speed_ticks, 0, sizeof(ui->speed_ticks));
    ui->volume_label = NULL;
    ui->volume_slider = NULL;
    ui->volume_value = NULL;
    ui->dir_dialog = NULL;
    ui->dir_title_label = NULL;
    ui->dir_candidate_label = NULL;
    ui->dir_txt_status_label = NULL;
    ui->dir_up_btn = NULL;
    ui->dir_up_label = NULL;
    ui->dir_list = NULL;
    ui->dir_list_empty = NULL;

    free(ui->rows);
    ui->rows = NULL;
    memset(ui->dir_rows, 0, sizeof(ui->dir_rows));
    memset(ui->dir_row_names, 0, sizeof(ui->dir_row_names));
    ui->row_next = NULL;
    ui->dir_row_prev = NULL;
    ui->dir_row_next = NULL;
    ui->row_count = 0;
    ui->row_capacity = 0;
    ui->files_updating = false;
    ui->dir_row_count = 0;
    ui->selected_row = NULL;
    ui->selected_name[0] = '\0';
    ui->selected_path[0] = '\0';
    ui->dir_open = false;
    ui->dir_txt_known = false;
    ui->dir_txt_error = false;
    ui->dir_has_txt = false;
}

/* Runs on the LVGL thread; never waits for either HMI consumer. */
static void im_tts_ui_release_timer_cb(lv_timer_t *timer)
{
    im_tts_ui_context_t *ui = im_tts_ui_context();
    bool return_home;

    if (!ui->leaving) {
        lv_timer_pause(timer);
        return;
    }
    if (!ui->release_queued) {
        ui->release_queued = (im_tts_ui_send_msg_to_service(IM_TTS_APP_CMD_DEINIT, NULL) == 0);
    }
    if (!ui->released) {
        return;
    }

    return_home = ui->return_home;
    ui->release_timer = NULL;
    lv_timer_del(timer);
    im_tts_ui_cleanup();
    if (return_home) {
        ui_switch_page(PAGE_MAIN);
        ui_set_page(NULL, PAGE_TTS);
    }
    IM_LOGI("tts_ui: release confirmed, page can reopen");
}

static void im_tts_ui_leave_session(bool return_home)
{
    im_tts_ui_context_t *ui = im_tts_ui_context();
    im_tts_app_ctx_t *app = im_tts_app_get_context();

    if (ui->leaving) {
        return;
    }
    ui->leaving = true;
    /* Keep INIT when no worker was created; deinit must not wait for a nonexistent thread. */
    if (app->app_state == IM_TTS_APP_RUNNING) {
        app->app_state = IM_TTS_APP_STOP;
    }
    ui->released = false;
    ui->return_home = return_home;
    if (ui->speed_timer != NULL) {
        lv_timer_del(ui->speed_timer);
        ui->speed_timer = NULL;
    }
    if (ui->volume_timer != NULL) {
        lv_timer_del(ui->volume_timer);
        ui->volume_timer = NULL;
    }
    ui->play_state = IM_TTS_PLAY_STOPPING;
    ui->status_id = IM_TTS_TXT_STOPPING;
    if (return_home) {
        im_tts_ui_render();
    }

    /* Retry enqueue failures; a successful enqueue must not be duplicated. */
    ui->release_queued = (im_tts_ui_send_msg_to_service(IM_TTS_APP_CMD_DEINIT, NULL) == 0);
    lv_timer_resume(ui->release_timer);
    lv_timer_ready(ui->release_timer);
}

static void im_tts_ui_delete_event_cb(lv_event_t *e)
{
    im_tts_ui_context_t *ui = im_tts_ui_context();

    (void)e;
    if (!ui->released) {
        im_tts_ui_leave_session(false);
        ui->return_home = false; /* External navigation must not be undone by a late confirmation. */
    }
    im_tts_ui_cleanup();
    ui_set_page(NULL, PAGE_TTS);
}

static void im_tts_ui_back_event_cb(lv_event_t *e)
{
    (void)e;
    im_tts_ui_leave_session(true);
}

static void im_tts_ui_lang_event_cb(lv_event_t *e)
{
    im_tts_ui_context_t *ui = im_tts_ui_context();

    (void)e;

    if (ui->leaving) {
        return;
    }
    ui->lang = (ui->lang == IM_TTS_UI_LANG_ZH) ? IM_TTS_UI_LANG_EN : IM_TTS_UI_LANG_ZH;
    im_tts_ui_refresh_tone_options();
    /* Redraw range/loading labels for the current page in the new language as well. */
    if (ui->files.view >= 0 && ui->files.valid[ui->files.view] && !ui->files_busy) {
        (void)im_tts_ui_files_show(ui->files.view);
    }
    if (ui->dirs.view >= 0 && ui->dirs.valid[ui->dirs.view] && !ui->dirs_busy) {
        im_tts_ui_dirs_show(ui->dirs.view);
    }
    im_tts_ui_render();
}

static void im_tts_ui_build_toolbar(lv_obj_t *parent)
{
    im_tts_ui_context_t *ui = im_tts_ui_context();

    lv_obj_t *bar = im_tts_ui_row(parent, IM_TTS_UI_TOOLBAR_H);
    lv_obj_t *back;
    lv_obj_t *icon;
    lv_obj_t *lang;
    lv_obj_t *sep;

    lv_obj_set_flex_flow(bar, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(bar, LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    /* Camera-style back arrow; hit area is 44x44. */
    back = lv_btn_create(bar);
    lv_obj_set_size(back, IM_TTS_UI_BACK_BOX, IM_TTS_UI_BACK_BOX);
    lv_obj_set_style_bg_opa(back, LV_OPA_0, 0);
    lv_obj_set_style_border_width(back, 0, 0);
    lv_obj_set_style_shadow_width(back, 0, 0);
    lv_obj_set_style_pad_all(back, 0, 0);
    /* Return on press so playback release events cannot be swallowed by background stop handling. */
    lv_obj_add_event_cb(back, im_tts_ui_back_event_cb, LV_EVENT_PRESSED, NULL);
    icon = lv_img_create(back);
    lv_img_set_src(icon, GET_UI_PATH(IM_TTS_UI_BACK_ICON));
    lv_obj_center(icon);

    ui->title = im_tts_ui_label(bar, im_tts_ui_text(IM_TTS_TXT_TITLE));
    lv_obj_set_flex_grow(ui->title, 1);
    lv_obj_set_style_text_align(ui->title, LV_TEXT_ALIGN_CENTER, 0);

    /* Chinese/English toggle: highlight the current language and change labels only on click. */
    lang = lv_btn_create(bar);
    lv_obj_set_size(lang, IM_TTS_UI_LANG_W, IM_TTS_UI_TOOLBAR_H - 20);
    lv_obj_set_style_bg_color(lang, lv_color_hex(0xf8fbfe), 0);
    lv_obj_set_style_border_width(lang, 1, 0);
    lv_obj_set_style_border_color(lang, lv_color_hex(0xbccfdf), 0);
    lv_obj_set_style_radius(lang, 6, 0);
    lv_obj_set_style_shadow_width(lang, 0, 0);
    lv_obj_set_style_pad_all(lang, 4, 0);
    lv_obj_set_flex_flow(lang, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(lang, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(lang, 4, 0);
    lv_obj_clear_flag(lang, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(lang, im_tts_ui_lang_event_cb, LV_EVENT_CLICKED, NULL);

    ui->lang_zh = im_tts_ui_label(lang, "中");
    sep = im_tts_ui_label(lang, "/");
    lv_obj_set_style_text_color(sep, lv_color_hex(IM_TTS_UI_COLOR_MUTED), 0);
    ui->lang_en = im_tts_ui_label(lang, "EN");
}

static void im_tts_ui_build_source(lv_obj_t *parent)
{
    im_tts_ui_context_t *ui = im_tts_ui_context();

    lv_obj_t *card = im_tts_ui_row(parent, IM_TTS_UI_SOURCE_H);
    lv_obj_t *row1 = im_tts_ui_row(card, IM_TTS_UI_SOURCE_ROW_H);
    lv_obj_t *row2 = im_tts_ui_row(card, IM_TTS_UI_SOURCE_ROW_H);

    lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(card, LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_row(card, IM_TTS_UI_SOURCE_GAP, 0);

    lv_obj_set_flex_flow(row1, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row1, LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(row1, IM_TTS_UI_GAP, 0);
    ui->source_label = im_tts_ui_label(row1, im_tts_ui_text(IM_TTS_TXT_SOURCE));

    ui->source_dd = lv_dropdown_create(row1);
    lv_obj_set_height(ui->source_dd, IM_TTS_UI_SOURCE_ROW_H);
    lv_obj_set_flex_grow(ui->source_dd, 1);
    /* Option text contains only the partition name; do not append Flash/SD in parentheses. */
    lv_dropdown_set_options(ui->source_dd, "data\nmscblk1p0");
    lv_dropdown_set_selected(ui->source_dd, (uint16_t)ui->src);
    lv_obj_set_style_text_font(ui->source_dd, &jz_ui_font_16, LV_PART_MAIN);
    /* Keep symbol and Chinese-option fonts separate so fallback does not change widget width. */
    lv_dropdown_set_symbol(ui->source_dd, LV_SYMBOL_DOWN);
    lv_obj_set_style_text_font(ui->source_dd, &lv_font_montserrat_16,
                               LV_PART_INDICATOR);
    /* Set the Chinese font on the popup list too, otherwise entries render as boxes. */
    lv_obj_set_style_text_font(lv_dropdown_get_list(ui->source_dd),
                               &jz_ui_font_16, LV_PART_MAIN);
    lv_obj_add_event_cb(ui->source_dd, im_tts_ui_source_event_cb,
                        LV_EVENT_VALUE_CHANGED, NULL);

    lv_obj_set_flex_flow(row2, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row2, LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(row2, IM_TTS_UI_GAP, 0);

    ui->path_label = im_tts_ui_label(row2, ui->files_dir);
    lv_obj_set_flex_grow(ui->path_label, 1);
    lv_label_set_long_mode(ui->path_label, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_color(ui->path_label, lv_color_hex(IM_TTS_UI_COLOR_MUTED), 0);

    ui->dir_btn = im_tts_ui_button(row2, im_tts_ui_text(IM_TTS_TXT_CHOOSE_DIR),
                              IM_TTS_UI_DIR_BTN_W, IM_TTS_UI_SOURCE_ROW_H,
                              im_tts_ui_dir_open_event_cb, &ui->dir_btn_label);
    lv_obj_set_style_bg_color(ui->dir_btn, lv_color_hex(0xf5f9fc), 0);
    lv_obj_set_style_bg_opa(ui->dir_btn, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(ui->dir_btn, 1, 0);
    lv_obj_set_style_border_color(ui->dir_btn, lv_color_hex(0xb8cddf), 0);
    lv_obj_set_style_text_color(ui->dir_btn_label, lv_color_hex(0x35629a), 0);
}

static void im_tts_ui_build_settings(lv_obj_t *parent)
{
    im_tts_ui_context_t *ui = im_tts_ui_context();

    lv_obj_t *box = im_tts_ui_row(parent, IM_TTS_UI_SETTINGS_H);
    lv_obj_t *row;
    lv_obj_t *speed_row;
    lv_obj_t *ticks;
    char speed_text[16];
    lv_coord_t slider_right_margin = 0;
    int i;

    lv_obj_set_flex_flow(box, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(box, IM_TTS_UI_SETTINGS_PAD, 0);
    lv_obj_set_style_pad_row(box, IM_TTS_UI_SETTINGS_GAP, 0);
    lv_obj_set_style_radius(box, 9, 0);
    lv_obj_set_style_border_width(box, 1, 0);
    lv_obj_set_style_border_color(box, lv_color_hex(IM_TTS_UI_COLOR_BORDER), 0);
    lv_obj_set_style_bg_color(box, lv_color_hex(IM_TTS_UI_COLOR_CARD), 0);
    lv_obj_set_style_bg_opa(box, LV_OPA_COVER, 0);

    /* Give the voice selector its own row so it aligns with adjustable parameters below. */
    row = im_tts_ui_row(box, IM_TTS_UI_SPEED_LABEL_H);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(row, IM_TTS_UI_PARAM_GAP, 0);
    ui->tone_label = im_tts_ui_label(row, im_tts_ui_text(IM_TTS_TXT_TONE));
    lv_obj_set_width(ui->tone_label, IM_TTS_UI_PARAM_LABEL_W);
    lv_label_set_long_mode(ui->tone_label, LV_LABEL_LONG_CLIP);
    ui->tone_dd = lv_dropdown_create(row);
    lv_obj_set_width(ui->tone_dd, IM_TTS_UI_TONE_W);
    lv_obj_set_height(ui->tone_dd, IM_TTS_UI_SPEED_LABEL_H);
    lv_dropdown_set_options(ui->tone_dd, g_tone_options[ui->lang]);
    lv_dropdown_set_selected(ui->tone_dd, ui->tone_index);
    lv_dropdown_set_symbol(ui->tone_dd, LV_SYMBOL_DOWN);
    lv_obj_set_style_text_font(ui->tone_dd, &jz_ui_font_16, LV_PART_MAIN);
    /* Keep dropdown height fixed and vertically center the selected voice text. */
    {
        lv_coord_t border_width = lv_obj_get_style_border_width(ui->tone_dd,
                                                                 LV_PART_MAIN);
        lv_coord_t line_height = lv_font_get_line_height(&jz_ui_font_16);
        lv_coord_t content_height = IM_TTS_UI_SPEED_LABEL_H - (border_width * 2);
        lv_coord_t vertical_pad = (content_height > line_height) ?
                                  (content_height - line_height) / 2 : 0;

        lv_obj_set_style_pad_top(ui->tone_dd, vertical_pad, LV_PART_MAIN);
        lv_obj_set_style_pad_bottom(ui->tone_dd, vertical_pad, LV_PART_MAIN);
    }
    /* Use the symbol font for the dropdown arrow so the Chinese font does not render a box. */
    lv_obj_set_style_text_font(ui->tone_dd, &lv_font_montserrat_16,
                               LV_PART_INDICATOR);
    lv_obj_set_style_text_font(lv_dropdown_get_list(ui->tone_dd),
                               &jz_ui_font_16, LV_PART_MAIN);
    lv_obj_add_event_cb(ui->tone_dd, im_tts_ui_tone_event_cb,
                        LV_EVENT_VALUE_CHANGED, NULL);

    /* Speed: keep the label, current multiplier, and continuous slider on one row. */
    row = im_tts_ui_row(box, IM_TTS_UI_SPEED_LABEL_H);
    speed_row = row;
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(row, IM_TTS_UI_PARAM_GAP, 0);
    ui->speed_label = im_tts_ui_label(row, im_tts_ui_text(IM_TTS_TXT_SPEED));
    lv_obj_set_width(ui->speed_label, IM_TTS_UI_PARAM_LABEL_W);
    lv_label_set_long_mode(ui->speed_label, LV_LABEL_LONG_CLIP);
    im_tts_ui_format_speed(IM_TTS_UI_SPEED_DEFAULT_INDEX, speed_text, sizeof(speed_text));
    ui->speed_value = im_tts_ui_label(row, speed_text);
    lv_obj_set_width(ui->speed_value, IM_TTS_UI_VALUE_W);
    lv_obj_set_style_text_align(ui->speed_value, LV_TEXT_ALIGN_LEFT, 0);
    lv_obj_set_style_text_color(ui->speed_value, lv_color_hex(0x356eb6), 0);
    ui->speed_slider = lv_slider_create(row);
    lv_obj_set_flex_grow(ui->speed_slider, 1);
    lv_obj_set_height(ui->speed_slider, IM_TTS_UI_SLIDER_H);
    lv_obj_set_style_width(ui->speed_slider, IM_TTS_UI_SLIDER_H, LV_PART_KNOB);
    lv_obj_set_style_height(ui->speed_slider, IM_TTS_UI_SLIDER_H, LV_PART_KNOB);
    lv_slider_set_range(ui->speed_slider, 0, IM_TTS_SPEED_STEP_COUNT);
    lv_slider_set_value(ui->speed_slider, IM_TTS_UI_SPEED_DEFAULT_INDEX, LV_ANIM_OFF);
    /* 0.75x~2.0x with 0.01x steps; adjust in real time during playback. */
    lv_obj_add_event_cb(ui->speed_slider, im_tts_ui_speed_event_cb,
                        LV_EVENT_VALUE_CHANGED, NULL);
    lv_obj_add_event_cb(ui->speed_slider, im_tts_ui_speed_event_cb,
                        LV_EVENT_RELEASED, NULL);

    ui->speed_timer = lv_timer_create(im_tts_ui_speed_timer_cb,
                                    IM_TTS_UI_SPEED_MERGE_MS, NULL);
    if (ui->speed_timer != NULL) {
        lv_timer_pause(ui->speed_timer);
    }

    ticks = im_tts_ui_row(box, IM_TTS_UI_TICKS_H);
    /* Position ticks absolutely so text centers align with slider knob centers. */
    lv_obj_set_layout(ticks, 0);
    lv_obj_add_flag(ticks, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
    for (i = 0; i < IM_TTS_UI_SPEED_MARK_COUNT; i++) {
        lv_obj_t *tick = im_tts_ui_label(ticks, g_speed_labels[i]);

        ui->speed_ticks[i] = tick;
        lv_obj_set_style_text_color(tick,
                                    lv_color_hex(i == 1 ? 0x2a63ad : 0x7890a6), 0);
    }
    /* Use the actual slider track bounds to avoid extra left padding in the progress bar. */
    lv_obj_update_layout(ticks);
    {
        lv_coord_t max_tick_width = 0;

        for (i = 0; i < IM_TTS_UI_SPEED_MARK_COUNT; i++) {
            if (im_tts_ui_valid(ui->speed_ticks[i]) &&
                lv_obj_get_width(ui->speed_ticks[i]) > max_tick_width) {
                max_tick_width = lv_obj_get_width(ui->speed_ticks[i]);
            }
        }

        const lv_coord_t slider_prefix = IM_TTS_UI_PARAM_LABEL_W +
                                         IM_TTS_UI_PARAM_GAP +
                                         IM_TTS_UI_VALUE_W +
                                         IM_TTS_UI_PARAM_GAP;
        const lv_coord_t track_left_pad = lv_obj_get_style_pad_left(
            ui->speed_slider, LV_PART_MAIN);
        const lv_coord_t track_right_pad = lv_obj_get_style_pad_right(
            ui->speed_slider, LV_PART_MAIN);

        if (max_tick_width > 0) {
            slider_right_margin = (max_tick_width + 1) / 2;
            lv_obj_set_style_pad_right(speed_row, slider_right_margin, 0);
            lv_obj_set_style_pad_right(ticks, slider_right_margin, 0);
            lv_obj_update_layout(ticks);
        }

        const lv_coord_t slider_width = lv_obj_get_width(ui->speed_slider);
        const lv_coord_t track_start = slider_prefix + track_left_pad;
        const lv_coord_t track_span = slider_width - track_left_pad -
                                       track_right_pad;

        for (i = 0; i < IM_TTS_UI_SPEED_MARK_COUNT; i++) {
            lv_obj_t *tick = ui->speed_ticks[i];
            lv_coord_t center_x;
            lv_coord_t tick_y;

            if (!im_tts_ui_valid(tick)) {
                continue;
            }
            center_x = track_start +
                       (track_span * (i * IM_TTS_UI_SPEED_MARK_STEP) +
                        (IM_TTS_SPEED_STEP_COUNT / 2)) / IM_TTS_SPEED_STEP_COUNT;
            tick_y = (IM_TTS_UI_TICKS_H - lv_obj_get_height(tick)) / 2;
            lv_obj_set_x(tick, center_x - (lv_obj_get_width(tick) / 2));
            lv_obj_set_y(tick, tick_y);
        }
    }

    /* Volume: use the same 0..10 levels as the settings page; level 0 is mute. */
    row = im_tts_ui_row(box, IM_TTS_UI_VOLUME_H);
    lv_obj_set_style_pad_right(row, slider_right_margin, 0);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(row, IM_TTS_UI_PARAM_GAP, 0);
    ui->volume_label = im_tts_ui_label(row, im_tts_ui_text(IM_TTS_TXT_VOLUME));
    lv_obj_set_width(ui->volume_label, IM_TTS_UI_PARAM_LABEL_W);
    lv_label_set_long_mode(ui->volume_label, LV_LABEL_LONG_CLIP);
    ui->volume_value = im_tts_ui_label(row, "5/10");
    lv_obj_set_width(ui->volume_value, IM_TTS_UI_VALUE_W);
    lv_obj_set_style_text_align(ui->volume_value, LV_TEXT_ALIGN_LEFT, 0);
    lv_obj_set_style_text_color(ui->volume_value, lv_color_hex(IM_TTS_UI_COLOR_MUTED), 0);
    ui->volume_slider = lv_slider_create(row);
    lv_obj_set_flex_grow(ui->volume_slider, 1);
    lv_obj_set_height(ui->volume_slider, IM_TTS_UI_SLIDER_H);
    lv_obj_set_style_width(ui->volume_slider, IM_TTS_UI_SLIDER_H, LV_PART_KNOB);
    lv_obj_set_style_height(ui->volume_slider, IM_TTS_UI_SLIDER_H, LV_PART_KNOB);
    lv_slider_set_range(ui->volume_slider, 0, (int32_t)IM_TTS_VOLUME_MAX);
    lv_slider_set_value(ui->volume_slider, (int32_t)ui->volume, LV_ANIM_OFF);
    /* Apply in real time during playback, or use as the next playback's initial global level. */
    lv_obj_add_event_cb(ui->volume_slider, im_tts_ui_volume_event_cb,
                        LV_EVENT_VALUE_CHANGED, NULL);
    lv_obj_add_event_cb(ui->volume_slider, im_tts_ui_volume_event_cb,
                        LV_EVENT_RELEASED, NULL);

    ui->volume_timer = lv_timer_create(im_tts_ui_volume_timer_cb,
                                     IM_TTS_UI_SPEED_MERGE_MS, NULL);
    if (ui->volume_timer != NULL) {
        lv_timer_pause(ui->volume_timer);
    }
}

static void im_tts_ui_build_controls(lv_obj_t *parent)
{
    im_tts_ui_context_t *ui = im_tts_ui_context();

    lv_obj_t *box = im_tts_ui_row(parent, IM_TTS_UI_CTRL_H);
    lv_obj_t *row;
    lv_obj_t *actions;
    lv_coord_t content_w = UI_LCD_WIDTH - 2 * IM_TTS_UI_PAD;
    /* Compute equal widths explicitly so both buttons use the same dimensions. */
    lv_coord_t btn_w = (content_w - IM_TTS_UI_BTN_GAP) / 2;

    lv_obj_set_flex_flow(box, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(box, LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_row(box, IM_TTS_UI_CTRL_GAP, 0);

    /* Selected item. */
    row = im_tts_ui_row(box, IM_TTS_UI_SEL_H);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(row, 4, 0);
    ui->selected_label = im_tts_ui_label(row, im_tts_ui_text(IM_TTS_TXT_SELECTED));
    lv_obj_set_width(ui->selected_label, IM_TTS_UI_SEL_LABEL_W);
    lv_obj_set_style_text_color(ui->selected_label, lv_color_hex(IM_TTS_UI_COLOR_MUTED), 0);
    ui->selected_value = im_tts_ui_label(row, im_tts_ui_text(IM_TTS_TXT_NONE));
    lv_obj_set_flex_grow(ui->selected_value, 1);
    lv_label_set_long_mode(ui->selected_value, LV_LABEL_LONG_DOT);

    /* Bottom status line; engine preparation progress and results appear here. */
    row = im_tts_ui_row(box, IM_TTS_UI_STATE_H);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(row, IM_TTS_UI_GAP, 0);
    ui->state_label = im_tts_ui_label(row, im_tts_ui_text(IM_TTS_TXT_LOADING));
    lv_obj_set_width(ui->state_label, 0);
    lv_obj_set_flex_grow(ui->state_label, 1);
    lv_label_set_long_mode(ui->state_label, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_color(ui->state_label, lv_color_hex(0x4f7a5f), 0);

    /*
     * Start/stop share the primary button and pause/resume share the secondary button;
     * both have the same width and height, and state changes alter only text and color.
     */
    actions = im_tts_ui_row(box, IM_TTS_UI_BTN_H);
    lv_obj_set_flex_flow(actions, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(actions, LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(actions, IM_TTS_UI_BTN_GAP, 0);
    ui->main_btn = im_tts_ui_button(actions, im_tts_ui_text(IM_TTS_TXT_PLAY),
                               btn_w, IM_TTS_UI_BTN_H,
                               im_tts_ui_main_event_cb, &ui->main_label);
    ui->second_btn = im_tts_ui_button(actions, im_tts_ui_text(IM_TTS_TXT_PAUSE),
                                 btn_w, IM_TTS_UI_BTN_H,
                                 im_tts_ui_second_event_cb, &ui->second_label);
    lv_obj_set_style_bg_color(ui->second_btn, lv_color_hex(0xedf3f8), 0);
    lv_obj_set_style_bg_opa(ui->second_btn, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(ui->second_btn, 1, 0);
    lv_obj_set_style_border_color(ui->second_btn, lv_color_hex(0xbbccdc), 0);
    lv_obj_set_style_text_color(ui->second_label, lv_color_hex(0x385b7f), 0);
    lv_obj_add_state(ui->second_btn, LV_STATE_DISABLED);   /* Availability is controlled by im_tts_ui_render. */

}

static void im_tts_ui_build_widgets(lv_obj_t *page)
{
    lv_obj_t *cont;

    cont = lv_obj_create(page);
    lv_obj_set_size(cont, UI_LCD_WIDTH, UI_LCD_HEIGHT - UI_STATUS_BAR_HEIGHT);
    lv_obj_align(cont, LV_ALIGN_TOP_MID, 0, UI_STATUS_BAR_HEIGHT);
    lv_obj_set_flex_flow(cont, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(cont, LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_all(cont, IM_TTS_UI_PAD, 0);
    lv_obj_set_style_pad_row(cont, IM_TTS_UI_GAP, 0);
    lv_obj_set_style_border_width(cont, 0, 0);
    lv_obj_set_style_radius(cont, 0, 0);
    lv_obj_set_style_bg_opa(cont, LV_OPA_0, 0);
    /* Fix the outer height and disable page scrolling; only the file list scrolls. */
    lv_obj_clear_flag(cont, LV_OBJ_FLAG_SCROLLABLE);

    im_tts_ui_build_toolbar(cont);
    im_tts_ui_build_settings(cont);
    im_tts_ui_build_source(cont);
    im_tts_ui_build_files(cont);
    im_tts_ui_build_controls(cont);
    im_tts_ui_build_dir_dialog(page);
}

int im_tts_ui_create_page(int page_id)
{
    im_tts_ui_context_t *ui = im_tts_ui_context();

    lv_obj_t *page;
    im_tts_source_t src;

    /* No new producers or widgets until the preceding FIFO barriers have completed. */
    if (!ui->released || ui->page != NULL || ui->release_timer != NULL) {
        return IM_TTS_ERR_BUSY;
    }
    if (im_hmi_register_ui_handler(IM_HMI_TYPE_TTS, im_tts_ui_hmi_handler, "hmi_tts") != 0 ||
        im_hmi_register_service_handler(IM_HMI_TYPE_TTS, im_tts_service_hmi_handler, "im_tts_app") != 0) {
        return IM_TTS_ERR_NOT_READY;
    }
    ui->release_timer = lv_timer_create(im_tts_ui_release_timer_cb, 20u, NULL);
    if (ui->release_timer == NULL) {
        return IM_TTS_ERR_NO_MEMORY;
    }
    lv_timer_pause(ui->release_timer);
    ui->release_queued = false;
    ui->released = false;
    ui->return_home = false;
    page = lv_scr_act();
    lv_obj_clean(page);

    /* Screen object is reused: clear the main-page slot before registering this page. */
    ui_set_page(NULL, PAGE_MAIN);
    ui_set_page(page, page_id);

    ui->page = page;
    ui->src = IM_TTS_SRC_FROM_FLASH;      /* Every entry defaults to data, the partition root, and no selected file. */
    ui->play_state = IM_TTS_PLAY_IDLE;
    ui->engine_state = IM_TTS_ENGINE_LOADING;
    ui->lang = IM_TTS_UI_LANG_ZH;
    ui->status_id = IM_TTS_TXT_LOADING;
    ui->selected_name[0] = '\0';
    ui->selected_path[0] = '\0';
    ui->selected_row = NULL;
    /* Speed and tone start from the defaults on every entry; the volume is persisted with the
     * settings page and restored here so the slider matches what the player applied at init. */
    ui->speed_index = im_tts_ui_speed_index_from_value(IM_TTS_SPEED_DEFAULT);
    ui->speed_applied_index = ui->speed_index;
    im_tts_ui_volume_restore();
    ui->tone_index = 0u;
    ui->tone_applied_index = 0u;
    ui->leaving = false;
    if (ui->speed_timer != NULL) {
        lv_timer_del(ui->speed_timer);
        ui->speed_timer = NULL;
    }
    if (ui->volume_timer != NULL) {
        lv_timer_del(ui->volume_timer);
        ui->volume_timer = NULL;
    }
    ui->row_count = 0;
    ui->row_capacity = 0;
    ui->files_updating = false;
    ui->dir_row_count = 0;
    ui->row_next = NULL;
    ui->dir_row_prev = NULL;
    ui->dir_row_next = NULL;
    ui->files_busy = false;
    ui->dirs_busy = false;
    ui->files_empty = false;
    ui->dirs_empty = false;
    ui->dir_open = false;
    ui->dir_txt_known = false;
    ui->dir_txt_error = false;
    ui->dir_has_txt = false;
    ui->rows = NULL;
    memset(ui->dir_rows, 0, sizeof(ui->dir_rows));
    im_tts_ui_pager_reset(&ui->files);
    im_tts_ui_pager_reset(&ui->dirs);

    /* Remember confirmed directories for both sources within the page session; leave/re-enter restores partition roots. */
    for (src = IM_TTS_SRC_FROM_FLASH; src < IM_TTS_SRC_COUNT; src++) {
        snprintf(ui->confirmed[src], sizeof(ui->confirmed[src]), "%s",
                 im_tts_source_root(src));
    }
    snprintf(ui->files_dir, sizeof(ui->files_dir), "%s", ui->confirmed[IM_TTS_SRC_FROM_FLASH]);
    snprintf(ui->dir_candidate, sizeof(ui->dir_candidate), "%s",
             ui->confirmed[IM_TTS_SRC_FROM_FLASH]);

    lv_obj_remove_style_all(page);
    lv_obj_set_style_bg_color(page, lv_color_hex(IM_TTS_UI_COLOR_PAGE), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(page, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_add_event_cb(page, im_tts_ui_delete_event_cb, LV_EVENT_DELETE, NULL);

    im_status_bar_create(page);
    im_tts_ui_build_widgets(page);
    im_tts_ui_render();

    /* Start the session; the algorithm worker loads the model and reports ENGINE_READY/ERROR. */
    if (im_tts_app_init() != 0) {
        ui->engine_state = IM_TTS_ENGINE_ERROR;
        ui->status_id = IM_TTS_TXT_ENGINE_ERROR;
        IM_LOGE("tts_ui: engine session start failed");
    } else {
        ui->engine_state = IM_TTS_ENGINE_LOADING;
        ui->status_id = IM_TTS_TXT_ENGINE_LOADING;
    }
    /* The player service is up after app init; push the session default so output matches the slider. */
    if (im_tts_ui_volume_apply() != 0) {
        IM_LOGE("tts_ui: apply default volume failed");
    }
    im_tts_ui_request_files(0u);

    /* A fresh session always starts idle; ui->play_state was set above. */
    im_tts_ui_render();

    IM_LOGI("tts_app: page created");
    return 0;
}

float im_tts_ui_speed_value(int index)
{
    if (index < 0) {
        index = 0;
    } else if (index > IM_TTS_SPEED_STEP_COUNT) {
        index = IM_TTS_SPEED_STEP_COUNT;
    }
    return IM_TTS_SPEED_MIN + ((float)index * IM_TTS_SPEED_STEP);
}
