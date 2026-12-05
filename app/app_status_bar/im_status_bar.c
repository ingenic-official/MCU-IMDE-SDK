/**
 * @file im_status_bar.c
 * @brief Home status bar: clock, brand mark and status icons.
 *
 * The bar is built once per home page. The clock labels are refreshed from
 * the time service; the network icon follows the Wi-Fi link and the
 * Bluetooth icon lights up when BLE or classic Bluetooth is enabled.
 */

#include "im_status_bar.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <time.h>

#include "jz_lvgl_common.h"
#include "jz_lvgl_style.h"
#include "ui_common.h"
#include "ui_config.h"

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

/* Saved while building the bar so im_status_bar_update_time() can refresh the labels. */
static lv_obj_t *s_time_label;
static lv_obj_t *s_date_label;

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

lv_obj_t *im_status_bar_create(lv_obj_t *parent)
{
    uint8_t visible_count;
    uint8_t cols;
    uint8_t total_width;
    uint8_t i;
    lv_obj_t *obj;
    lv_obj_t *icon;
    static lv_coord_t col_dsc[IM_STATUS_BAR_MAX_OBJ];
    static lv_coord_t row_dsc[2];

    if (parent == NULL) {
        return NULL;
    }

    s_time_label = NULL;
    s_date_label = NULL;
    s_icon_container = NULL;

    /* Root container. */
    s_status_bar = lv_obj_create(parent);
    if (s_status_bar == NULL) {
        return NULL;
    }

    lv_obj_set_size(s_status_bar, get_screen_width(), UI_STATUS_BAR_HEIGHT);
    lv_obj_set_style_bg_color(s_status_bar, lv_color_hex(IM_STATUS_BAR_BG_COLOR), 0);
    lv_obj_set_style_radius(s_status_bar, 0, 0);
    lv_obj_set_style_pad_all(s_status_bar, 0, 0);
    lv_obj_set_style_border_width(s_status_bar, 0, 0);
    lv_obj_set_scrollbar_mode(s_status_bar, LV_SCROLLBAR_MODE_OFF);
    lv_obj_align(s_status_bar, LV_ALIGN_TOP_MID, 0, 0);

    /* Time and date on the left, brand mark in the middle. */
    for (i = 0; i <= STATUS_BAR_OBJ_BRAND; i++) {
        if (!s_status_bar_configs[i].visible) {
            continue;
        }

        obj = jz_create_obj(s_status_bar, &s_status_bar_configs[i]);
        if (s_status_bar_configs[i].id == STATUS_BAR_OBJ_TIME) {
            s_time_label = obj;
        } else if (s_status_bar_configs[i].id == STATUS_BAR_OBJ_DATE) {
            s_date_label = obj;
        }
    }

    visible_count = im_status_bar_count_visible_icons();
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

        lv_obj_set_size(s_icon_container, total_width + 20, UI_STATUS_BAR_HEIGHT);
        lv_obj_set_style_bg_opa(s_icon_container, LV_OPA_0, LV_STATE_DEFAULT);
        lv_obj_set_style_border_width(s_icon_container, 0, 0);
        lv_obj_set_style_pad_all(s_icon_container, 0, 0);
        lv_obj_align(s_icon_container, LV_ALIGN_RIGHT_MID, 0, 0);

        lv_obj_set_layout(s_icon_container, LV_LAYOUT_GRID);
        lv_obj_set_grid_dsc_array(s_icon_container, col_dsc, row_dsc);
        lv_obj_set_style_pad_column(s_icon_container, 5, LV_STATE_DEFAULT);
        lv_obj_set_style_pad_row(s_icon_container, 0, LV_STATE_DEFAULT);

        for (i = STATUS_BAR_OBJ_BRAND + 1; i < IM_STATUS_BAR_MAX_OBJ; i++) {
            if (!s_status_bar_configs[i].visible) {
                continue;
            }

            icon = jz_create_obj(s_icon_container, &s_status_bar_configs[i]);
            lv_obj_set_grid_cell(icon, LV_GRID_ALIGN_CENTER, (visible_count - 1), 1,
                                 LV_GRID_ALIGN_CENTER, 0, 1);
            visible_count--;
        }
    }

    im_status_bar_update();

    return s_status_bar;
}
