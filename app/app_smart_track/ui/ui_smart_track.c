#include "lv_port_lvgl_mutex.h"
#include "jz_lvgl_style.h"
#include "ui_common.h"
#include "ui_config.h"
#include "jz_lvgl_common.h"
#include "ui_smart_track.h"
#include "ui_smart_track_setting.h"
#include "ui_smart_track_snap.h"
#include "im_log.h"
#include "smart_track_app.h"
#include "smart_track_vf.h"

jz_lv_style_t ui_smart_track_home_page_style_d[] = {
    {
        "SMART_TRACK_HOME_PAGE",
        {
            {JZ_LV_STYLE_SET_SIZE, {.width = UI_LCD_WIDTH, .height = UI_LCD_HEIGHT - 50}},
            {JZ_LV_STYLE_BG_OPA, {.opa = LV_OPA_0, .part = LV_PART_MAIN}}
        },
        2
    },
    {
        "SMART_TRACK_BACK_BTN",
        {
            {JZ_LV_STYLE_SET_SIZE, {.width = 30, .height = 30}},
            {JZ_LV_STYLE_BG_OPA, {.opa = LV_OPA_0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_ALIGN, {.align.align = LV_ALIGN_TOP_LEFT, .align.x_ofs = 10, .align.y_ofs = UI_STATUS_BAR_HEIGHT + 10}},
            {JZ_LV_STYLE_SET_IMG_SRC, {.src = GET_UI_PATH(SMART_TRACK_BACK_ICON)}}
        },
        4
    },
    {
        "SMART_TRACK_SNAP_BTN",
        {
            {JZ_LV_STYLE_SET_SIZE, {.width = 40, .height = 40}},
            {JZ_LV_STYLE_BG_OPA, {.opa = LV_OPA_0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_ALIGN, {.align.align = LV_ALIGN_TOP_RIGHT, .align.x_ofs = -60, .align.y_ofs = UI_STATUS_BAR_HEIGHT + 10}},
            {JZ_LV_STYLE_SET_IMG_SRC, {.src = GET_UI_PATH(SMART_TRACK_SNAP_ICON)}}
        },
        4
    },
    {
        "SMART_TRACK_SETTING_BTN",
        {
            {JZ_LV_STYLE_SET_SIZE, {.width = 40, .height = 40}},
            {JZ_LV_STYLE_BG_OPA, {.opa = LV_OPA_0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_ALIGN, {.align.align = LV_ALIGN_TOP_RIGHT, .align.x_ofs = -10, .align.y_ofs = UI_STATUS_BAR_HEIGHT + 10}},
            {JZ_LV_STYLE_SET_IMG_SRC, {.src = GET_UI_PATH(SMART_TRACK_SETTING_ICON)}}
        },
        4
    },
};

/* 返回按钮点击回调函数 */
static void smart_track_page_callback(lv_event_t *e)
{
    (void)e;

    ui_switch_page(PAGE_MAIN);
    /* Detection teardown hands the panel back to native LVGL from the worker
     * thread, which needs this GUI mutex. Release it while waiting, otherwise
     * the handoff times out and the panel stays owned by the stopped graph. */
    lv_port_lvgl_mutex_unlock();
    jz_smart_track_stop();
    lv_port_lvgl_mutex_lock();
    ui_set_page(NULL, PAGE_SMART_TRACK_DET);
}

/* 存图按钮点击回调函数 */
static void smart_track_snap_button_click_handler(lv_event_t *e)
{
    lv_obj_t *btn = lv_event_get_target(e);
    lv_obj_t *page = lv_obj_get_parent(btn);

    /* Detection keeps running so the capture carries live boxes; only the LCD
     * drawing is suppressed while the capture page is open. */
    jz_smart_track_vf_set_boxes_visible(false);
    create_smart_track_snap(page);
}

/* 设置按钮点击回调函数 */
static void smart_track_setting_button_click_handler(lv_event_t *e)
{
    lv_obj_t *btn = lv_event_get_target(e);
    lv_obj_t *page = lv_obj_get_parent(btn);

    /* Same as the capture page: keep detecting, stop drawing the boxes. */
    jz_smart_track_vf_set_boxes_visible(false);
    create_smart_track_setting(page);
}

void create_smart_track_page(int page_id)
{
    IM_LOGD("create_smart_track_page\n");

    lv_obj_t *page = lv_scr_act();
    lv_obj_clean(page);

    ui_set_page(NULL, PAGE_MAIN);
    ui_set_page(page, page_id);
    lv_obj_remove_style_all(page);
    jz_lv_apply_style_by_name(page, "SMART_TRACK_HOME_PAGE", ui_smart_track_home_page_style_d,
                              JZ_LV_ARRAY_SIZE(ui_smart_track_home_page_style_d));

    /* 创建返回按钮*/
    lv_obj_t *back_btn = lv_img_create(page);
    lv_obj_remove_style_all(back_btn);
    jz_lv_apply_style_by_name(back_btn, "SMART_TRACK_BACK_BTN", ui_smart_track_home_page_style_d,
                              JZ_LV_ARRAY_SIZE(ui_smart_track_home_page_style_d));
    lv_obj_add_flag(back_btn, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(back_btn, smart_track_page_callback, LV_EVENT_CLICKED, page);
    lv_obj_set_ext_click_area(back_btn, 12);

    /* 创建存图按钮 */
    lv_obj_t *snap_btn = lv_img_create(page);
    lv_obj_remove_style_all(snap_btn);
    jz_lv_apply_style_by_name(snap_btn, "SMART_TRACK_SNAP_BTN", ui_smart_track_home_page_style_d,
                              JZ_LV_ARRAY_SIZE(ui_smart_track_home_page_style_d));
    lv_obj_add_flag(snap_btn, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_ext_click_area(snap_btn, 5);
    lv_obj_add_event_cb(snap_btn, smart_track_snap_button_click_handler, LV_EVENT_CLICKED, page);

    /* 创建设置按钮 */
    lv_obj_t *setting_btn = lv_img_create(page);
    lv_obj_remove_style_all(setting_btn);
    jz_lv_apply_style_by_name(setting_btn, "SMART_TRACK_SETTING_BTN", ui_smart_track_home_page_style_d,
                              JZ_LV_ARRAY_SIZE(ui_smart_track_home_page_style_d));
    lv_obj_add_flag(setting_btn, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_ext_click_area(setting_btn, 5);
    lv_obj_add_event_cb(setting_btn, smart_track_setting_button_click_handler, LV_EVENT_CLICKED, page);

    jz_smart_track_start();
}
