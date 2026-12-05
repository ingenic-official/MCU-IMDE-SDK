#include <stdio.h>
#include <string.h>
#include "im_log.h"
#include "face_types.h"
#include "ui_video.h"
#include "hmi_service.h"
#include "ui_face_bottom_bar.h"
#include "lvgl.h"
#include "lv_port_lvgl_mutex.h"
#include "ui_common.h"
#include "ui_language_face.h"

// Global object pointers
static lv_obj_t *user_count_label = NULL;
static lv_obj_t *status_textarea = NULL;
#define FACE_BAR_DEFAULT_FONT &jz_ui_font_16

#define UI_VIDEO_BOTTOM_BAR 164
static char dev_name[16] = "JZ-S10-REC-001";

/**
 * Mask a name: keep the first character and replace the rest with '*'
 * @param src_name  Source name (e.g. "Alice")
 * @param encoding  Encoding type (UTF8/GBK)
 * @param dest_buf  Output buffer storing the masked string
 * @param buf_size  Buffer size (at least 32 bytes is recommended for long names)
 */
static void mask_name(const char *src_name, char *dest_buf, uint16_t buf_size) {
    // Validate the output buffer before clearing the result.
    if (dest_buf == NULL || buf_size == 0) {
        return;
    }

    // Step 1: clear the buffer (avoid stale data)
    memset(dest_buf, 0, buf_size);
    if (src_name == NULL || buf_size < 4) {
        return;
    }

    uint16_t src_len = strlen(src_name);
    if (src_len == 0) { // empty name
        return;
    }

    // Step 2: detect the length of the first UTF-8 character (1/2/3 bytes)
    uint16_t first_char_len = 1; // default 1 byte (ASCII)
    if ((src_name[0] & 0xE0) == 0xC0) { // UTF-8 2-byte character (first byte 110xxxxx)
        first_char_len = 2;
    } else if ((src_name[0] & 0xF0) == 0xE0) { // UTF-8 3-byte character (CJK, first byte 1110xxxx)
        first_char_len = 3;
    }

    // Keep the first-character length within the string (avoid overrun)
    if (first_char_len > src_len) {
        first_char_len = src_len;
    }

    // Step 3: star count = total characters - 1 (the first character is kept)
    // total characters = the first character + the characters in the remaining bytes
    uint16_t remaining_bytes = src_len - first_char_len; // bytes after the first character

    // Count the remaining characters following the UTF-8 rules
    uint16_t remaining_char_count = 0;
    uint16_t i = 0;
    while (i < remaining_bytes) {
        if ((src_name[first_char_len + i] & 0xF0) == 0xE0) { // 3-byte CJK character
            remaining_char_count++;
            i += 3;
        } else if ((src_name[first_char_len + i] & 0xE0) == 0xC0) { // 2-byte character
            remaining_char_count++;
            i += 2;
        } else { // 1-byte character (ASCII)
            remaining_char_count++;
            i += 1;
        }
    }

    uint16_t star_count = remaining_char_count; // one '*' per remaining character

    memcpy(dest_buf, src_name, first_char_len);

    // Append the stars (leave room for the terminator)
    for (uint16_t j = 0; j < star_count && (strlen(dest_buf) + 2) < buf_size; j++) {
        strncat(dest_buf, "*", 1);
    }

    // Debug print
    IM_LOGI("[调试] 原始名字：%s，首字符长度：%d，star数量：%d，处理后：%s\n",
           src_name, first_char_len, star_count, dest_buf);
}

// Registered user count update
void update_registered_count(int count)
{
    if (!user_count_label || !lv_obj_is_valid(user_count_label)) return;
    char buf[32];
    snprintf(buf, sizeof(buf), UI_FACE_REG_COUNT_VALUE_FMT, count);
    lv_label_set_text(user_count_label, buf);
}

// Append a recognition status line (limited lines, no scrolling)
static void append_status(const char *status)
{
    if (!status_textarea || !status || !lv_obj_is_valid(status_textarea)) return;

    IM_LOGD("append_status status:%s \n", status);
    lv_label_set_text(status_textarea, status);

}

// Recognition status update
void update_rec_status(im_face_cmd_t cmd, const im_face_message_t *face_msg)
{
    if (ui_get_current_page_id() != PAGE_CAM) {
        return;
    }

    if (!ui_video_get_status()) {
        IM_LOGI("update_face_recognition_result \n");
        return;
    }

    lv_port_lvgl_mutex_lock();

    /* "recognising" carries no payload, the other branches do read it */
    if (face_msg == NULL && cmd != IM_FACE_CMD_STATUS_REC) {
        IM_LOGW("face status msg without payload, cmd: %d\n", (int)cmd);
        lv_port_lvgl_mutex_unlock();
        return;
    }

    if (!status_textarea || !lv_obj_is_valid(status_textarea))
    {
        lv_port_lvgl_mutex_unlock();
        return;
    }

    if(cmd == IM_FACE_CMD_STATUS_REC_SUCCESS)
    {
        char buf[64] = {0};
        char name_enc[64] = {0};
        mask_name(face_msg->name, name_enc, sizeof(name_enc));
        sprintf(buf, "%s %s", name_enc, UI_FACE_REC_SUCESS);
        lv_label_set_text(status_textarea, buf);
    }
    else if(cmd == IM_FACE_CMD_STATUS_REG_COUNT){
        update_registered_count(face_msg->reg_count);
    }
    else if(cmd == IM_FACE_CMD_STATUS_REC)
    {
        int index = (int)cmd;
        append_status(UI_FACE_REC_DOING);
        IM_LOGI("update_rec_status index:%d %s \n", index, UI_FACE_REC_DOING);
    }
    lv_port_lvgl_mutex_unlock();
}

// Create the bottom info bar
void create_bottom_info_bar(void)
{
    // 1. Root container
    lv_obj_t *main_cont = lv_obj_create(lv_scr_act());
    lv_obj_set_size(main_cont, LV_HOR_RES, UI_VIDEO_BOTTOM_BAR);
    lv_obj_set_pos(main_cont, 0, LV_VER_RES - UI_VIDEO_BOTTOM_BAR);
    lv_obj_set_layout(main_cont, LV_LAYOUT_FLEX);
    lv_obj_set_flex_flow(main_cont, LV_FLEX_FLOW_ROW);
    lv_obj_clear_flag(main_cont, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scrollbar_mode(main_cont, LV_SCROLLBAR_MODE_OFF);

    lv_obj_set_style_bg_color(main_cont, lv_color_hex(0xE6F2FF), 0);
    lv_obj_set_style_border_width(main_cont, 0, 0);
    lv_obj_set_style_radius(main_cont, 0, 0);
    lv_obj_set_style_pad_left(main_cont, 0, 0);
    lv_obj_set_style_pad_right(main_cont, 0, 0);
    lv_obj_set_style_pad_all(main_cont, 0, 0);

    // 2. Left container
    lv_obj_t *left_cont = lv_obj_create(main_cont);
    lv_obj_set_size(left_cont, LV_HOR_RES/2, UI_VIDEO_BOTTOM_BAR);
    lv_obj_set_layout(left_cont, LV_LAYOUT_FLEX);
    lv_obj_set_flex_flow(left_cont, LV_FLEX_FLOW_COLUMN); // vertical layout
    lv_obj_set_style_bg_opa(left_cont, LV_OPA_0, 0);
    lv_obj_set_style_border_width(left_cont, 0, 0);
    // Top padding set to 20px
    lv_obj_set_style_pad_top(left_cont, 20, 0);
    lv_obj_set_style_pad_bottom(left_cont, 0, 0);
    lv_obj_set_style_pad_left(left_cont, 30, 0); // no extra left padding inside
    lv_obj_set_style_pad_right(left_cont, 0, 0); // no extra right padding inside
    lv_obj_set_scrollbar_mode(left_cont, LV_SCROLLBAR_MODE_OFF);

    // Device name title
    lv_obj_t *device_label = lv_label_create(left_cont);
    lv_label_set_text(device_label, UI_DEV_NAME_TITLE);
    lv_obj_set_style_pad_all(device_label, 0, 0);
    lv_obj_set_style_text_font(device_label, FACE_BAR_DEFAULT_FONT, 0);
    lv_obj_set_style_text_color(device_label, lv_color_hex(0x333333), LV_PART_MAIN);

    // Device name value (2px below the title)
    lv_obj_t *device_value = lv_label_create(left_cont);
    lv_label_set_text(device_value, dev_name);
    lv_obj_set_style_pad_all(device_label, 0, 0);
    lv_obj_set_style_text_font(device_value, FACE_BAR_DEFAULT_FONT, 0);
    lv_obj_set_style_text_color(device_value, lv_color_hex(0x0066CC), 0);
    //lv_obj_set_style_pad_top(device_value, 2, LV_PART_MAIN);  // keep only 2px spacing

    // Registered user count title
    lv_obj_t *count_label = lv_label_create(left_cont);
    lv_label_set_text(count_label, UI_FACE_REG_COUNT_TITLE);
    lv_obj_set_style_pad_all(count_label, 0, 0);
    // Use the system font consistently in case FACE_BAR_DEFAULT_FONT is invalid
    lv_obj_set_style_text_font(count_label, FACE_BAR_DEFAULT_FONT, 0);
    lv_obj_set_style_text_color(count_label, lv_color_hex(0x333333), 0);

    // Registered user count value (full width so it stays visible)
    user_count_label = lv_label_create(left_cont);
    lv_obj_set_style_pad_all(user_count_label, 0, 0);
    char count_text[32];
    snprintf(count_text, sizeof(count_text), UI_FACE_REG_COUNT_VALUE_FMT, 0);
    lv_label_set_text(user_count_label, count_text);
    lv_obj_set_style_text_font(user_count_label, FACE_BAR_DEFAULT_FONT, 0);  // same font as the title
    lv_obj_set_style_text_color(user_count_label, lv_color_hex(0x0066CC), LV_PART_MAIN);

    // 3. Right container
    lv_obj_t *right_cont = lv_obj_create(main_cont);
    lv_obj_set_size(right_cont, LV_HOR_RES / 2, UI_VIDEO_BOTTOM_BAR);
    lv_obj_set_layout(right_cont, LV_LAYOUT_FLEX);
    lv_obj_set_flex_flow(right_cont, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_bg_opa(right_cont, LV_OPA_0, LV_PART_MAIN);
    lv_obj_set_style_border_width(right_cont, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_top(right_cont, 20, LV_PART_MAIN);  // same top padding as the left container
    lv_obj_clear_flag(right_cont, LV_OBJ_FLAG_SCROLLABLE);

    // 3.1 Status title
    lv_obj_t *status_title = lv_label_create(right_cont);
    lv_label_set_text(status_title, UI_FACE_REC_STATUS);
    lv_obj_set_style_text_font(status_title, FACE_BAR_DEFAULT_FONT, LV_PART_MAIN);
    lv_obj_set_style_text_color(status_title, lv_color_hex(0x333333), LV_PART_MAIN);
    lv_obj_set_style_pad_bottom(status_title, 5, LV_PART_MAIN);

    // 3.2 Status text area
    status_textarea = lv_label_create(right_cont);
    lv_label_set_text(status_textarea, UI_FACE_REC_DOING);
    lv_obj_set_style_text_font(status_textarea, FACE_BAR_DEFAULT_FONT, LV_PART_MAIN);
    lv_obj_set_style_text_color(status_textarea, lv_color_hex(0x008000), LV_PART_MAIN);
    lv_obj_set_style_pad_bottom(status_textarea, 5, LV_PART_MAIN);

}

/**
 * @brief Release all resources when leaving the page
 */
void bottom_info_bar_release(void)
{
    // 2. Destroy the UI objects (children before parents)
    if (user_count_label && lv_obj_is_valid(user_count_label)) {
        user_count_label = NULL;
    }
    if (status_textarea && lv_obj_is_valid(status_textarea)) {
        status_textarea = NULL;
    }
}
