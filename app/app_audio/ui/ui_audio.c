/**
 * @file ui_audio.c
 * @brief Audio home page, navigation, and background playback toggle.
 */

#include <math.h>
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#include "lvgl.h"
#include "jz_lvgl_widget.h"

#include "im_config.h"
#include "jz_lvgl_style.h"
#include "ui_audio_language.h"
#include "ui_common.h"
#include "ui_config.h"
#include "im_status_bar.h"
#include "audio_app.h"
#include "audio_background.h"
#include "ui_audio.h"
#include "ui_audio_setting.h"
#include "ui_audio_record.h"
#include "ui_audio_chat.h"
#ifdef CONFIG_COMPONENT_ALIYUN_SDK
#include "ui_audio_event.h"
#endif
#include "im_log.h"

/** Requested playback state for the control: true for play; false for pause or idle. */
static bool g_audio_playing = false;

jz_lv_style_t ui_audio_home_page_style_d[] = {
    {
        "AUDIO_HOME_PAGE",
        {
            {JZ_LV_STYLE_SET_SIZE, {.width = UI_LCD_WIDTH, .height = UI_LCD_HEIGHT}},
            {JZ_LV_STYLE_BG_OPA, {.opa = LV_OPA_COVER, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BG_COLOR, {.color = UI_AUDIO_BG_COLOR, .part = LV_PART_MAIN}}
        },
        3
    },
    {
        "AUDIO_PAGE_BG",
        {
            {JZ_LV_STYLE_SET_IMG_SRC, {.src = GET_UI_PATH(AUDIO_BG_IMAGE)}},
            {JZ_LV_STYLE_SET_SIZE, {.width = UI_LCD_WIDTH, .height = UI_LCD_HEIGHT}},
            {JZ_LV_STYLE_ALIGN, {.align.align = LV_ALIGN_CENTER, .align.x_ofs = 0, .align.y_ofs = 0}}
        },
        3
    },
    {
        "AUDIO_SETTING_BTN",
        {
            {JZ_LV_STYLE_SET_SIZE, {.width = 40, .height = 40}},
            {JZ_LV_STYLE_BG_OPA, {.opa = LV_OPA_0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_ALIGN, {.align.align = LV_ALIGN_TOP_RIGHT, .align.x_ofs = -10, .align.y_ofs = UI_STATUS_BAR_HEIGHT + 10}},
            {JZ_LV_STYLE_SET_IMG_SRC, {.src = GET_UI_PATH(AUDIO_SETTING_ICON)}}
        },
        4
    },
    {
        "AUDIO_RECORD_BTN",
        {
            {JZ_LV_STYLE_SET_SIZE, {.width = 40, .height = 40}},
            {JZ_LV_STYLE_BG_OPA, {.opa = LV_OPA_0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_ALIGN, {.align.align = LV_ALIGN_TOP_RIGHT, .align.x_ofs = -60, .align.y_ofs = UI_STATUS_BAR_HEIGHT + 10}},
            {JZ_LV_STYLE_SET_IMG_SRC, {.src = GET_UI_PATH(AUDIO_RECORD_ICON)}}
        },
        4
    },
    {
        "AUDIO_BACK_BTN",
        {
            {JZ_LV_STYLE_SET_SIZE, {.width = 30, .height = 30}},
            {JZ_LV_STYLE_BG_OPA, {.opa = LV_OPA_0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_ALIGN, {.align.align = LV_ALIGN_TOP_LEFT, .align.x_ofs = 10, .align.y_ofs = UI_STATUS_BAR_HEIGHT + 10}},
            {JZ_LV_STYLE_SET_IMG_SRC, {.src = GET_UI_PATH(AUDIO_BACK_BTN_ICON)}}
        },
        4
    },
    {
        "AUDIO_PLAY_PAUSE_BTN",
        {
            {JZ_LV_STYLE_SET_SIZE, {.width = 60, .height = 60}},
            {JZ_LV_STYLE_BG_OPA, {.opa = LV_OPA_0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_ALIGN, {.align.align = LV_ALIGN_BOTTOM_MID, .align.x_ofs = 0, .align.y_ofs = -50}},
        },
        3
    },
    {
        "AUDIO_PLAY_ICON",
        {
            {JZ_LV_STYLE_SET_SIZE, {.width = 60, .height = 60}},
            {JZ_LV_STYLE_SET_IMG_SRC, {.src = GET_UI_PATH(AUDIO_PLAY_ICON)}},
            {JZ_LV_STYLE_ALIGN, {.align.align = LV_ALIGN_BOTTOM_MID, .align.x_ofs = 0, .align.y_ofs = -50}},
        },
        3
    },
    {
        "AUDIO_PAUSE_ICON",
        {
            {JZ_LV_STYLE_SET_SIZE, {.width = 60, .height = 60}},
            {JZ_LV_STYLE_SET_IMG_SRC, {.src = GET_UI_PATH(AUDIO_PAUSE_ICON)}},
            {JZ_LV_STYLE_ALIGN, {.align.align = LV_ALIGN_BOTTOM_MID, .align.x_ofs = 0, .align.y_ofs = -50}},
        },
        3
    },

};

static void audio_page_callback(lv_event_t *e)
{
#ifdef CONFIG_COMPONENT_ALIYUN_SDK
    im_audio_hmi_detach();
#endif
    int ret = im_audio_app_stop();
    if (ret != 0) {
        IM_LOGE("audio: stop failed, ret=%d", ret);
        return;
    }
    chat_ui_deinit();
    g_audio_playing = false;
    ui_switch_page(PAGE_MAIN);
    ui_set_page(NULL, PAGE_AUDIO);
}

/** @brief Open Audio settings when its control is clicked. */
static void audio_setting_button_click_handler(lv_event_t *e)
{
    lv_obj_t *btn = lv_event_get_target(e);
    lv_obj_t *page = lv_obj_get_parent(btn);
    create_audio_setting(page);
}

/** @brief Open the recording page when its control is clicked. */
static void audio_record_button_click_handler(lv_event_t *e)
{
    lv_obj_t *btn = lv_event_get_target(e);
    lv_obj_t *page = lv_obj_get_parent(btn);
    create_audio_record(page);
}

/** @brief Toggle the requested background playback state and update the icon. */
static void audio_play_pause_toggle_handler(lv_event_t *e)
{
    lv_obj_t *btn = lv_event_get_target(e);
    if (g_audio_playing) {
        audio_set_bg_play_state(BG_PLAY_STOPPED);
        g_audio_playing = false;
        jz_lv_apply_style_by_name(btn, "AUDIO_PAUSE_ICON", ui_audio_home_page_style_d,
                                  JZ_LV_ARRAY_SIZE(ui_audio_home_page_style_d));
    } else {
        audio_set_bg_play_state(BG_PLAY_PLAYING);
        g_audio_playing = true;
        jz_lv_apply_style_by_name(btn, "AUDIO_PLAY_ICON", ui_audio_home_page_style_d,
                                  JZ_LV_ARRAY_SIZE(ui_audio_home_page_style_d));
    }
}

int create_audio_page(int page_id)
{
    int ret;

    IM_LOGI("create_audio_page\n");

    if (im_audio_app_is_busy()) {
        IM_LOGI("create_audio_page  failed\n");
        return -1;
    }

    ret = im_audio_app_start();
    if (ret != 0) {
        IM_LOGE("audio: start failed, ret=%d", ret);
        return ret;
    }

    lv_obj_t *page = lv_scr_act();
    lv_obj_clean(page);

    ui_set_page(NULL, PAGE_MAIN);
    ui_set_page(page, page_id);

    lv_obj_remove_style_all(page);
    jz_lv_apply_style_by_name(page, "AUDIO_HOME_PAGE", ui_audio_home_page_style_d,
                              JZ_LV_ARRAY_SIZE(ui_audio_home_page_style_d));
    #if 0
    lv_obj_t *bg = lv_img_create(page);
    jz_lv_apply_style_by_name(bg, "AUDIO_PAGE_BG", ui_audio_home_page_style_d,
                              JZ_LV_ARRAY_SIZE(ui_audio_home_page_style_d));
    #endif

    im_status_bar_create(page);

    lv_obj_t *settings_btn = lv_img_create(page);
    lv_obj_remove_style_all(settings_btn);
    jz_lv_apply_style_by_name(settings_btn, "AUDIO_SETTING_BTN", ui_audio_home_page_style_d,
                              JZ_LV_ARRAY_SIZE(ui_audio_home_page_style_d));
    lv_obj_add_flag(settings_btn, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_ext_click_area(settings_btn, 5);
    lv_obj_add_event_cb(settings_btn, audio_setting_button_click_handler, LV_EVENT_CLICKED, page);

    lv_obj_t *record_btn = lv_img_create(page);
    lv_obj_remove_style_all(record_btn);
    jz_lv_apply_style_by_name(record_btn, "AUDIO_RECORD_BTN", ui_audio_home_page_style_d,
                              JZ_LV_ARRAY_SIZE(ui_audio_home_page_style_d));
    lv_obj_add_flag(record_btn, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_ext_click_area(record_btn, 5);
    lv_obj_add_event_cb(record_btn, audio_record_button_click_handler, LV_EVENT_CLICKED, page);

    lv_obj_t *back_btn = lv_img_create(page);
    lv_obj_remove_style_all(back_btn);
    jz_lv_apply_style_by_name(back_btn, "AUDIO_BACK_BTN", ui_audio_home_page_style_d,
                              JZ_LV_ARRAY_SIZE(ui_audio_home_page_style_d));
    lv_obj_add_flag(back_btn, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(back_btn, audio_page_callback, LV_EVENT_CLICKED, page);
    lv_obj_set_ext_click_area(back_btn, 12);

    lv_obj_t *play_pause_btn = lv_img_create(page);
    lv_obj_remove_style_all(play_pause_btn);
    jz_lv_apply_style_by_name(play_pause_btn, "AUDIO_PLAY_PAUSE_BTN", ui_audio_home_page_style_d,
                              JZ_LV_ARRAY_SIZE(ui_audio_home_page_style_d));
    lv_obj_add_flag(play_pause_btn, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(play_pause_btn, audio_play_pause_toggle_handler, LV_EVENT_CLICKED, NULL);
    jz_lv_apply_style_by_name(play_pause_btn, "AUDIO_PAUSE_ICON", ui_audio_home_page_style_d,
                              JZ_LV_ARRAY_SIZE(ui_audio_home_page_style_d));

    chat_ui_init(page);

#ifdef CONFIG_COMPONENT_ALIYUN_SDK
    im_audio_hmi_attach();
#endif
    im_ui_audio_record_hmi_register();

    lv_obj_t *main_page = ui_get_page(PAGE_MAIN);
    if (main_page == NULL) {
        im_status_bar_update();
    }


    return 0;
}
