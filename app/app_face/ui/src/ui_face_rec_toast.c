#include <stdint.h>
#include <stddef.h>
#include "im_log.h"
#include "ui_video.h"
#include "face_types.h"
#include "hmi_service.h"
#include "lvgl.h"
#include "ui_face_bottom_bar.h"
#include "ui_face_reg.h"
#include "lv_port_lvgl_mutex.h"
#include "ui_common.h"
#include "ui_language_face.h"

extern lv_font_t jz_ui_font_16;

/* Configuration */
#define TOAST_SHOW_DURATION 3000 // Visible duration (ms)
#define TOAST_ANIM_DURATION 100  // Fade-in animation duration (ms)
#define TOAST_MEM_ALIGN 4        // MIPS 4-byte alignment requirement
#define TOAST_DEFAULT_FONT &jz_ui_font_16
#define TOAST_SUCCESS_COLOR 0x00C853
#define TOAST_FAIL_COLOR 0xD32F2F
#define TOAST_HORIZONTAL_PAD 130 // Total horizontal padding (20px each side)
#define TOAST_VERTICAL_PAD 60    // Total vertical padding (10px each side)
#define TOAST_POS_UNDER_CENTER 150

/* Global singleton state */
static lv_obj_t *g_toast_container = NULL;
static lv_obj_t *g_toast_label = NULL;
static lv_timer_t *g_hide_timer = NULL;
static lv_style_t g_toast_style;

/**
 * @brief Check 4-byte alignment of an address
 */
static bool is_addr_aligned(const void *ptr)
{
    if (ptr == NULL)
        return false;
    return (((uint32_t)ptr & (TOAST_MEM_ALIGN - 1)) == 0);
}

/**
 * @brief Initialise the toast style
 */
static void toast_style_init(void)
{
    static bool style_inited = false;
    if (style_inited)
        return;

    lv_style_init(&g_toast_style);
    lv_style_set_radius(&g_toast_style, 8);
    lv_style_set_pad_all(&g_toast_style, 16);
    lv_style_set_bg_opa(&g_toast_style, LV_OPA_100);
    lv_style_set_opa(&g_toast_style, LV_OPA_20);

    style_inited = true;
}

/**
 * @brief Animation callback
 */
static void toast_anim_exec(lv_style_t *style, int32_t value)
{
    if (style == NULL || g_toast_container == NULL)
        return;
    // Double check: the style is valid and the container is alive
    if (style && g_toast_container && lv_obj_is_valid(g_toast_container)) {
        lv_style_set_opa(style, value);
        lv_obj_refresh_style(g_toast_container, 0, LV_STYLE_OPA);
    }
}

/**
 * @brief LVGL 8.3.9 compatible hide (replaces lv_obj_set_hidden(obj, true))
 */
static void obj_hide(lv_obj_t *obj)
{
    if (obj == NULL)
        return;
    lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN); // add the hidden flag
}

/**
 * @brief LVGL 8.3.9 compatible show (replaces lv_obj_set_hidden(obj, false))
 */
static void obj_show(lv_obj_t *obj)
{
    if (obj == NULL)
        return;
    lv_obj_clear_flag(obj, LV_OBJ_FLAG_HIDDEN); // clear the hidden flag
}

/**
 * @brief Timed hide callback
 */
static void hide_timer_cb(lv_timer_t *timer)
{
    (void)timer;
    // Safety check: the container exists and is valid
    if (g_toast_container && lv_obj_is_valid(g_toast_container)) {
        obj_hide(g_toast_container); // hide through the compatibility helper
        lv_style_set_opa(&g_toast_style, LV_OPA_0);
        lv_obj_refresh_style(g_toast_container, 0, LV_STYLE_OPA);
    }
    if (g_hide_timer != NULL) {
        lv_timer_del(g_hide_timer);
        g_hide_timer = NULL;
    }
}

/**
 * @brief Delete the previous timer
 */
void cleanup_old_timer(void)
{
    if (g_hide_timer != NULL) {
        lv_timer_pause(g_hide_timer);
        lv_timer_del(g_hide_timer);
        g_hide_timer = NULL;
    }
}

/**
 * @brief Delete the timer and the animation (a stack animation must be stopped manually)
 */
void cleanup_resources(void)
{

    // 1. Stop the related animations (removes the stack animation from the LVGL queue)
    // 1st argument: the variable the animation is bound to (the style here)
    // 2nd argument: the animation callback (matches the animation to stop)
    lv_anim_del(&g_toast_style, (lv_anim_exec_xcb_t)toast_anim_exec);

    // 2. Delete the timer
    if (g_hide_timer) {
        lv_timer_del(g_hide_timer);
        g_hide_timer = NULL;
    }
}

/**
 * @brief Create the global toast container
 */
bool create_single_toast(lv_obj_t *parent)
{
    if (g_toast_container != NULL)
        return true;

    lv_obj_t *curr_screen = parent; // lv_scr_act();
    if (curr_screen == NULL || !is_addr_aligned(curr_screen)) {
        LV_LOG_ERROR("Toast: invalid screen");
        return false;
    }

    g_toast_container = lv_obj_create(curr_screen);
    if (g_toast_container == NULL || !is_addr_aligned(g_toast_container)) {
        LV_LOG_ERROR("Toast: create container failed");
        if (g_toast_container != NULL)
            lv_obj_del(g_toast_container);
        g_toast_container = NULL;
        return false;
    }

    // Initial state: hidden (through the flag)
    // lv_obj_center(g_toast_container);
    lv_obj_align(g_toast_container, LV_ALIGN_CENTER, 0, TOAST_POS_UNDER_CENTER);
    lv_obj_clear_flag(g_toast_container, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_style(g_toast_container, &g_toast_style, 0);
    obj_hide(g_toast_container); // hide initially

    g_toast_label = lv_label_create(g_toast_container);
    if (g_toast_label == NULL || !is_addr_aligned(g_toast_label)) {
        LV_LOG_ERROR("Toast: create label failed");
        lv_obj_del(g_toast_container);
        g_toast_container = NULL;
        g_toast_label = NULL;
        return false;
    }

    lv_obj_set_style_text_color(g_toast_label, lv_color_white(), 0);
    lv_obj_set_style_text_font(g_toast_label, TOAST_DEFAULT_FONT, 0);
    lv_obj_center(g_toast_label);

    return true;
}

/**
 * @brief Public API: update the toast
 */
void update_face_recognition_result(bool success, const char *text)
{
    if (ui_get_current_page_id() != PAGE_CAM) {
        return;
    }

    if (!ui_video_get_status()) {
        printf("update_face_recognition_result \n");
        return;
    }

    lv_port_lvgl_mutex_lock();
    toast_style_init();

    // cleanup_old_timer();

    // Clean up the previous resources first (no leftover animation or timer)
    cleanup_resources();

    // Update the text
    // const char *show_text = text ? text : (success ? "recognition ok" : "recognition failed");
    char show_text[64] = {0};
    sprintf(show_text, "%s %s", text, UI_FACE_REC_SUCESS);
    lv_label_set_text(g_toast_label, show_text);

    // Update the background colour
    lv_color_t bg_color = success ? lv_color_hex(TOAST_SUCCESS_COLOR) : lv_color_hex(TOAST_FAIL_COLOR);
    lv_style_set_bg_color(&g_toast_style, bg_color);
    lv_obj_refresh_style(g_toast_container, 0, LV_STYLE_BG_COLOR);

    // Resize
    lv_obj_update_layout(g_toast_label);
    lv_coord_t toast_w = lv_obj_get_width(g_toast_label) + TOAST_HORIZONTAL_PAD;
    lv_coord_t toast_h = lv_obj_get_height(g_toast_label) + TOAST_VERTICAL_PAD;
    lv_obj_set_size(g_toast_container, toast_w, toast_h);

    // Show and start the animation (through the compatibility helper)
    obj_show(g_toast_container);
    lv_anim_t fade_anim;
    lv_anim_init(&fade_anim);
    lv_anim_set_var(&fade_anim, &g_toast_style);
    lv_anim_set_values(&fade_anim, LV_OPA_0, LV_OPA_90);
    lv_anim_set_time(&fade_anim, TOAST_ANIM_DURATION);
    lv_anim_set_exec_cb(&fade_anim, (lv_anim_exec_xcb_t)toast_anim_exec);
    lv_anim_start(&fade_anim);

    // Start the hide timer
    g_hide_timer = lv_timer_create(hide_timer_cb, TOAST_SHOW_DURATION, NULL);
    if (g_hide_timer != NULL) {
        lv_timer_set_repeat_count(g_hide_timer, 1);
    }
    lv_port_lvgl_mutex_unlock();
}

/**
 * @brief Handle face status toasts (JZ_FACE_CMD_STATUS_* commands)
 * @param cmd      Command (im_face_cmd_t) taken from msg->cmd
 * @param face_msg Face payload, may be NULL (e.g. "recognising" has none); each branch checks it
 */
void update_face_status_toast(im_face_cmd_t cmd, const im_face_message_t *face_msg)
{
    /* Batch registration status (reads batch_reg_stat) */
    if (cmd == IM_FACE_CMD_STATUS_REG) {
        if (face_msg == NULL) {
            IM_LOGW("face REG msg without payload\n");
            return;
        }
        lv_port_lvgl_mutex_lock();
        ui_face_batch_reg_status_handler(cmd, face_msg);
        lv_port_lvgl_mutex_unlock();
        return;
    }

    /* Duplicate registration toast (reads name) */
    if (cmd == IM_FACE_CMD_STATUS_REG_DUP) {
        if (face_msg == NULL) {
            IM_LOGW("face REG_DUP msg without payload\n");
            return;
        }
        lv_port_lvgl_mutex_lock();
        if (ui_get_current_page_id() != PAGE_CAM || !ui_video_get_status()) {
            lv_port_lvgl_mutex_unlock();
            return;
        }

        const char *name = face_msg->name[0] ? face_msg->name : "";

        /* Stop the registration flow: close the timer and clean up the UI */
        kill_face_reg_timer();

        /* Show the duplicate-registration dialog directly */
        ui_face_show_reg_registed_dialog(name);
        lv_port_lvgl_mutex_unlock();
        return;
    }

    /* Recognition status/result: this board (5.0" MIPI TFT V30A05T) shows it in the bottom
     * status bar text. The code below targets other panels and is kept commented out:
     *   if (cmd == IM_FACE_CMD_STATUS_REC_SUCCESS && face_msg != NULL) {
     *       update_face_recognition_result(face_msg->sucess, face_msg->name);
     *   }
     */
    update_rec_status(cmd, face_msg);

    return;
}

/**
 * @brief Release all resources when leaving the page
 */
void face_toast_release(void)
{
    // 1. Stop the animation and the timer first (before destroying the objects)
    cleanup_resources();

    // 2. Destroy the UI objects (children before parents)
    if (g_toast_label && lv_obj_is_valid(g_toast_label)) {
        // lv_obj_del(g_toast_label);
        g_toast_label = NULL;
    }
    if (g_toast_container && lv_obj_is_valid(g_toast_container)) {
        // lv_obj_del(g_toast_container);
        g_toast_container = NULL;
    }
}
