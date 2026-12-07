#include "im_config.h"
#include "im_log.h"
#include "lv_port_lvgl_mutex.h"
#include "ui_common.h"
#include "ui_config.h"
#include "jz_lvgl_common.h"
#include "ui_video.h"
#include "ui_face_hmi.h"
#include "im_status_bar.h"
#include "face_app.h"
#include "face_display.h"
#include "face_reg_camera.h"
#include "ui_face_reg.h"
#include "ui_face_bottom_bar.h"
#include "ui_face_jpeginfo.h"
#include "ui_face_setting.c"

#define UI_VIDEO_JPEGINFO_X (UI_LCD_WIDTH - 150)
#define UI_VIDEO_JPEGINFO_Y (UI_STATUS_BAR_HEIGHT + 5)

static void video_page_callback(lv_event_t *e);
static void face_reg_callback(lv_event_t *e);
static void face_jpeginfo_callback(lv_event_t *e);
static void face_setting_callback(lv_event_t *e);
static int ui_video_status = 0;

#ifdef CONFIG_DEVICE_LCD_TFT050_V30A05T
static bool has_bottom_bar = true;
#else
static bool has_bottom_bar = false;
#endif

typedef enum { UI_VIDEO_BACK = 0, UI_VIDEO_JPEGINFO, UI_VIDEO_REG, UI_VIDEO_SET, UI_VIDEO_COUNT } page_video_id_t;

static jz_obj_config_t page_video_configs[UI_VIDEO_COUNT] = {
    {UI_VIDEO_BACK, JZ_OBJ_TYPE_BUTTON, true, UI_VIDEO_BACK_X, UI_VIDEO_BACK_Y, 25, 25, LV_OPA_0, 0, 0x00000000,
     VIDEO_BACK_ICON, NULL, NULL, video_page_callback},
    {UI_VIDEO_JPEGINFO, JZ_OBJ_TYPE_BUTTON, true, UI_VIDEO_JPEGINFO_X, UI_VIDEO_JPEGINFO_Y, 32, 32, LV_OPA_0, 0,
     0x00000000, VIDEO_JPEGINFO_ICON, NULL, NULL, face_jpeginfo_callback},
    {UI_VIDEO_REG, JZ_OBJ_TYPE_BUTTON, true, UI_VIDEO_REG_X, UI_VIDEO_REG_Y, 32, 32, LV_OPA_0, 0, 0x00000000,
     VIDEO_REGISTER_ICON, NULL, NULL, face_reg_callback},
    {UI_VIDEO_SET, JZ_OBJ_TYPE_BUTTON, true, UI_VIDEO_SET_X, UI_VIDEO_SET_Y, 32, 32, LV_OPA_0, 0, 0x00000000,
     VIDEO_SETTING_ICON, NULL, NULL, face_setting_callback},
};

int ui_video_get_status(void)
{
    return ui_video_status;
}

static void video_page_callback(lv_event_t *e)
{
    (void)e;
    IM_LOGI("video_page_callback \n");
    kill_face_reg_timer();
    ui_video_status = 0;
    im_face_app_clear_boxes();
    face_toast_release();
    ui_switch_page(PAGE_MAIN);
    face_toast_release();
    bottom_info_bar_release();

    im_face_reg_camera_cancel();
    /* The worker returns the panel to LVGL while stopping and needs the GUI lock. */
    lv_port_lvgl_mutex_unlock();
    im_face_app_stop();
    lv_port_lvgl_mutex_lock();
    ui_set_page(NULL, PAGE_CAM);
}

static void face_reg_callback(lv_event_t *e)
{
    kill_face_reg_timer();
    im_face_reg_camera_cancel();
    im_face_app_set_mode(IM_FACE_IDLE_MODE);
    /* Clear here so the page does not inherit boxes: the worker only clears once it
     * reaches its idle branch, which can be later than this switch. */
    im_face_app_clear_boxes();
    lv_obj_t *btn = lv_event_get_target(e);
    lv_obj_t *page = lv_obj_get_parent(btn);
    create_face_reg(page);
}

static void face_jpeginfo_callback(lv_event_t *e)
{
    lv_obj_t *btn = lv_event_get_target(e);
    lv_obj_t *page = lv_obj_get_parent(btn);

    /* This page keeps the recognition running so the capture carries live face data;
     * only the on-screen boxes are hidden. */
    im_face_display_set_boxes_visible(false);
    create_face_jpeginfo_snap(page);
}

static void face_setting_callback(lv_event_t *e)
{
    kill_face_reg_timer();
    im_face_reg_camera_cancel();
    im_face_app_set_mode(IM_FACE_IDLE_MODE);
    /* Same as the registration page: drop the boxes before the settings page opens. */
    im_face_app_clear_boxes();
    lv_obj_t *btn = lv_event_get_target(e);
    lv_obj_t *page = lv_obj_get_parent(btn);
    create_face_setting(page);
}

void create_video_page(int page_id)
{
    lv_obj_t *video_obj[UI_VIDEO_COUNT] = {NULL};
    int ret;

    IM_LOGI("[FACE_BOOT] create_video_page enter page_id=%d\n",
                page_id);
    if (ui_video_status) {
        IM_LOGI("video page is running! \n");
        return;
    }

    /* The UI-side HMI registration must precede im_face_app_start(): the service may send
     * messages as soon as it starts. */
    im_ui_face_hmi_register();

    IM_LOGI("[FACE_BOOT] create_video_page call im_face_app_start\n");
    ret = im_face_app_start();
    IM_LOGI("[FACE_BOOT] create_video_page im_face_app_start ret=%d\n",
                ret);
    if (ret < 0) {
        IM_LOGE(
                     "face app start failed, ret=%d\n", ret);
        return;
    }
    lv_obj_t *page = lv_scr_act();
    lv_obj_clean(page);
    ui_set_page(NULL, PAGE_MAIN);
    ui_set_page(page, page_id);
    /* Keep the screen at the panel size. Shrinking it by the status bar height makes
     * this screen differ from the main page, which shows up as a stretched frame
     * while the camera layer is still composited during the switch. */
    lv_obj_set_size(page, get_screen_width(), get_screen_height());
    lv_obj_remove_style_all(page);
    lv_obj_set_style_bg_opa(page, LV_OPA_0, LV_PART_MAIN);

    im_status_bar_create(page);
    for (int i = 0; i < UI_VIDEO_COUNT; i++) {
        if (page_video_configs[i].visible) {
            video_obj[i] = jz_create_obj(page, &page_video_configs[i]);
            if (video_obj[i] == NULL) {
                continue;
            }
            lv_obj_set_style_bg_opa(video_obj[i], LV_OPA_TRANSP, 0);
            lv_obj_clear_flag(video_obj[i], LV_OBJ_FLAG_SCROLLABLE);
            if (page_video_configs[i].event_cb)
                lv_obj_add_event_cb(video_obj[i], page_video_configs[i].event_cb, LV_EVENT_CLICKED, &page_video_configs[i].id);
        }
    }

    if (video_obj[UI_VIDEO_BACK]) {
        lv_obj_set_ext_click_area(video_obj[UI_VIDEO_BACK], 25);
    }

    if (video_obj[UI_VIDEO_REG]) {
        lv_obj_set_ext_click_area(video_obj[UI_VIDEO_REG], 15);
    }

    if (video_obj[UI_VIDEO_JPEGINFO]) {
        lv_obj_set_ext_click_area(video_obj[UI_VIDEO_JPEGINFO], 15);
    }

    if (video_obj[UI_VIDEO_SET]) {
        lv_obj_set_ext_click_area(video_obj[UI_VIDEO_SET], 15);
    }

    create_single_toast(page);

    if(has_bottom_bar)
        create_bottom_info_bar();

    lv_obj_t *main_page = ui_get_page(PAGE_MAIN);
    if (main_page == NULL) {
        im_status_bar_update();
    }

    ui_video_status = 1;
}
