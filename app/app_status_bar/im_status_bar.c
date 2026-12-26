/**
 * @file im_status_bar.c
 * @brief Home status bar: clock, brand mark and status icons.
 *
 * The bar is built once per home page. The clock labels are refreshed from
 * the time service; the network icon follows the Wi-Fi link and the
 * Bluetooth icon lights up when BLE or classic Bluetooth is enabled.
 */

#include "im_config.h"
#include "im_status_bar.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <time.h>

#include "jz_lvgl_common.h"
#include "jz_lvgl_style.h"
#include "ui_common.h"
#include "ui_config.h"
#include "ui_theme_style.h"
#if UI_LANDSCAPE_PANEL_UI
#include "ui_language_status_bar_landscape.h"
#include "ui_panel_icons_landscape.h"
#else
#include "ui_language_status_bar.h"
#endif

#ifdef CONFIG_APP_AI_ASSISTANT
#include "ai_assistant.h"
#include "hmi_service.h"
#include "lv_port_lvgl_mutex.h"
#endif

#if defined(CONFIG_BT_SERVICE)
#include "im_bt_service.h"
#endif
#if defined(CONFIG_NET_BLE_SERVICE)
#include "im_ble.h"
#endif
#if defined(CONFIG_TIME_SERVICE)
#include "im_time_service.h"
#endif
#if defined(CONFIG_NET_WIFI_SERVICE)
#include "im_net_wifi.h"
#endif

/* Icon paths are mounted under /status_bar by app_status_bar/app_fs.cmake. */
#define IM_STATUS_BAR_BRAND_ICON "status_bar/pic/ingenic_100x17.png"
#define IM_STATUS_BAR_BATTERY_ICON "status_bar/pic/battery_29x16.png"
#define IM_STATUS_BAR_BLUETOOTH_ON_ICON "status_bar/pic/bluetooth_on_20x20.png"
#define IM_STATUS_BAR_BLUETOOTH_OFF_ICON "status_bar/pic/bluetooth_off_20x20.png"
#define IM_STATUS_BAR_WIFI_FULL_ICON "status_bar/pic/wifi_full_20x20.png"
#define IM_STATUS_BAR_WIFI_GOOD_ICON "status_bar/pic/wifi_good_20x20.png"
#define IM_STATUS_BAR_WIFI_FAIR_ICON "status_bar/pic/wifi_fair_20x20.png"
#define IM_STATUS_BAR_WIFI_POOR_ICON "status_bar/pic/wifi_poor_20x20.png"
#define IM_STATUS_BAR_WIFI_DISC_ICON "status_bar/pic/wifi_disc_20x20.png"

/* Wi-Fi RSSI thresholds in dBm, strongest first. */
#define IM_STATUS_BAR_WIFI_RSSI_HIGH (-60)
#define IM_STATUS_BAR_WIFI_RSSI_MID (-70)
#define IM_STATUS_BAR_WIFI_RSSI_LOW (-80)

typedef enum {
    STATUS_BAR_OBJ_TIME = 0,
    STATUS_BAR_OBJ_DATE,
    STATUS_BAR_OBJ_BRAND,
    STATUS_BAR_OBJ_NETWORK,
    STATUS_BAR_OBJ_BLUETOOTH,
    STATUS_BAR_OBJ_BATTERY,
} im_status_bar_obj_t;

static lv_obj_t *s_status_bar;
static lv_obj_t *s_icon_container;
static lv_obj_t *s_wifi_chip;
static lv_obj_t *s_wifi_chip_icon;
static lv_obj_t *s_wifi_chip_text;

/* Saved while building the bar so im_status_bar_update_time() can refresh the labels. */
static lv_obj_t *s_time_label;
static lv_obj_t *s_date_label;

lv_coord_t im_status_bar_home_height(void)
{
    return LV_CLAMP(38, get_screen_height() / 8, 75);
}

/**
 * @brief Layout of the status bar elements
 *
 * Time and date occupy two lines at the far left, the brand mark is centred,
 * and the network/BLE/battery icons are laid out at the far right.
 */
static const jz_obj_config_t s_status_bar_configs[IM_STATUS_BAR_MAX_OBJ] = {
    {STATUS_BAR_OBJ_TIME, JZ_OBJ_TYPE_TEXT, true, 26, 7, 50, 9, LV_OPA_0, LV_ALIGN_TOP_LEFT,
     IM_STATUS_BAR_TEXT_COLOR, NULL, NULL, IM_STATUS_BAR_INIT_TIME, NULL},
    {STATUS_BAR_OBJ_DATE, JZ_OBJ_TYPE_TEXT, true, 10, 27, 100, 9, LV_OPA_0, LV_ALIGN_TOP_LEFT,
     IM_STATUS_BAR_TEXT_COLOR, NULL, NULL, IM_STATUS_BAR_INIT_DATE, NULL},
    {STATUS_BAR_OBJ_BRAND, JZ_OBJ_TYPE_IMAGE, true, 0, 0, 100, 17, LV_OPA_0, LV_ALIGN_CENTER,
     UI_BTN_DEF_COLOR, IM_STATUS_BAR_BRAND_ICON, NULL, NULL, NULL},
    {STATUS_BAR_OBJ_NETWORK, JZ_OBJ_TYPE_IMAGE, true, 0, 0, 20, 20, LV_OPA_0, 0, UI_BTN_DEF_COLOR,
     IM_STATUS_BAR_WIFI_DISC_ICON, NULL, NULL, NULL},
    {STATUS_BAR_OBJ_BLUETOOTH, JZ_OBJ_TYPE_IMAGE, true, 0, 0, 20, 20, LV_OPA_0, 0,
     UI_BTN_DEF_COLOR, IM_STATUS_BAR_BLUETOOTH_OFF_ICON, NULL, NULL, NULL},
    {STATUS_BAR_OBJ_BATTERY, JZ_OBJ_TYPE_IMAGE, true, 0, 0, 30, 16, LV_OPA_0, 0, UI_BTN_DEF_COLOR,
     IM_STATUS_BAR_BATTERY_ICON, NULL, NULL, NULL},
};

/**
 * @brief Count the right-side icons that are visible
 *
 * @return Number of visible icons, in WiFi, Bluetooth, battery order
 */
static uint8_t im_status_bar_count_visible_icons(void)
{
    uint8_t count = 0;
    size_t i;

    for (i = 0; i < JZ_LV_ARRAY_SIZE(s_status_bar_configs); i++) {
        if (s_status_bar_configs[i].id > STATUS_BAR_OBJ_BRAND &&
            s_status_bar_configs[i].visible) {
            count++;
        }
    }

    return count;
}

void im_status_bar_update_time(lv_timer_t *timer)
{
#if defined(CONFIG_TIME_SERVICE)
    struct tm tm;
#endif

    (void)timer;

    if (s_time_label == NULL) {
        return;
    }
    if (!lv_obj_is_valid(s_time_label)) {
        return;
    }
    if (s_date_label == NULL) {
        return;
    }
    if (!lv_obj_is_valid(s_date_label)) {
        return;
    }

#if defined(CONFIG_TIME_SERVICE)
    /* The software clock reports "not set" as an error until the first NTP
     * result arrives; keep the placeholder text in that case. */
    if (im_time_get_local_tm(&tm) != IM_OK) {
        return;
    }

    lv_label_set_text_fmt(s_time_label, "%02d:%02d", tm.tm_hour, tm.tm_min);
    lv_label_set_text_fmt(s_date_label, "%04d/%02d/%02d", tm.tm_year + 1900,
                          tm.tm_mon + 1, tm.tm_mday);
#endif
}

/* Pick the Wi-Fi icon from the current link state and RSSI. */
static const char *im_status_bar_wifi_icon(void)
{
#if defined(CONFIG_NET_WIFI_SERVICE)
    im_net_wifi_link_info_t info;
    error_code_t ret;

    ret = im_net_wifi_link_state_get(&info);
    if (ret == IM_OK) {
        if (info.associated) {
            if (info.rssi >= IM_STATUS_BAR_WIFI_RSSI_HIGH) {
                return UI_PATH IM_STATUS_BAR_WIFI_FULL_ICON;
            }
            if (info.rssi >= IM_STATUS_BAR_WIFI_RSSI_MID) {
                return UI_PATH IM_STATUS_BAR_WIFI_GOOD_ICON;
            }
            if (info.rssi >= IM_STATUS_BAR_WIFI_RSSI_LOW) {
                return UI_PATH IM_STATUS_BAR_WIFI_FAIR_ICON;
            }
            return UI_PATH IM_STATUS_BAR_WIFI_POOR_ICON;
        }
    }
#endif

    return UI_PATH IM_STATUS_BAR_WIFI_DISC_ICON;
}

/* BLE and classic Bluetooth share the status-bar icon. */
static const char *im_status_bar_bluetooth_icon(void)
{
    bool enabled = false;

#if defined(CONFIG_BT_SERVICE)
    {
        im_bt_status_t status;

        if ((im_bt_service_get_status(&status) == IM_OK) && status.enabled) {
            enabled = true;
        }
    }
#endif

#if defined(CONFIG_NET_BLE_SERVICE)
    if (im_ble_state_get() == IM_BLE_STATE_ENABLED) {
        enabled = true;
    }
#endif

    return enabled ? (UI_PATH IM_STATUS_BAR_BLUETOOTH_ON_ICON)
                   : (UI_PATH IM_STATUS_BAR_BLUETOOTH_OFF_ICON);
}

void im_status_bar_update_net_status(void)
{
    lv_obj_t *net_obj;
    lv_obj_t *ble_obj;

    if (s_wifi_chip != NULL) {
        static const uint32_t on[][4] = {
            {0x11292c, 0x2c5a53, 0xabf0df, 0x7df2d8},
            {0x152736, 0x2d4753, 0xc9dfdc, 0x8ae1c9},
            {0xe3eee8, 0xc5d7cb, 0x28584d, 0x236658},
            {0xefe6f6, 0xdecee8, 0x5d4974, 0x674588},
        };
        static const uint32_t off[][4] = {
            {0x17212c, 0x3a4c64, 0xb5c1d4, 0xaebdd0},
            {0x1a2433, 0x34435a, 0xaebdd0, 0xaebdd0},
            {0xeeeae1, 0xd9d1c4, 0x5b635f, 0x687168},
            {0xede6ef, 0xdfd5e7, 0x63566c, 0x6b5e71},
        };
        const char *link_icon = im_status_bar_wifi_icon();
        const bool linked = strcmp(link_icon, UI_PATH IM_STATUS_BAR_WIFI_DISC_ICON) != 0;
        const uint32_t *c = linked ? on[ui_panel_theme_get()] : off[ui_panel_theme_get()];
        const char *text = linked ? UI_STATUS_BAR_WIFI_CONNECTED : UI_STATUS_BAR_WIFI_DISCONNECTED;
        if (strcmp(lv_label_get_text(s_wifi_chip_text), text) != 0) {
            lv_label_set_text(s_wifi_chip_text, text);
            ui_panel_surface(s_wifi_chip, c[0], c[1]);
            lv_obj_set_style_radius(s_wifi_chip, 20, 0);
            lv_obj_set_style_text_color(s_wifi_chip_text, lv_color_hex(c[2]), 0);
            lv_obj_set_style_img_recolor(s_wifi_chip_icon, lv_color_hex(c[3]), 0);
        }
        return;
    }

    if (s_icon_container == NULL) {
        return;
    }
    if (!lv_obj_is_valid(s_icon_container)) {
        return;
    }

    net_obj = lv_obj_get_child(s_icon_container, 0);
    if (net_obj != NULL) {
        if (lv_obj_is_valid(net_obj)) {
            lv_img_set_src(net_obj, im_status_bar_wifi_icon());
        }
    }

    ble_obj = lv_obj_get_child(s_icon_container, 1);
    if (ble_obj != NULL) {
        if (lv_obj_is_valid(ble_obj)) {
            lv_img_set_src(ble_obj, im_status_bar_bluetooth_icon());
        }
    }
}

void im_status_bar_update(void)
{
    im_status_bar_update_time(NULL);
    im_status_bar_update_net_status();
}

#ifdef CONFIG_APP_AI_ASSISTANT
static lv_obj_t *s_assistant_label;

/**
 * @brief Update the assistant label only when its static text changes.
 * @param label Assistant status label to refresh.
 */
static void im_status_bar_refresh_assistant(lv_obj_t *label)
{
    const char *text;

    switch (im_va_service_get_status()) {
    case VA_STATUS_CONNECTING:
        text = UI_STATUS_BAR_ASSISTANT_CONNECTING;
        break;
    case VA_STATUS_CONNECTED:
        text = UI_STATUS_BAR_ASSISTANT_CONNECTED;
        break;
    case VA_STATUS_IN_DIALOG:
        text = UI_STATUS_BAR_ASSISTANT_IN_DIALOG;
        break;
    case VA_STATUS_NOT_READY:
    case VA_STATUS_OFFLINE:
    default:
        text = UI_STATUS_BAR_ASSISTANT_OFFLINE;
        break;
    }
    if (lv_label_get_text(label) != text) {
        lv_label_set_text_static(label, text);
    }
}

void im_status_bar_update_assistant(void)
{
    lv_port_lvgl_mutex_lock();
    if (s_assistant_label != NULL) {
        im_status_bar_refresh_assistant(s_assistant_label);
    }
    lv_port_lvgl_mutex_unlock();
}

static void im_status_bar_delete_assistant_label(lv_event_t *event)
{
    if (lv_event_get_target(event) == s_assistant_label) {
        s_assistant_label = NULL;
    }
}

/**
 * @brief Create the home screen's assistant label with the latest status.
 * @param parent Parent object for the label.
 * @param text_color RGB text color for the current home theme.
 */
static void im_status_bar_create_assistant_label(lv_obj_t *parent, uint32_t text_color)
{
    lv_obj_t *label = lv_label_create(parent);

    if (label == NULL) {
        return;
    }
    lv_obj_set_style_text_font(label, &jz_ui_font_16, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(text_color), 0);
    lv_obj_center(label);
    lv_obj_add_event_cb(label, im_status_bar_delete_assistant_label, LV_EVENT_DELETE, NULL);
    s_assistant_label = label;

    im_status_bar_refresh_assistant(label);
}
#endif

static void im_status_bar_deleted(lv_event_t *event)
{
    if (lv_event_get_target(event) == s_status_bar) {
        s_status_bar = NULL;
        s_time_label = NULL;
        s_date_label = NULL;
        s_icon_container = NULL;
        s_wifi_chip = NULL;
        s_wifi_chip_icon = NULL;
        s_wifi_chip_text = NULL;
    }
}

static lv_obj_t *im_status_bar_create_with_style(lv_obj_t *parent, bool night)
{
    uint8_t visible_count;
    uint8_t cols;
    uint8_t total_width;
    uint8_t i;
    lv_obj_t *obj;
    lv_obj_t *icon;
    static lv_coord_t col_dsc[IM_STATUS_BAR_MAX_OBJ];
    static lv_coord_t row_dsc[2];
    const uint32_t text_color = night ? UI_THEME_MUTED : IM_STATUS_BAR_TEXT_COLOR;
    const bool panel_home = night && parent == ui_get_page(PAGE_MAIN);
    const lv_coord_t height = panel_home ? im_status_bar_home_height() : UI_STATUS_BAR_HEIGHT;

    if (parent == NULL) {
        return NULL;
    }

    s_time_label = NULL;
    s_date_label = NULL;
    s_icon_container = NULL;
    s_wifi_chip = NULL;
    s_wifi_chip_icon = NULL;
    s_wifi_chip_text = NULL;

    /* Root container. */
    s_status_bar = lv_obj_create(parent);
    if (s_status_bar == NULL) {
        return NULL;
    }
    lv_obj_add_event_cb(s_status_bar, im_status_bar_deleted, LV_EVENT_DELETE, NULL);

    lv_obj_set_size(s_status_bar, get_screen_width(), height);
    lv_obj_set_style_bg_color(s_status_bar, lv_color_hex(night ? UI_THEME_BG : IM_STATUS_BAR_BG_COLOR), 0);
    lv_obj_set_style_radius(s_status_bar, 0, 0);
    lv_obj_set_style_pad_all(s_status_bar, 0, 0);
    lv_obj_set_style_border_width(s_status_bar, 0, 0);
    if (night) {
        lv_obj_set_style_bg_opa(s_status_bar, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_side(s_status_bar, LV_BORDER_SIDE_BOTTOM, 0);
        ui_theme_outline(s_status_bar);
    }
    lv_obj_set_scrollbar_mode(s_status_bar, LV_SCROLLBAR_MODE_OFF);
    lv_obj_align(s_status_bar, LV_ALIGN_TOP_MID, 0, 0);

#if UI_LANDSCAPE_PANEL_UI
    if (panel_home) {
        const lv_coord_t margin = LV_CLAMP(10, get_screen_width() / 32, 32);
        const lv_coord_t badge_size = height >= 52 ? 34 : 28;
        lv_obj_t *badge = ui_panel_badge(s_status_bar, UI_PANEL_ICON_GRID, badge_size, height >= 52 ? 21 : 17);
        lv_obj_align(badge, LV_ALIGN_LEFT_MID, margin, 0);
        lv_obj_t *name = ui_panel_label(s_status_bar, UI_STATUS_BAR_PANEL_TITLE, &jz_ui_font_16, UI_THEME_INK);
        lv_obj_align(name, LV_ALIGN_LEFT_MID, margin + badge_size + 11, 0);
    }
#endif

    /* Time and date on the left, brand mark or assistant status in the middle. */
    for (i = 0; i <= STATUS_BAR_OBJ_BRAND; i++) {
        if (!s_status_bar_configs[i].visible) {
            continue;
        }
        if (panel_home && (i != STATUS_BAR_OBJ_BRAND || get_screen_width() < 500)) {
            continue;
        }

#ifdef CONFIG_APP_AI_ASSISTANT
        if (i == STATUS_BAR_OBJ_BRAND && parent == ui_get_page(PAGE_MAIN)) {
            im_status_bar_create_assistant_label(s_status_bar, text_color);
            continue;
        }
#endif
        obj = jz_create_obj(s_status_bar, &s_status_bar_configs[i]);
        if (night && obj != NULL) {
            if (i == STATUS_BAR_OBJ_BRAND) {
                lv_obj_set_style_img_recolor(obj, lv_color_hex(text_color), 0);
                lv_obj_set_style_img_recolor_opa(obj, LV_OPA_COVER, 0);
            } else {
                lv_obj_set_style_text_color(obj, lv_color_hex(text_color), 0);
            }
        }
        if (s_status_bar_configs[i].id == STATUS_BAR_OBJ_TIME) {
            s_time_label = obj;
        } else if (s_status_bar_configs[i].id == STATUS_BAR_OBJ_DATE) {
            s_date_label = obj;
        }
    }

#if UI_LANDSCAPE_PANEL_UI
    if (night && get_screen_width() >= 440) {
        const lv_coord_t margin = LV_CLAMP(10, get_screen_width() / 32, 32);
        s_wifi_chip = ui_panel_box(s_status_bar);
        lv_obj_set_size(s_wifi_chip, 98, 31);
        lv_obj_align(s_wifi_chip, LV_ALIGN_RIGHT_MID, -margin, 0);
        s_wifi_chip_icon = ui_panel_icon(s_wifi_chip, UI_PANEL_ICON_WIFI, 0xffffff, 17);
        lv_obj_align(s_wifi_chip_icon, LV_ALIGN_LEFT_MID, 11, 0);
        s_wifi_chip_text = ui_panel_label(s_wifi_chip, "", &jz_ui_font_16, UI_THEME_INK);
        lv_obj_align(s_wifi_chip_text, LV_ALIGN_LEFT_MID, 35, 0);
    }
#endif
    visible_count = s_wifi_chip == NULL ? im_status_bar_count_visible_icons() : 0;
    if (visible_count > 0) {
        cols = visible_count;
        total_width = 0;

        for (i = STATUS_BAR_OBJ_BRAND + 1; i < IM_STATUS_BAR_MAX_OBJ; i++) {
            if (s_status_bar_configs[i].visible) {
                total_width += s_status_bar_configs[i].width;
                col_dsc[cols - 1] = s_status_bar_configs[i].width;
                cols--;
            }
        }
        col_dsc[visible_count] = LV_GRID_TEMPLATE_LAST;

        row_dsc[0] = LV_GRID_FR(1);
        row_dsc[1] = LV_GRID_TEMPLATE_LAST;

        /* Right-side icon container, laid out as a grid. */
        s_icon_container = lv_obj_create(s_status_bar);
        if (s_icon_container == NULL) {
            return s_status_bar;
        }

        lv_obj_set_size(s_icon_container, total_width + 20, height);
        lv_obj_set_style_bg_opa(s_icon_container, LV_OPA_0, LV_STATE_DEFAULT);
        lv_obj_set_style_border_width(s_icon_container, 0, 0);
        lv_obj_set_style_pad_all(s_icon_container, 0, 0);
        lv_obj_align(s_icon_container, LV_ALIGN_RIGHT_MID,
                     panel_home ? -LV_CLAMP(10, get_screen_width() / 32, 32) : 0, 0);

        lv_obj_set_layout(s_icon_container, LV_LAYOUT_GRID);
        lv_obj_set_grid_dsc_array(s_icon_container, col_dsc, row_dsc);
        lv_obj_set_style_pad_column(s_icon_container, 5, LV_STATE_DEFAULT);
        lv_obj_set_style_pad_row(s_icon_container, 0, LV_STATE_DEFAULT);

        for (i = STATUS_BAR_OBJ_BRAND + 1; i < IM_STATUS_BAR_MAX_OBJ; i++) {
            if (!s_status_bar_configs[i].visible) {
                continue;
            }

            icon = jz_create_obj(s_icon_container, &s_status_bar_configs[i]);
            if (night && icon != NULL) {
                lv_obj_set_style_img_recolor(icon, lv_color_hex(text_color), 0);
                lv_obj_set_style_img_recolor_opa(icon, LV_OPA_COVER, 0);
            }
            lv_obj_set_grid_cell(icon, LV_GRID_ALIGN_CENTER, (visible_count - 1), 1,
                                 LV_GRID_ALIGN_CENTER, 0, 1);
            visible_count--;
        }
    }

    im_status_bar_update();

    return s_status_bar;
}

lv_obj_t *im_status_bar_create(lv_obj_t *parent)
{
    return im_status_bar_create_with_style(parent, false);
}

lv_obj_t *im_status_bar_create_panel(lv_obj_t *parent)
{
    return im_status_bar_create_with_style(parent, true);
}
