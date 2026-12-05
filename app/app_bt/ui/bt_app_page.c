/**
 * @file bt_app_page.c
 * @brief Bluetooth app page: device cards, audio library and playback.
 *
 * Layout follows a phone's Bluetooth settings screen: a scrollable page of
 * white cards, section headers and divider-separated rows. The status card
 * keeps the record disc; device discovery uses one card for bonded devices and
 * one for inquiry results, refreshed by the icon in the second header.
 *
 * The page starts the app on entry; its Back arrow stops the radio, releases
 * the audio Player (sink role) and returns home. A timer refreshes the status
 * labels, the lists and the status bar.
 */

#include "bt_app_page.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

#include "bt_app.h"
#include "bt_app_files.h"
#include "bt_app_language.h"
#include "im_bt_service.h"
#include "im_config.h"
#include "im_log.h"
#include "im_status_bar.h"
#include "jz_lvgl_widget.h"
#include "ui_common.h"
#include "ui_config.h"

#define IM_BT_APP_REFRESH_MS 500U
#define IM_BT_APP_SCAN_MS 10000U
/* Visible rows per list; the page scrolls, the inquiry cache holds 16. */
#define IM_BT_APP_LIST_ROWS 16U
#define IM_BT_APP_ROW_HEIGHT 56
#define IM_BT_APP_HEADER_H 56
#define IM_BT_APP_MARGIN 16
/* Raw .pcm files carry no header, so the app fixes the format: 16 kHz mono,
 * 16-bit little-endian. */
#define IM_BT_APP_PCM_RATE_HZ 16000U
#define IM_BT_APP_PCM_CHANNELS 1U

/* Phone-style palette. */
#define BT_UI_PAGE_BG    0xF2F3F5
#define BT_UI_CARD       0xFFFFFF
#define BT_UI_TEXT       0x1C1C1E
#define BT_UI_MUTED      0x8A8F98
#define BT_UI_ACCENT     0x3b72c8
#define BT_UI_DIVIDER    0xE5E5EA
#define BT_UI_PILL       0xEDF3F8
#define BT_UI_DISC       0x2B3D52
#define BT_UI_DISC_RING  0x4B6076
#define BT_UI_DISC_HL    0x7FB2FF

static lv_obj_t *s_page;
static lv_timer_t *s_refresh_timer;

static lv_obj_t *s_role_btn;
static lv_obj_t *s_role_label;
static im_bt_role_t s_display_role;

static lv_obj_t *s_state_value;
static lv_obj_t *s_peer_value;
static lv_obj_t *s_stream_value;
static lv_obj_t *s_files_row;
static lv_obj_t *s_disconnect_row;
static lv_obj_t *s_footnote;

static lv_obj_t *s_name_row;
static lv_obj_t *s_name_value;
static lv_obj_t *s_name_overlay;
static lv_obj_t *s_name_ta;
static lv_obj_t *s_name_kb;

static lv_obj_t *s_disc_arc;
static int32_t s_disc_anim_var;
static bool s_disc_playing;

static lv_obj_t *s_paired_header;
static lv_obj_t *s_paired_list;
static lv_obj_t *s_scan_header;
static lv_obj_t *s_scan_list;
static lv_obj_t *s_scan_btn;

static lv_obj_t *s_files_header;
static lv_obj_t *s_files_list;
static lv_obj_t *s_files_controls;
static lv_obj_t *s_file_status;
static lv_obj_t *s_pause_label;

static lv_obj_t *s_sink_hint;

static bool s_scanning;
static uint32_t s_scan_end_tick;
static uint8_t s_paired_addr[IM_BT_SERVICE_BONDED_MAX][IM_BT_ADDR_LEN];
static uint8_t s_scan_addr[IM_BT_APP_LIST_ROWS][IM_BT_ADDR_LEN];
static uint32_t s_paired_sig;
static bool s_paired_sig_valid;
/* Bond removal waiting for the inquiry to release GAP. */
static bool s_forget_pending;
static uint8_t s_forget_addr[IM_BT_ADDR_LEN];
static uint32_t s_scan_sig;
static bool s_scan_sig_valid;

static bool s_files_view;
static im_bt_app_files_t s_files;
static uint32_t s_files_revision;

static void im_bt_app_list_row_cb(lv_event_t *e);
static void im_bt_app_list_forget_cb(lv_event_t *e);

/* ------------------------------------------------------------- file playback */

static void im_bt_app_file_entry_cb(lv_event_t *event)
{
    if (!s_files_view || im_bt_app_state_get() != IM_BT_APP_STATE_READY) {
        return;
    }
    /* The row keeps its entry index as object user data; the event callback
     * itself is registered without user data (reading that always gave 0 and
     * replayed the first file). */
    uintptr_t index = (uintptr_t)lv_obj_get_user_data(lv_event_get_target(event));
    const im_bt_app_file_entry_t *entry;
    const char *ext;
    error_code_t ret;

    if (index >= s_files.count) {
        return;
    }
    entry = &s_files.entries[index];
    ext = strrchr(entry->name, '.');
    if (ext != NULL && strcasecmp(ext, ".pcm") == 0) {
        im_bt_source_pcm_format_t format = {IM_BT_APP_PCM_RATE_HZ, IM_BT_APP_PCM_CHANNELS};
        ret = im_bt_service_source_play_pcm_file(entry->path, &format);
    } else {
        ret = im_bt_service_source_play_file(entry->path);
    }
    if (ret != IM_OK) {
        lv_label_set_text(s_file_status, ret == IM_ERR_NOT_READY ? UI_BT_APP_CONNECT_FIRST
                                         : ret == IM_ERR_BUSY    ? UI_BT_APP_PLAYING
                                                                 : UI_BT_APP_FILE_ERROR);
        IM_LOGW("bt file request rejected: %d", (int)ret);
    }
}

static void im_bt_app_file_tool_cb(lv_event_t *event)
{
    if (!s_files_view || im_bt_app_state_get() != IM_BT_APP_STATE_READY) {
        return;
    }
    uintptr_t action = (uintptr_t)lv_event_get_user_data(event);

    if (action == 0U) {
        im_bt_source_file_status_t status;
        (void)im_bt_service_source_file_status_get(&status);
        (void)im_bt_service_source_pause(status.state != IM_BT_SOURCE_FILE_PAUSED);
    } else {
        (void)im_bt_service_source_stop();
    }
}

static void im_bt_app_files_open_cb(lv_event_t *event)
{
    (void)event;
    s_files_view = true;
    s_files_revision = UINT32_MAX;
    (void)im_bt_app_files_request();
}

static void im_bt_app_files_close_cb(lv_event_t *event)
{
    (void)event;
    s_files_view = false;
}

static void im_bt_app_disconnect_cb(lv_event_t *event)
{
    error_code_t ret;

    (void)event;
    if (im_bt_app_state_get() != IM_BT_APP_STATE_READY) {
        return;
    }
    ret = im_bt_service_disconnect();
    if ((ret != IM_OK) && (ret != IM_ERR_BUSY)) {
        IM_LOGW("bt app: disconnect failed: %d", (int)ret);
    }
}

static void im_bt_app_addr_string(const uint8_t *addr, char *buf, size_t len)
{
    (void)snprintf(buf, len, "%02X:%02X:%02X:%02X:%02X:%02X", (unsigned)addr[0], (unsigned)addr[1],
                   (unsigned)addr[2], (unsigned)addr[3], (unsigned)addr[4], (unsigned)addr[5]);
}

/* Parent directory of a file path, with its trailing slash. */
static void im_bt_app_parent_path(const char *path, char *buf, size_t len)
{
    const char *slash = strrchr(path, '/');
    size_t size;

    if ((slash == NULL) || (len == 0U)) {
        if (len != 0U) {
            buf[0] = '\0';
        }
        return;
    }
    size = (size_t)(slash - path) + 1U;
    if (size >= len) {
        size = len - 1U;
    }
    memcpy(buf, path, size);
    buf[size] = '\0';
}

static uint32_t im_bt_app_sig_add(uint32_t sig, const uint8_t *addr, const char *name)
{
    uint32_t i;

    for (i = 0U; i < IM_BT_ADDR_LEN; i++) {
        sig = (sig ^ addr[i]) * 16777619U;
    }
    if (name != NULL) {
        for (i = 0U; name[i] != '\0'; i++) {
            sig = (sig ^ (uint8_t)name[i]) * 16777619U;
        }
    }
    return sig;
}

static bool im_bt_app_source_ready(void)
{
    im_bt_status_t status;
    return im_bt_app_state_get() == IM_BT_APP_STATE_READY && im_bt_service_get_status(&status) == IM_OK &&
           status.role == IM_BT_ROLE_SOURCE && status.role_state == IM_BT_ROLE_READY &&
           status.enabled && !status.connection_busy;
}

/* --------------------------------------------------------------- page parts */

static void im_bt_app_divider(lv_obj_t *parent)
{
    lv_obj_t *line = lv_obj_create(parent);

    lv_obj_set_size(line, lv_pct(100), 1);
    lv_obj_set_style_bg_color(line, lv_color_hex(BT_UI_DIVIDER), 0);
    lv_obj_set_style_bg_opa(line, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(line, 0, 0);
    lv_obj_set_style_radius(line, 0, 0);
    lv_obj_set_style_pad_all(line, 0, 0);
    lv_obj_align(line, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_clear_flag(line, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
}

static lv_obj_t *im_bt_app_list_card(lv_obj_t *parent)
{
    lv_obj_t *card = lv_obj_create(parent);

    lv_obj_set_width(card, lv_pct(100));
    lv_obj_set_height(card, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_color(card, lv_color_hex(BT_UI_CARD), 0);
    lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(card, 12, 0);
    lv_obj_set_style_border_width(card, 0, 0);
    lv_obj_set_style_pad_all(card, 0, 0);
    lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);
    return card;
}

static void im_bt_app_list_empty(lv_obj_t *list, const char *text)
{
    lv_obj_t *label = lv_label_create(list);

    lv_label_set_text(label, text);
    lv_obj_set_width(label, lv_pct(100));
    lv_obj_set_style_text_font(label, &jz_ui_font_16, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(BT_UI_MUTED), 0);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_LEFT, 0);
    lv_obj_set_style_pad_all(label, 16, 0);
}

static lv_obj_t *im_bt_app_section_header(lv_obj_t *parent, const char *text)
{
    lv_obj_t *row = lv_obj_create(parent);
    lv_obj_t *label;

    lv_obj_set_size(row, lv_pct(100), 28);
    lv_obj_set_style_bg_opa(row, LV_OPA_0, 0);
    lv_obj_set_style_border_width(row, 0, 0);
    lv_obj_set_style_pad_all(row, 0, 0);
    lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);

    label = lv_label_create(row);
    lv_label_set_text(label, text);
    lv_obj_set_style_text_font(label, &jz_ui_font_16, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(BT_UI_MUTED), 0);
    lv_obj_align(label, LV_ALIGN_LEFT_MID, 0, 0);
    return row;
}

/* One white row: leading glyph, single-line name, optional trailing widget. */
static lv_obj_t *im_bt_app_device_row(lv_obj_t *list, const char *title_text, uint32_t index,
                                   const char *symbol, lv_event_cb_t cb, int title_width_pct)
{
    lv_obj_t *row = lv_btn_create(list);
    lv_obj_t *icon;
    lv_obj_t *title;

    lv_obj_set_size(row, lv_pct(100), IM_BT_APP_ROW_HEIGHT);
    lv_obj_set_style_bg_color(row, lv_color_hex(BT_UI_CARD), 0);
    lv_obj_set_style_bg_opa(row, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(row, 0, 0);
    lv_obj_set_style_border_width(row, 0, 0);
    lv_obj_set_style_pad_all(row, 0, 0);
    lv_obj_set_user_data(row, (void *)(uintptr_t)index);
    if (cb != NULL) {
        lv_obj_add_event_cb(row, cb, LV_EVENT_CLICKED, NULL);
    }

    icon = lv_label_create(row);
    lv_label_set_text(icon, symbol);
    lv_obj_set_style_text_font(icon, &lv_font_montserrat_16, 0);
    lv_obj_set_style_text_color(icon, lv_color_hex(BT_UI_TEXT), 0);
    lv_obj_align(icon, LV_ALIGN_LEFT_MID, 16, 0);

    title = lv_label_create(row);
    lv_label_set_text(title, title_text);
    lv_label_set_long_mode(title, LV_LABEL_LONG_DOT);
    lv_obj_set_width(title, lv_pct(title_width_pct));
    lv_obj_set_style_text_font(title, &jz_ui_font_16, 0);
    lv_obj_set_style_text_color(title, lv_color_hex(BT_UI_TEXT), 0);
    lv_obj_align(title, LV_ALIGN_LEFT_MID, 44, 0);

    im_bt_app_divider(row);
    return row;
}

static void im_bt_app_paired_row_add(uint32_t index, const uint8_t *addr, const char *name)
{
    char addr_text[24];
    lv_obj_t *row;
    lv_obj_t *forget;
    lv_obj_t *forget_label;

    im_bt_app_addr_string(addr, addr_text, sizeof(addr_text));
    /* The bond store keeps addresses only; a name is shown when the peer was
     * seen by an inquiry, otherwise the address is all there is. */
    row = im_bt_app_device_row(s_paired_list, (name != NULL && name[0] != '\0') ? name : addr_text,
                            index, LV_SYMBOL_BLUETOOTH, im_bt_app_list_row_cb, 58);

    forget = lv_btn_create(row);
    lv_obj_set_size(forget, 64, 28);
    lv_obj_set_style_radius(forget, 14, 0);
    lv_obj_set_style_bg_color(forget, lv_color_hex(BT_UI_PILL), 0);
    lv_obj_set_style_border_width(forget, 0, 0);
    lv_obj_align(forget, LV_ALIGN_RIGHT_MID, -16, 0);
    lv_obj_set_user_data(forget, (void *)(uintptr_t)index);
    lv_obj_add_event_cb(forget, im_bt_app_list_forget_cb, LV_EVENT_CLICKED, NULL);

    forget_label = lv_label_create(forget);
    lv_label_set_text(forget_label, UI_BT_APP_FORGET);
    lv_obj_set_style_text_font(forget_label, &jz_ui_font_16, 0);
    lv_obj_set_style_text_color(forget_label, lv_color_hex(BT_UI_ACCENT), 0);
    lv_obj_center(forget_label);
}

/* --------------------------------------------------------------- list build */

static void im_bt_app_paired_refresh(void)
{
    uint8_t bonded[IM_BT_SERVICE_BONDED_MAX][IM_BT_ADDR_LEN];
    const char *names[IM_BT_SERVICE_BONDED_MAX] = {0};
    im_bt_scan_result_t results[IM_BT_APP_LIST_ROWS];
    uint32_t result_count = 0U;
    uint32_t bonded_count = 0U;
    uint32_t sig = 2166136261U;
    uint32_t i;
    uint32_t j;

    if (s_paired_list == NULL) {
        return;
    }
    for (i = 0U; i < IM_BT_SERVICE_BONDED_MAX; i++) {
        if (im_bt_service_bonded_addr_get((uint8_t)i, bonded[bonded_count]) == IM_OK) {
            bonded_count++;
        }
    }
    /* Names come from the current inquiry cache; the bond store has none. */
    if (im_bt_service_scan_results_get(results, IM_BT_APP_LIST_ROWS, &result_count) != IM_OK) {
        result_count = 0U;
    }
    for (i = 0U; i < bonded_count; i++) {
        for (j = 0U; j < result_count; j++) {
            if ((memcmp(results[j].addr, bonded[i], IM_BT_ADDR_LEN) == 0) &&
                (results[j].name[0] != '\0')) {
                names[i] = results[j].name;
                break;
            }
        }
        sig = im_bt_app_sig_add(sig, bonded[i], names[i]);
    }
    if (s_paired_sig_valid && (sig == s_paired_sig)) {
        return;
    }
    s_paired_sig = sig;
    s_paired_sig_valid = true;

    lv_obj_clean(s_paired_list);
    for (i = 0U; i < bonded_count; i++) {
        memcpy(s_paired_addr[i], bonded[i], IM_BT_ADDR_LEN);
        im_bt_app_paired_row_add(i, bonded[i], names[i]);
    }
    if (bonded_count == 0U) {
        im_bt_app_list_empty(s_paired_list, UI_BT_APP_NO_DEVICES);
    }
}

static void im_bt_app_scan_refresh(void)
{
    im_bt_scan_result_t results[IM_BT_APP_LIST_ROWS];
    uint32_t count = 0U;
    uint32_t sig = 2166136261U;
    uint32_t i;

    if (s_scan_list == NULL) {
        return;
    }
    if (s_scanning && ((int32_t)(lv_tick_get() - s_scan_end_tick) >= 0)) {
        (void)im_bt_service_scan_stop();
        s_scanning = false;
        s_scan_sig_valid = false;
    }
    if (im_bt_service_scan_results_get(results, IM_BT_APP_LIST_ROWS, &count) != IM_OK) {
        count = 0U;
    }
    for (i = 0U; i < count; i++) {
        sig = im_bt_app_sig_add(sig, results[i].addr, results[i].name);
    }
    sig = (sig * 16777619U) ^ (s_scanning ? 0x9e3779b9U : 0U);

    if (s_scan_sig_valid && (sig == s_scan_sig)) {
        return;
    }
    s_scan_sig = sig;
    s_scan_sig_valid = true;

    lv_obj_clean(s_scan_list);
    for (i = 0U; i < count; i++) {
        char addr_text[24];
        const char *shown_name;

        im_bt_app_addr_string(results[i].addr, addr_text, sizeof(addr_text));
        shown_name = (results[i].name[0] != '\0') ? results[i].name : addr_text;
        memcpy(s_scan_addr[i], results[i].addr, IM_BT_ADDR_LEN);
        (void)im_bt_app_device_row(s_scan_list, shown_name, i, LV_SYMBOL_BLUETOOTH,
                                im_bt_app_list_row_cb, 82);
    }
    if (count == 0U) {
        im_bt_app_list_empty(s_scan_list, s_scanning ? UI_BT_APP_SCANNING : UI_BT_APP_NO_DEVICES);
    }
}

static void im_bt_app_file_refresh(void)
{
    if (s_files_list == NULL) {
        return;
    }
    if (s_files_revision == im_bt_app_files_revision_get()) {
        return;
    }
    (void)im_bt_app_files_get(&s_files);
    if (s_files_revision == s_files.revision) {
        return;
    }
    s_files_revision = s_files.revision;

    lv_obj_clean(s_files_list);
    if (s_files.loading || s_files.error != IM_OK || s_files.count == 0U) {
        im_bt_app_list_empty(s_files_list, s_files.loading          ? UI_BT_APP_FILE_LOADING
                                        : s_files.error != IM_OK ? UI_BT_APP_STORAGE_ERROR
                                                                 : UI_BT_APP_FILE_EMPTY);
        return;
    }
    for (uint32_t i = 0U; i < s_files.count; ++i) {
        lv_obj_t *row = lv_btn_create(s_files_list);
        lv_obj_t *icon;
        lv_obj_t *name;
        lv_obj_t *folder;
        lv_obj_t *play;
        char parent[IM_BT_SOURCE_PATH_MAX];

        lv_obj_set_size(row, lv_pct(100), IM_BT_APP_ROW_HEIGHT);
        lv_obj_set_style_bg_color(row, lv_color_hex(BT_UI_CARD), 0);
        lv_obj_set_style_bg_opa(row, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(row, 0, 0);
        lv_obj_set_style_border_width(row, 0, 0);
        lv_obj_set_style_pad_all(row, 0, 0);
        lv_obj_set_user_data(row, (void *)(uintptr_t)i);
        lv_obj_add_event_cb(row, im_bt_app_file_entry_cb, LV_EVENT_CLICKED, NULL);

        icon = lv_label_create(row);
        lv_label_set_text(icon, LV_SYMBOL_AUDIO);
        lv_obj_set_style_text_font(icon, &lv_font_montserrat_16, 0);
        lv_obj_set_style_text_color(icon, lv_color_hex(BT_UI_TEXT), 0);
        lv_obj_align(icon, LV_ALIGN_LEFT_MID, 16, 0);

        name = lv_label_create(row);
        lv_label_set_text(name, s_files.entries[i].name);
        lv_label_set_long_mode(name, LV_LABEL_LONG_DOT);
        lv_obj_set_width(name, lv_pct(70));
        lv_obj_set_style_text_font(name, &jz_ui_font_16, 0);
        lv_obj_set_style_text_color(name, lv_color_hex(BT_UI_TEXT), 0);
        lv_obj_align(name, LV_ALIGN_TOP_LEFT, 44, 8);

        im_bt_app_parent_path(s_files.entries[i].path, parent, sizeof(parent));
        folder = lv_label_create(row);
        lv_label_set_text(folder, parent);
        lv_label_set_long_mode(folder, LV_LABEL_LONG_DOT);
        lv_obj_set_width(folder, lv_pct(58));
        /* The 12 px font is a small subset without the path glyphs (the folder
         * row rendered as boxes), so the subtitle uses the full UI font. */
        lv_obj_set_style_text_font(folder, &jz_ui_font_16, 0);
        lv_obj_set_style_text_color(folder, lv_color_hex(BT_UI_MUTED), 0);
        lv_obj_align(folder, LV_ALIGN_TOP_LEFT, 44, 32);

        play = lv_label_create(row);
        lv_label_set_text(play, LV_SYMBOL_PLAY);
        lv_obj_set_style_text_font(play, &lv_font_montserrat_16, 0);
        lv_obj_set_style_text_color(play, lv_color_hex(BT_UI_ACCENT), 0);
        lv_obj_align(play, LV_ALIGN_RIGHT_MID, -16, 0);

        im_bt_app_divider(row);
    }
}

/* ------------------------------------------------------------------ actions */

static void im_bt_app_list_row_cb(lv_event_t *e)
{
    lv_obj_t *row;
    uintptr_t index;
    const uint8_t *addr;
    bool paired;
    error_code_t ret;

    if (!im_bt_app_source_ready()) {
        im_bt_status_t status;
        (void)memset(&status, 0, sizeof(status));
        (void)im_bt_service_get_status(&status);
        IM_LOGW("bt app: connect ignored app=%d role=%d state=%d enabled=%u busy=%u",
                (int)im_bt_app_state_get(), (int)status.role, (int)status.role_state,
                (unsigned)status.enabled, (unsigned)status.connection_busy);
        return;
    }
    row = lv_event_get_target(e);
    index = (uintptr_t)lv_obj_get_user_data(row);
    paired = (lv_obj_get_parent(row) == s_paired_list);
    if (index >= IM_BT_APP_LIST_ROWS) {
        return;
    }
    if (paired) {
        if (index >= IM_BT_SERVICE_BONDED_MAX) {
            return;
        }
        addr = s_paired_addr[index];
    } else {
        addr = s_scan_addr[index];
    }
    if (s_scanning) {
        (void)im_bt_service_scan_stop();
        s_scanning = false;
    }
    ret = im_bt_service_connect(addr);
    if (ret != IM_OK) {
        IM_LOGW("bt app: connect request rejected: %d", (int)ret);
    }
}

/* The bond can only be dropped while the Classic module is idle and owns no
 * GAP; a running inquiry or a live link makes it reject the request, so send
 * it once both have cleared (status.scanning includes the stop handshake). */
static void im_bt_app_forget_step(bool blocked)
{
    error_code_t ret;

    if (!s_forget_pending || blocked) {
        return;
    }
    ret = im_bt_service_forget(s_forget_addr);
    if (ret == IM_ERR_BUSY) {
        return; /* the refresh timer retries */
    }
    s_forget_pending = false;
    if (ret != IM_OK) {
        IM_LOGW("bt app: forget failed: %d", (int)ret);
    }
    s_paired_sig_valid = false;
}

static void im_bt_app_list_forget_cb(lv_event_t *e)
{
    im_bt_status_t status;
    lv_obj_t *btn;
    uintptr_t index;
    bool was_scanning;

    if (!im_bt_app_source_ready()) {
        IM_LOGW("bt app: forget ignored: app or role not ready");
        return;
    }
    btn = lv_event_get_target(e);
    index = (uintptr_t)lv_obj_get_user_data(btn);
    if ((index >= IM_BT_SERVICE_BONDED_MAX) || (index >= IM_BT_APP_LIST_ROWS)) {
        return;
    }
    was_scanning = s_scanning;
    if (was_scanning) {
        (void)im_bt_service_scan_stop();
        s_scanning = false;
    }
    memcpy(s_forget_addr, s_paired_addr[index], IM_BT_ADDR_LEN);
    s_forget_pending = true;
    if ((im_bt_service_get_status(&status) == IM_OK) && status.link_busy) {
        /* The backend only changes bonds with no link attached: drop the link
         * first and let the refresh timer send the forget once it is idle. */
        error_code_t ret = im_bt_service_disconnect();

        if ((ret != IM_OK) && (ret != IM_ERR_BUSY)) {
            IM_LOGW("bt app: disconnect before forget failed: %d", (int)ret);
        }
        return;
    }
    if (!was_scanning) {
        im_bt_app_forget_step(false);
    }
}

static void im_bt_app_scan_cb(lv_event_t *e)
{
    (void)e;
    if (!im_bt_app_source_ready()) {
        return;
    }
    if (s_scanning) {
        return;
    }
    if (im_bt_service_scan_start(IM_BT_APP_SCAN_MS) != IM_OK) {
        IM_LOGW("bt app: scan start rejected");
        return;
    }
    s_scanning = true;
    s_scan_end_tick = lv_tick_get() + IM_BT_APP_SCAN_MS;
    s_scan_sig_valid = false;
    lv_obj_add_state(s_scan_btn, LV_STATE_DISABLED);
}

static void im_bt_app_role_toggle_cb(lv_event_t *e)
{
    im_bt_status_t status;
    im_bt_role_t next = IM_BT_ROLE_SINK;

    (void)e;
    if ((im_bt_service_get_status(&status) == IM_OK) && (status.role == IM_BT_ROLE_SINK)) {
        next = IM_BT_ROLE_SOURCE;
    }
    if (im_bt_app_role_set(next) != IM_OK) {
        IM_LOGW("bt mode request rejected");
    }
}

static void im_bt_app_back_cb(lv_event_t *e)
{
    (void)e;

    /* The worker disables the radio and releases the Player after the page is
     * gone; a later re-entry is queued behind that work. */
    im_bt_app_stop();
    ui_switch_page(PAGE_MAIN);
    ui_set_page(NULL, PAGE_BT);
}

/* --------------------------------------------------------------- name editor */

static void im_bt_app_name_refresh(void)
{
    char name[IM_BT_LOCAL_NAME_MAX];
    char text[96];

    if (im_bt_service_name_get(name, sizeof(name)) != IM_OK) {
        return;
    }
    if (s_name_value != NULL) {
        lv_label_set_text(s_name_value, name);
    }
    if (s_footnote != NULL) {
        (void)snprintf(text, sizeof(text), UI_BT_APP_NAME_HINT_FMT, name);
        lv_label_set_text(s_footnote, text);
    }
}

static void im_bt_app_name_edit_close(void)
{
    if (s_name_kb != NULL) {
        jz_lv_keyboard_destroy(s_name_kb);
        s_name_kb = NULL;
    }
    if (s_name_overlay != NULL) {
        lv_obj_del(s_name_overlay);
        s_name_overlay = NULL;
    }
    s_name_ta = NULL;
}

static void im_bt_app_name_kb_cb(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);

    if (code == LV_EVENT_READY) {
        error_code_t ret = im_bt_service_name_set(lv_textarea_get_text(s_name_ta));

        if (ret != IM_OK) {
            IM_LOGW("bt app: set device name failed: %d", (int)ret);
        }
        im_bt_app_name_refresh();
        im_bt_app_name_edit_close();
    } else if (code == LV_EVENT_CANCEL) {
        im_bt_app_name_edit_close();
    }
}

static void im_bt_app_name_ta_cb(lv_event_t *e)
{
    lv_obj_t *ta = lv_event_get_target(e);

    if (s_name_kb == NULL) {
        s_name_kb = jz_lv_keyboard_create(ta);
        if (s_name_kb == NULL) {
            IM_LOGE("bt app: keyboard create failed");
            return;
        }
        lv_obj_add_event_cb(s_name_kb, im_bt_app_name_kb_cb, LV_EVENT_ALL, NULL);
    } else {
        lv_keyboard_set_textarea(s_name_kb, ta);
    }
}

static void im_bt_app_name_edit_cb(lv_event_t *e)
{
    char name[IM_BT_LOCAL_NAME_MAX];
    lv_obj_t *panel;
    lv_obj_t *title;

    (void)e;
    if ((s_page == NULL) || (s_name_overlay != NULL)) {
        return;
    }
    if (im_bt_service_name_get(name, sizeof(name)) != IM_OK) {
        name[0] = '\0';
    }

    s_name_overlay = lv_obj_create(s_page);
    lv_obj_set_size(s_name_overlay, get_screen_width(), get_screen_height());
    lv_obj_set_style_bg_color(s_name_overlay, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(s_name_overlay, LV_OPA_40, 0);
    lv_obj_set_style_border_width(s_name_overlay, 0, 0);
    lv_obj_set_style_radius(s_name_overlay, 0, 0);
    lv_obj_add_flag(s_name_overlay, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(s_name_overlay, LV_OBJ_FLAG_SCROLLABLE);

    panel = lv_obj_create(s_name_overlay);
    lv_obj_set_size(panel, get_screen_width() - 40, 132);
    lv_obj_align(panel, LV_ALIGN_TOP_MID, 0, UI_STATUS_BAR_HEIGHT + 60);
    lv_obj_set_style_bg_color(panel, lv_color_hex(BT_UI_CARD), 0);
    lv_obj_set_style_radius(panel, 12, 0);
    lv_obj_set_style_border_width(panel, 0, 0);
    lv_obj_set_style_pad_all(panel, 12, 0);
    lv_obj_set_flex_flow(panel, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(panel, 6, 0);
    lv_obj_clear_flag(panel, LV_OBJ_FLAG_SCROLLABLE);

    title = lv_label_create(panel);
    lv_label_set_text(title, UI_BT_APP_NAME);
    lv_obj_set_style_text_font(title, &jz_ui_font_16, 0);
    lv_obj_set_style_text_color(title, lv_color_hex(BT_UI_TEXT), 0);

    s_name_ta = lv_textarea_create(panel);
    lv_textarea_set_one_line(s_name_ta, true);
    lv_textarea_set_max_length(s_name_ta, IM_BT_LOCAL_NAME_MAX - 1U);
    lv_textarea_set_text(s_name_ta, name);
    lv_textarea_set_placeholder_text(s_name_ta, UI_BT_APP_NAME_HINT);
    lv_obj_set_width(s_name_ta, lv_pct(100));
    lv_obj_set_style_text_font(s_name_ta, &jz_ui_font_16, 0);
    lv_obj_add_event_cb(s_name_ta, im_bt_app_name_ta_cb, LV_EVENT_CLICKED, NULL);

    s_name_kb = jz_lv_keyboard_create(s_name_ta);
    if (s_name_kb != NULL) {
        lv_obj_add_event_cb(s_name_kb, im_bt_app_name_kb_cb, LV_EVENT_ALL, NULL);
    }
}

/* ------------------------------------------------------- status and refresh */

static void im_bt_app_format_peer(const im_bt_status_t *status, char *buf, size_t len)
{
    if (!status->peer_valid) {
        (void)snprintf(buf, len, "%s", UI_BT_APP_NONE);
        return;
    }
    (void)snprintf(buf, len, "%02X:%02X:%02X:%02X:%02X:%02X", (unsigned)status->peer[0],
                   (unsigned)status->peer[1], (unsigned)status->peer[2], (unsigned)status->peer[3],
                   (unsigned)status->peer[4], (unsigned)status->peer[5]);
}

static const char *im_bt_app_state_text(im_bt_app_state_t app_state, bool have_status,
                                     const im_bt_status_t *status)
{
    switch (app_state) {
    case IM_BT_APP_STATE_STARTING:
        return UI_BT_APP_STARTING;
    case IM_BT_APP_STATE_SWITCHING:
        return UI_BT_APP_SWITCHING;
    case IM_BT_APP_STATE_STOPPING:
        return UI_BT_APP_STOPPING;
    case IM_BT_APP_STATE_ERROR:
        return UI_BT_APP_ERROR;
    case IM_BT_APP_STATE_READY:
    case IM_BT_APP_STATE_IDLE:
    default:
        break;
    }

    if (have_status && status->role_persist_failed) {
        return UI_BT_APP_SAVE_FAILED;
    }
    if (!have_status || !status->enabled) {
        return UI_BT_APP_OFF;
    }
    if (status->role == IM_BT_ROLE_SOURCE) {
        if (status->streaming) {
            return UI_BT_APP_STREAMING;
        }
        if (status->connected) {
            return UI_BT_APP_CONNECTED;
        }
        return UI_BT_APP_SOURCE_IDLE;
    }
    if (status->streaming) {
        return UI_BT_APP_PLAYING;
    }
    if (status->connected) {
        return UI_BT_APP_CONNECTED;
    }
    return UI_BT_APP_IDLE;
}

static const char *im_bt_app_file_state_text(im_bt_source_file_state_t state)
{
    switch (state) {
    case IM_BT_SOURCE_FILE_LOADING:
        return UI_BT_APP_FILE_LOADING;
    case IM_BT_SOURCE_FILE_PLAYING:
    case IM_BT_SOURCE_FILE_DRAINING:
        return UI_BT_APP_PLAYING;
    case IM_BT_SOURCE_FILE_PAUSED:
        return UI_BT_APP_PAUSE;
    case IM_BT_SOURCE_FILE_COMPLETE:
        return UI_BT_APP_FILE_DONE;
    case IM_BT_SOURCE_FILE_ERROR:
        return UI_BT_APP_FILE_ERROR;
    case IM_BT_SOURCE_FILE_IDLE:
    default:
        return UI_BT_APP_OFF;
    }
}

/* The disc highlight arc sweeps while audio is streaming. */
static void im_bt_app_disc_anim_cb(void *var, int32_t value)
{
    (void)var;
    if (s_disc_arc != NULL) {
        lv_arc_set_angles(s_disc_arc, (uint16_t)value, (uint16_t)(value + 60));
    }
}

static void im_bt_app_disc_set_spinning(bool spinning)
{
    if (spinning == s_disc_playing) {
        return;
    }
    s_disc_playing = spinning;
    if (s_disc_arc == NULL) {
        return;
    }
    if (spinning) {
        lv_anim_t anim;

        lv_anim_init(&anim);
        lv_anim_set_var(&anim, &s_disc_anim_var);
        lv_anim_set_exec_cb(&anim, im_bt_app_disc_anim_cb);
        lv_anim_set_values(&anim, 0, 360);
        lv_anim_set_time(&anim, 1400);
        lv_anim_set_repeat_count(&anim, LV_ANIM_REPEAT_INFINITE);
        lv_anim_start(&anim);
    } else {
        lv_anim_del(&s_disc_anim_var, im_bt_app_disc_anim_cb);
        lv_arc_set_angles(s_disc_arc, 0, 60);
    }
}

static void im_bt_app_refresh_cb(lv_timer_t *timer)
{
    im_bt_status_t status;
    im_bt_app_state_t app_state = im_bt_app_state_get();
    bool have_status;
    bool source;
    bool busy;
    char peer[24];
    char stream[32];

    (void)timer;

    have_status = (im_bt_service_get_status(&status) == IM_OK);
    if (!have_status) {
        (void)memset(&status, 0, sizeof(status));
    }

    /* A bond tap is completed here once the inquiry released GAP and any
     * Classic link is gone. */
    im_bt_app_forget_step(have_status && (status.scanning || status.link_busy));

    lv_label_set_text(s_state_value, im_bt_app_state_text(app_state, have_status, &status));

    im_bt_app_format_peer(&status, peer, sizeof(peer));
    lv_label_set_text(s_peer_value, peer);

    if (have_status && status.streaming) {
        (void)snprintf(stream, sizeof(stream), "%lu Hz  %u ch",
                       (unsigned long)status.sample_rate_hz, (unsigned)status.channels);
    } else {
        (void)snprintf(stream, sizeof(stream), "%s", UI_BT_APP_NONE);
    }
    lv_label_set_text(s_stream_value, stream);

    source = have_status && status.role == IM_BT_ROLE_SOURCE;
    busy = app_state == IM_BT_APP_STATE_STARTING || app_state == IM_BT_APP_STATE_STOPPING ||
           app_state == IM_BT_APP_STATE_SWITCHING ||
           (have_status && status.role_state == IM_BT_ROLE_SWITCHING);
    if (s_display_role != status.role || busy) {
        s_scanning = false;
        s_paired_sig_valid = false;
        s_scan_sig_valid = false;
        if ((s_role_label != NULL) && (status.role != s_display_role)) {
            lv_label_set_text(s_role_label,
                              status.role == IM_BT_ROLE_SOURCE ? UI_BT_APP_SOURCE_MODE
                                                               : UI_BT_APP_SINK_MODE);
        }
        s_display_role = status.role;
        s_files_view = false;
        im_bt_app_name_refresh();
    }
    if (s_role_btn != NULL) {
        if (busy) {
            lv_obj_add_state(s_role_btn, LV_STATE_DISABLED);
        } else {
            lv_obj_clear_state(s_role_btn, LV_STATE_DISABLED);
        }
    }
    im_bt_app_disc_set_spinning(have_status && status.streaming);

    /* Source sections and the files section swap place; sink shows the hint. */
    lv_obj_t *device_objects[] = {s_paired_header, s_paired_list, s_scan_header, s_scan_list};
    lv_obj_t *file_objects[] = {s_files_header, s_files_list, s_files_controls, s_file_status};
    bool device_visible = source && !s_files_view;
    bool files_visible = source && s_files_view;

    for (unsigned i = 0U; i < 4U; i++) {
        if (device_visible) {
            lv_obj_clear_flag(device_objects[i], LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(device_objects[i], LV_OBJ_FLAG_HIDDEN);
        }
        if (files_visible) {
            lv_obj_clear_flag(file_objects[i], LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(file_objects[i], LV_OBJ_FLAG_HIDDEN);
        }
    }
    /* The name row only makes sense while the board is discoverable, so it is
     * shown in Sink and the Source card shows the audio entry instead. */
    if (source) {
        lv_obj_add_flag(s_name_row, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(s_files_row, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(s_sink_hint, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_clear_flag(s_name_row, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(s_files_row, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(s_sink_hint, LV_OBJ_FLAG_HIDDEN);
    }
    /* The disconnect action only exists while a Classic link is up or
     * tearing down. */
    if (have_status && status.link_busy) {
        lv_obj_clear_flag(s_disconnect_row, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(s_disconnect_row, LV_OBJ_FLAG_HIDDEN);
    }

    if (busy || app_state != IM_BT_APP_STATE_READY) {
        if (s_files_row != NULL) {
            lv_obj_add_state(s_files_row, LV_STATE_DISABLED);
        }
        lv_obj_add_state(s_paired_list, LV_STATE_DISABLED);
        lv_obj_add_state(s_scan_list, LV_STATE_DISABLED);
        lv_obj_add_state(s_files_list, LV_STATE_DISABLED);
        lv_obj_add_state(s_files_controls, LV_STATE_DISABLED);
    } else {
        if (s_files_row != NULL) {
            lv_obj_clear_state(s_files_row, LV_STATE_DISABLED);
        }
        lv_obj_clear_state(s_paired_list, LV_STATE_DISABLED);
        lv_obj_clear_state(s_scan_list, LV_STATE_DISABLED);
        lv_obj_clear_state(s_files_list, LV_STATE_DISABLED);
        lv_obj_clear_state(s_files_controls, LV_STATE_DISABLED);
    }
    if (s_scan_btn != NULL) {
        if (source && !busy && !status.connection_busy && !s_scanning &&
            (app_state == IM_BT_APP_STATE_READY)) {
            lv_obj_clear_state(s_scan_btn, LV_STATE_DISABLED);
            lv_obj_set_style_text_color(lv_obj_get_child(s_scan_btn, 0),
                                        lv_color_hex(BT_UI_ACCENT), 0);
        } else {
            lv_obj_add_state(s_scan_btn, LV_STATE_DISABLED);
            lv_obj_set_style_text_color(lv_obj_get_child(s_scan_btn, 0),
                                        lv_color_hex(s_scanning ? BT_UI_ACCENT : BT_UI_MUTED), 0);
        }
    }

    if (source && !busy && (app_state == IM_BT_APP_STATE_READY)) {
        if (s_files_view) {
            im_bt_app_file_refresh();
            im_bt_source_file_status_t file;
            (void)im_bt_service_source_file_status_get(&file);
            const char *name = strrchr(file.path, '/');
            char text[IM_BT_SOURCE_PATH_MAX + 64U];
            if (file.state == IM_BT_SOURCE_FILE_IDLE) {
                (void)snprintf(text, sizeof(text), "%s",
                               status.a2dp_ready ? "" : UI_BT_APP_CONNECT_FIRST);
            } else {
                (void)snprintf(text, sizeof(text), "%s: %s", im_bt_app_file_state_text(file.state),
                               name != NULL ? name + 1 : "");
            }
            lv_label_set_text(s_file_status, text);
            lv_label_set_text(s_pause_label, file.state == IM_BT_SOURCE_FILE_PAUSED
                                                 ? UI_BT_APP_RESUME
                                                 : UI_BT_APP_PAUSE);
        } else {
            im_bt_app_paired_refresh();
            im_bt_app_scan_refresh();
        }
    }

    im_status_bar_update_net_status();
}

/* ------------------------------------------------------------- construction */

static lv_obj_t *im_bt_app_card_row(lv_obj_t *parent, const char *key, int y, int x, int value_width)
{
    lv_obj_t *key_label = lv_label_create(parent);
    lv_obj_t *value_label = lv_label_create(parent);

    lv_label_set_text(key_label, key);
    lv_obj_set_style_text_font(key_label, &jz_ui_font_16, 0);
    lv_obj_set_style_text_color(key_label, lv_color_hex(BT_UI_MUTED), 0);
    lv_obj_align(key_label, LV_ALIGN_TOP_LEFT, x, y);

    lv_label_set_text(value_label, UI_BT_APP_NONE);
    lv_label_set_long_mode(value_label, LV_LABEL_LONG_DOT);
    lv_obj_set_width(value_label, value_width);
    lv_obj_set_style_text_font(value_label, &jz_ui_font_16, 0);
    lv_obj_set_style_text_color(value_label, lv_color_hex(BT_UI_TEXT), 0);
    lv_obj_set_style_text_align(value_label, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_align(value_label, LV_ALIGN_TOP_RIGHT, -16, y);

    return value_label;
}

static void im_bt_app_page_delete_cb(lv_event_t *e)
{
    (void)e;

    if (s_refresh_timer != NULL) {
        lv_timer_del(s_refresh_timer);
        s_refresh_timer = NULL;
    }
    if (s_scanning) {
        (void)im_bt_service_scan_stop();
        s_scanning = false;
    }
    im_bt_app_files_cancel();

    if (s_name_kb != NULL) {
        jz_lv_keyboard_destroy(s_name_kb);
        s_name_kb = NULL;
    }
    lv_anim_del(&s_disc_anim_var, im_bt_app_disc_anim_cb);

    s_disc_arc = NULL;
    s_disc_playing = false;
    s_role_btn = NULL;
    s_role_label = NULL;
    s_state_value = NULL;
    s_peer_value = NULL;
    s_stream_value = NULL;
    s_files_row = NULL;
    s_disconnect_row = NULL;
    s_footnote = NULL;
    s_name_row = NULL;
    s_name_value = NULL;
    s_name_overlay = NULL;
    s_name_ta = NULL;
    s_paired_header = NULL;
    s_paired_list = NULL;
    s_scan_header = NULL;
    s_scan_list = NULL;
    s_scan_btn = NULL;
    s_files_header = NULL;
    s_files_list = NULL;
    s_files_controls = NULL;
    s_file_status = NULL;
    s_pause_label = NULL;
    s_sink_hint = NULL;
    s_files_view = false;
    s_files_revision = UINT32_MAX;
    s_paired_sig_valid = false;
    s_scan_sig_valid = false;
    s_forget_pending = false;
    s_display_role = IM_BT_ROLE_NONE;
    s_page = NULL;
}

static lv_obj_t *im_bt_app_icon_button(lv_obj_t *parent, const char *symbol, lv_event_cb_t cb)
{
    lv_obj_t *btn = lv_btn_create(parent);
    lv_obj_t *label;

    lv_obj_set_size(btn, 28, 28);
    lv_obj_set_style_bg_opa(btn, LV_OPA_0, 0);
    lv_obj_set_style_border_width(btn, 0, 0);
    lv_obj_set_style_shadow_width(btn, 0, 0);
    lv_obj_set_style_radius(btn, 14, 0);
    lv_obj_set_style_pad_all(btn, 0, 0);
    lv_obj_align(btn, LV_ALIGN_RIGHT_MID, 0, 0);
    lv_obj_add_event_cb(btn, cb, LV_EVENT_CLICKED, NULL);

    label = lv_label_create(btn);
    lv_label_set_text(label, symbol);
    lv_obj_set_style_text_font(label, &lv_font_montserrat_16, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(BT_UI_ACCENT), 0);
    lv_obj_center(label);
    return btn;
}

void im_bt_app_ui_create_page(int page_id)
{
    const int32_t sw = get_screen_width();
    const int32_t sh = get_screen_height();
    const bool narrow = sw < 400;
    const int32_t margin = IM_BT_APP_MARGIN;
    const int32_t content_w = sw - 2 * margin;
    const int32_t disc_size = narrow ? 64 : 96;
    const int32_t row_x = 20 + disc_size + 16;
    const int32_t row_h = narrow ? 40 : 44;
    /* Four rows: state, peer, stream, then the last slot is the name row in
     * Sink and the audio entry in Source. */
    const int32_t card_h = 6 + 4 * row_h + 8;
    /* Leave a gap after the longest key (four CJK glyphs) so the value never
     * runs into it. */
    const int32_t value_w =
        (content_w - row_x - 110) > 40 ? (content_w - row_x - 110) : 40;
    lv_obj_t *page;
    lv_obj_t *header;
    lv_obj_t *back_btn;
    lv_obj_t *title;
    lv_obj_t *content;
    lv_obj_t *card;
    lv_obj_t *disc;
    lv_obj_t *ring;
    lv_obj_t *arc;
    lv_obj_t *row;

    if ((sw <= 0) || (sh <= 0)) {
        return;
    }
    page = lv_obj_create(NULL);
    if (page == NULL) {
        return;
    }
    ui_set_page(page, page_id);
    s_page = page;
    lv_obj_set_size(page, sw, sh);
    lv_obj_set_style_bg_color(page, lv_color_hex(BT_UI_PAGE_BG), 0);
    lv_obj_set_style_bg_opa(page, LV_OPA_COVER, 0);

    im_status_bar_create(page);

    /* Header: back arrow, plain title, role pill on the right. */
    header = lv_obj_create(page);
    lv_obj_set_size(header, sw, IM_BT_APP_HEADER_H);
    lv_obj_set_style_bg_opa(header, LV_OPA_0, 0);
    lv_obj_set_style_border_width(header, 0, 0);
    lv_obj_set_style_pad_all(header, 0, 0);
    lv_obj_align(header, LV_ALIGN_TOP_MID, 0, UI_STATUS_BAR_HEIGHT);
    lv_obj_clear_flag(header, LV_OBJ_FLAG_SCROLLABLE);

    back_btn = lv_btn_create(header);
    lv_obj_set_size(back_btn, 44, 44);
    lv_obj_set_style_bg_opa(back_btn, LV_OPA_0, 0);
    lv_obj_set_style_border_width(back_btn, 0, 0);
    lv_obj_set_style_shadow_width(back_btn, 0, 0);
    lv_obj_set_style_pad_all(back_btn, 0, 0);
    lv_obj_align(back_btn, LV_ALIGN_LEFT_MID, 4, 0);
    lv_obj_add_event_cb(back_btn, im_bt_app_back_cb, LV_EVENT_CLICKED, NULL);
    {
        lv_obj_t *back_icon = lv_label_create(back_btn);

        lv_label_set_text(back_icon, LV_SYMBOL_LEFT);
        lv_obj_set_style_text_font(back_icon, &lv_font_montserrat_16, 0);
        lv_obj_set_style_text_color(back_icon, lv_color_hex(BT_UI_TEXT), 0);
        lv_obj_center(back_icon);
    }

    title = lv_label_create(header);
    lv_label_set_text(title, UI_BT_APP_TITLE);
    /* The bundled 20 px font is a small subset without these glyphs; the
     * 16 px font carries the full UI character set. */
    lv_obj_set_style_text_font(title, &jz_ui_font_16, 0);
    lv_obj_set_style_text_color(title, lv_color_hex(BT_UI_TEXT), 0);
    lv_obj_align(title, LV_ALIGN_LEFT_MID, 56, 0);

    s_role_btn = lv_btn_create(header);
    lv_obj_set_size(s_role_btn, narrow ? 96 : 120, 32);
    lv_obj_set_style_radius(s_role_btn, 16, 0);
    lv_obj_set_style_bg_color(s_role_btn, lv_color_hex(BT_UI_PILL), 0);
    lv_obj_set_style_bg_opa(s_role_btn, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_role_btn, 0, 0);
    lv_obj_align(s_role_btn, LV_ALIGN_RIGHT_MID, -margin, 0);
    lv_obj_add_event_cb(s_role_btn, im_bt_app_role_toggle_cb, LV_EVENT_CLICKED, NULL);
    s_role_label = lv_label_create(s_role_btn);
    lv_label_set_text(s_role_label, UI_BT_APP_SINK_MODE);
    lv_obj_set_style_text_font(s_role_label, &jz_ui_font_16, 0);
    lv_obj_set_style_text_color(s_role_label, lv_color_hex(BT_UI_ACCENT), 0);
    lv_obj_center(s_role_label);

    /* Scrollable settings-style page below the header. */
    content = lv_obj_create(page);
    lv_obj_set_size(content, sw, sh - UI_STATUS_BAR_HEIGHT - IM_BT_APP_HEADER_H);
    lv_obj_align(content, LV_ALIGN_TOP_MID, 0, UI_STATUS_BAR_HEIGHT + IM_BT_APP_HEADER_H);
    lv_obj_set_style_bg_color(content, lv_color_hex(BT_UI_PAGE_BG), 0);
    lv_obj_set_style_bg_opa(content, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(content, 0, 0);
    lv_obj_set_style_radius(content, 0, 0);
    lv_obj_set_style_pad_all(content, margin, 0);
    lv_obj_set_style_pad_row(content, 10, 0);
    lv_obj_set_flex_flow(content, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scroll_dir(content, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(content, LV_SCROLLBAR_MODE_AUTO);

    /* Status card: record disc on the left, rows on the right. */
    card = lv_obj_create(content);
    lv_obj_set_size(card, lv_pct(100), card_h);
    lv_obj_set_style_bg_color(card, lv_color_hex(BT_UI_CARD), 0);
    lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(card, 12, 0);
    lv_obj_set_style_border_width(card, 0, 0);
    lv_obj_set_style_pad_all(card, 0, 0);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);

    disc = lv_obj_create(card);
    lv_obj_set_size(disc, disc_size, disc_size);
    lv_obj_set_style_bg_color(disc, lv_color_hex(BT_UI_DISC), 0);
    lv_obj_set_style_bg_opa(disc, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(disc, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_border_width(disc, 0, 0);
    lv_obj_align(disc, LV_ALIGN_LEFT_MID, 20, 0);
    lv_obj_clear_flag(disc, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);

    ring = lv_obj_create(disc);
    lv_obj_set_size(ring, (disc_size * 3) / 4, (disc_size * 3) / 4);
    lv_obj_set_style_bg_opa(ring, LV_OPA_0, 0);
    lv_obj_set_style_border_width(ring, 1, 0);
    lv_obj_set_style_border_color(ring, lv_color_hex(BT_UI_DISC_RING), 0);
    lv_obj_set_style_radius(ring, LV_RADIUS_CIRCLE, 0);
    lv_obj_align(ring, LV_ALIGN_CENTER, 0, 0);
    lv_obj_clear_flag(ring, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);

    ring = lv_obj_create(disc);
    lv_obj_set_size(ring, disc_size / 2, disc_size / 2);
    lv_obj_set_style_bg_opa(ring, LV_OPA_0, 0);
    lv_obj_set_style_border_width(ring, 1, 0);
    lv_obj_set_style_border_color(ring, lv_color_hex(BT_UI_DISC_RING), 0);
    lv_obj_set_style_radius(ring, LV_RADIUS_CIRCLE, 0);
    lv_obj_align(ring, LV_ALIGN_CENTER, 0, 0);
    lv_obj_clear_flag(ring, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);

    {
        lv_obj_t *icon = lv_label_create(disc);

        lv_label_set_text(icon, LV_SYMBOL_AUDIO);
        lv_obj_set_style_text_font(icon, &lv_font_montserrat_16, 0);
        lv_obj_set_style_text_color(icon, lv_color_hex(BT_UI_DISC_HL), 0);
        lv_obj_center(icon);
    }

    arc = lv_arc_create(disc);
    lv_obj_set_size(arc, disc_size - 8, disc_size - 8);
    lv_obj_align(arc, LV_ALIGN_CENTER, 0, 0);
    lv_obj_clear_flag(arc, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_arc_set_bg_angles(arc, 0, 0);
    lv_arc_set_angles(arc, 0, 60);
    lv_obj_set_style_arc_opa(arc, LV_OPA_0, LV_PART_MAIN);
    lv_obj_set_style_arc_color(arc, lv_color_hex(BT_UI_DISC_HL), LV_PART_INDICATOR);
    lv_obj_set_style_arc_width(arc, 4, LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(arc, LV_OPA_0, LV_PART_KNOB);
    lv_obj_set_style_pad_all(arc, 0, LV_PART_KNOB);
    s_disc_arc = arc;

    /* Device name row (Sink only; Source shares this slot with the audio
     * entry, since a Source board is not discoverable). */
    row = lv_btn_create(card);
    lv_obj_set_size(row, lv_pct(100), row_h);
    lv_obj_set_style_bg_opa(row, LV_OPA_0, 0);
    lv_obj_set_style_border_width(row, 0, 0);
    lv_obj_set_style_radius(row, 0, 0);
    lv_obj_set_style_pad_all(row, 0, 0);
    lv_obj_align(row, LV_ALIGN_TOP_LEFT, 0, 6 + 3 * row_h);
    lv_obj_add_event_cb(row, im_bt_app_name_edit_cb, LV_EVENT_CLICKED, NULL);
    s_name_row = row;
    {
        lv_obj_t *key = lv_label_create(row);
        lv_obj_t *chevron = lv_label_create(row);

        lv_label_set_text(key, UI_BT_APP_NAME);
        lv_obj_set_style_text_font(key, &jz_ui_font_16, 0);
        lv_obj_set_style_text_color(key, lv_color_hex(BT_UI_MUTED), 0);
        lv_obj_align(key, LV_ALIGN_LEFT_MID, row_x, 0);

        s_name_value = lv_label_create(row);
        lv_label_set_text(s_name_value, UI_BT_APP_NONE);
        lv_label_set_long_mode(s_name_value, LV_LABEL_LONG_DOT);
        lv_obj_set_width(s_name_value, value_w);
        lv_obj_set_style_text_font(s_name_value, &jz_ui_font_16, 0);
        lv_obj_set_style_text_color(s_name_value, lv_color_hex(BT_UI_ACCENT), 0);
        lv_obj_set_style_text_align(s_name_value, LV_TEXT_ALIGN_RIGHT, 0);
        lv_obj_align(s_name_value, LV_ALIGN_RIGHT_MID, -30, 0);

        lv_label_set_text(chevron, LV_SYMBOL_RIGHT);
        lv_obj_set_style_text_font(chevron, &lv_font_montserrat_16, 0);
        lv_obj_set_style_text_color(chevron, lv_color_hex(BT_UI_ACCENT), 0);
        lv_obj_align(chevron, LV_ALIGN_RIGHT_MID, -14, 0);
    }

    s_state_value = im_bt_app_card_row(card, UI_BT_APP_STATE, 6, row_x, value_w);
    s_peer_value = im_bt_app_card_row(card, UI_BT_APP_PEER, 6 + row_h, row_x, value_w);
    s_stream_value = im_bt_app_card_row(card, UI_BT_APP_STREAM, 6 + 2 * row_h, row_x, value_w);

    /* Audio library entry (Source only). A tinted pill makes it stand out
     * from the read-only rows above it. */
    s_files_row = lv_btn_create(card);
    lv_obj_set_size(s_files_row, content_w - 16, row_h - 8);
    lv_obj_set_style_bg_color(s_files_row, lv_color_hex(BT_UI_PILL), 0);
    lv_obj_set_style_bg_opa(s_files_row, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_files_row, 0, 0);
    lv_obj_set_style_radius(s_files_row, 8, 0);
    lv_obj_set_style_pad_all(s_files_row, 0, 0);
    lv_obj_align(s_files_row, LV_ALIGN_TOP_LEFT, 8, 6 + 3 * row_h + 4);
    lv_obj_add_event_cb(s_files_row, im_bt_app_files_open_cb, LV_EVENT_CLICKED, NULL);
    {
        lv_obj_t *icon = lv_label_create(s_files_row);
        lv_obj_t *key = lv_label_create(s_files_row);
        lv_obj_t *chevron = lv_label_create(s_files_row);

        lv_label_set_text(icon, LV_SYMBOL_PLAY);
        lv_obj_set_style_text_font(icon, &lv_font_montserrat_16, 0);
        lv_obj_set_style_text_color(icon, lv_color_hex(BT_UI_ACCENT), 0);
        lv_obj_align(icon, LV_ALIGN_LEFT_MID, 12, 0);

        lv_label_set_text(key, UI_BT_APP_FILE_PICK);
        lv_obj_set_style_text_font(key, &jz_ui_font_16, 0);
        lv_obj_set_style_text_color(key, lv_color_hex(BT_UI_ACCENT), 0);
        lv_obj_align(key, LV_ALIGN_LEFT_MID, 38, 0);

        lv_label_set_text(chevron, LV_SYMBOL_RIGHT);
        lv_obj_set_style_text_font(chevron, &lv_font_montserrat_16, 0);
        lv_obj_set_style_text_color(chevron, lv_color_hex(BT_UI_ACCENT), 0);
        lv_obj_align(chevron, LV_ALIGN_RIGHT_MID, -14, 0);
    }

    /* Release the current peer without touching its bond; shown while a
     * Classic link exists. */
    s_disconnect_row = lv_btn_create(content);
    lv_obj_set_width(s_disconnect_row, lv_pct(100));
    lv_obj_set_height(s_disconnect_row, row_h - 6);
    lv_obj_set_style_bg_color(s_disconnect_row, lv_color_hex(BT_UI_PILL), 0);
    lv_obj_set_style_bg_opa(s_disconnect_row, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(s_disconnect_row, 10, 0);
    lv_obj_set_style_border_width(s_disconnect_row, 0, 0);
    lv_obj_set_style_pad_all(s_disconnect_row, 0, 0);
    lv_obj_add_event_cb(s_disconnect_row, im_bt_app_disconnect_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_add_flag(s_disconnect_row, LV_OBJ_FLAG_HIDDEN);
    {
        lv_obj_t *icon = lv_label_create(s_disconnect_row);
        lv_obj_t *label = lv_label_create(s_disconnect_row);

        lv_label_set_text(icon, LV_SYMBOL_CLOSE);
        lv_obj_set_style_text_font(icon, &lv_font_montserrat_16, 0);
        lv_obj_set_style_text_color(icon, lv_color_hex(BT_UI_ACCENT), 0);
        lv_obj_align(icon, LV_ALIGN_LEFT_MID, 12, 0);

        lv_label_set_text(label, UI_BT_APP_DISCONNECT);
        lv_obj_set_style_text_font(label, &jz_ui_font_16, 0);
        lv_obj_set_style_text_color(label, lv_color_hex(BT_UI_ACCENT), 0);
        lv_obj_align(label, LV_ALIGN_LEFT_MID, 38, 0);
    }

    /* Footnote: the name a scanning phone will see. */
    s_footnote = lv_label_create(content);
    lv_obj_set_width(s_footnote, lv_pct(100));
    lv_label_set_long_mode(s_footnote, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_font(s_footnote, &jz_ui_font_16, 0);
    lv_obj_set_style_text_color(s_footnote, lv_color_hex(BT_UI_MUTED), 0);
    lv_label_set_text(s_footnote, "");

    s_sink_hint = lv_label_create(content);
    lv_label_set_text(s_sink_hint, UI_BT_APP_HINT);
    lv_obj_set_width(s_sink_hint, lv_pct(100));
    lv_label_set_long_mode(s_sink_hint, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_font(s_sink_hint, &jz_ui_font_16, 0);
    lv_obj_set_style_text_color(s_sink_hint, lv_color_hex(BT_UI_MUTED), 0);
    lv_obj_set_style_text_align(s_sink_hint, LV_TEXT_ALIGN_CENTER, 0);

    s_paired_header = im_bt_app_section_header(content, UI_BT_APP_PAIRED_TITLE);
    s_paired_list = im_bt_app_list_card(content);

    s_scan_header = im_bt_app_section_header(content, UI_BT_APP_AVAILABLE);
    s_scan_btn = im_bt_app_icon_button(s_scan_header, LV_SYMBOL_REFRESH, im_bt_app_scan_cb);
    s_scan_list = im_bt_app_list_card(content);

    s_files_header = im_bt_app_section_header(content, UI_BT_APP_FILES);
    (void)im_bt_app_icon_button(s_files_header, LV_SYMBOL_CLOSE, im_bt_app_files_close_cb);
    s_files_list = im_bt_app_list_card(content);

    s_file_status = lv_label_create(content);
    lv_obj_set_width(s_file_status, lv_pct(100));
    lv_label_set_long_mode(s_file_status, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_font(s_file_status, &jz_ui_font_16, 0);
    lv_obj_set_style_text_color(s_file_status, lv_color_hex(BT_UI_MUTED), 0);

    /* Playback controls: pause and stop for the current file. */
    s_files_controls = lv_obj_create(content);
    lv_obj_set_width(s_files_controls, lv_pct(100));
    lv_obj_set_height(s_files_controls, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_color(s_files_controls, lv_color_hex(BT_UI_CARD), 0);
    lv_obj_set_style_bg_opa(s_files_controls, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(s_files_controls, 12, 0);
    lv_obj_set_style_border_width(s_files_controls, 0, 0);
    lv_obj_set_style_pad_all(s_files_controls, 8, 0);
    lv_obj_set_style_pad_row(s_files_controls, 8, 0);
    lv_obj_set_flex_flow(s_files_controls, LV_FLEX_FLOW_COLUMN);
    lv_obj_clear_flag(s_files_controls, LV_OBJ_FLAG_SCROLLABLE);
    {
        lv_obj_t *tools = lv_obj_create(s_files_controls);

        lv_obj_set_size(tools, lv_pct(100), 36);
        lv_obj_set_style_bg_opa(tools, LV_OPA_0, 0);
        lv_obj_set_style_border_width(tools, 0, 0);
        lv_obj_set_style_pad_all(tools, 0, 0);
        lv_obj_set_style_pad_gap(tools, 8, 0);
        lv_obj_set_flex_flow(tools, LV_FLEX_FLOW_ROW);
        lv_obj_clear_flag(tools, LV_OBJ_FLAG_SCROLLABLE);

        for (unsigned i = 0U; i < 2U; ++i) {
            lv_obj_t *btn = lv_btn_create(tools);
            lv_obj_t *label = lv_label_create(btn);

            lv_obj_set_height(btn, 34);
            lv_obj_set_width(btn, 0);
            lv_obj_set_flex_grow(btn, 1);
            lv_obj_set_style_radius(btn, 8, 0);
            lv_obj_set_style_bg_color(btn, lv_color_hex(BT_UI_PILL), 0);
            lv_obj_set_style_border_width(btn, 0, 0);
            lv_obj_add_event_cb(btn, im_bt_app_file_tool_cb, LV_EVENT_CLICKED, (void *)(uintptr_t)i);
            if (i == 0U) {
                s_pause_label = label;
                lv_label_set_text(label, UI_BT_APP_PAUSE);
            } else {
                lv_label_set_text(label, UI_BT_APP_STOP);
            }
            lv_obj_set_style_text_font(label, &jz_ui_font_16, 0);
            lv_obj_set_style_text_color(label, lv_color_hex(BT_UI_ACCENT), 0);
            lv_obj_center(label);
        }
    }

    im_bt_app_name_refresh();

    lv_obj_add_event_cb(page, im_bt_app_page_delete_cb, LV_EVENT_DELETE, NULL);
    s_refresh_timer = lv_timer_create(im_bt_app_refresh_cb, IM_BT_APP_REFRESH_MS, NULL);

    error_code_t ret = im_bt_app_start();
    if (ret != IM_OK) {
        IM_LOGE("bt app: worker start failed: %d", (int)ret);
    }
    im_bt_app_refresh_cb(NULL);
}
