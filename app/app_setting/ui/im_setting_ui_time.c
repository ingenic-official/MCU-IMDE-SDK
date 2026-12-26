/**
 * @file im_setting_ui_time.c
 * @brief Time settings page: NTP server, automatic time switch and timezone.
 */

#include "im_setting_ui_time.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "im_log.h"
#include "im_time_config.h"
#include "im_setting_time.h"
#include "im_time_service.h"
#include "jz_lvgl_style.h"
#include "jz_lvgl_widget.h"
#include "ui_language_setting.h"
#include "im_setting_ui.h"

#if defined(CONFIG_APPLICATION_LANGUAGE_EN)
#define UI_SETTING_TIME_ZONE_FONT (&lv_font_montserrat_14)
#else
#define UI_SETTING_TIME_ZONE_FONT (&jz_ui_font_12)
#endif

/* The timezone dropdown builds "(UTC+8)China"-style entries. */
#define UI_SETTING_TIME_NAME_MAX_LEN 30
/* Index of UTC+0 in s_timezone_mappings (the list starts at UTC-12). */
#define UI_SETTING_TIME_UTC_ZERO_INDEX 12
/* Child index of the content section inside a im_setting_ui_create_subpage() page:
 * header/separator, title row, then the section. */
#define UI_SETTING_TIME_SECTION_INDEX 2

static lv_obj_t *s_time_set_auto;
static lv_obj_t *s_ntp_addr_ta;
static lv_obj_t *s_kb;
static lv_obj_t *s_time_set_manual;
static lv_obj_t *s_date_set_manual;
static im_time_config_t s_time_cfg;

/* Time zone map (extensible) */
static const im_setting_ui_time_zone_t s_timezone_mappings[] = {
    {UI_TIME_ZONE_UTC_12, "UTC-12"}, /* Baker Island -> UTC-12 */
    {UI_TIME_ZONE_UTC_11, "UTC-11"}, /* American Samoa -> UTC-11 */
    {UI_TIME_ZONE_UTC_10, "UTC-10"}, /* Hawaii -> UTC-10 */
    {UI_TIME_ZONE_UTC_9, "UTC-9"},   /* Alaska -> UTC-9 */
    {UI_TIME_ZONE_UTC_8, "UTC-8"},   /* Pacific Time (US & Canada) -> UTC-8 */
    {UI_TIME_ZONE_UTC_7, "UTC-7"},   /* Mountain Time (US & Canada) -> UTC-7 */
    {UI_TIME_ZONE_UTC_6, "UTC-6"},   /* Central Time (US & Canada) -> UTC-6 */
    {UI_TIME_ZONE_UTC_5, "UTC-5"},   /* Eastern Time (US & Canada) -> UTC-5 */
    {UI_TIME_ZONE_UTC_4, "UTC-4"},   /* Atlantic Time (Canada) -> UTC-4 */
    {UI_TIME_ZONE_UTC_3, "UTC-3"},   /* Brazil -> UTC-3 */
    {UI_TIME_ZONE_UTC_2, "UTC-2"},   /* Greenland -> UTC-2 */
    {UI_TIME_ZONE_UTC_1, "UTC-1"},   /* Azores -> UTC-1 */
    {UI_TIME_ZONE_UTC_0, "UTC-0"},   /* London -> UTC-0 */
    {UI_TIME_ZONE_UTC1, "UTC+1"},    /* France -> UTC+1 */
    {UI_TIME_ZONE_UTC2, "UTC+2"},    /* Greece -> UTC+2 */
    {UI_TIME_ZONE_UTC3, "UTC+3"},    /* Russia -> UTC+3 */
    {UI_TIME_ZONE_UTC4, "UTC+4"},    /* Dubai -> UTC+4 */
    {UI_TIME_ZONE_UTC5, "UTC+5"},    /* Pakistan -> UTC+5 */
    {UI_TIME_ZONE_UTC6, "UTC+6"},    /* Bangladesh -> UTC+6 */
    {UI_TIME_ZONE_UTC7, "UTC+7"},    /* Thailand -> UTC+7 */
    {UI_TIME_ZONE_UTC8, "UTC+8"},    /* China -> UTC+8 */
    {UI_TIME_ZONE_UTC9, "UTC+9"},    /* Japan -> UTC+9 */
    {UI_TIME_ZONE_UTC10, "UTC+10"},  /* Australia -> UTC+10 */
    {UI_TIME_ZONE_UTC11, "UTC+11"},  /* Solomon Islands -> UTC+11 */
    {UI_TIME_ZONE_UTC12, "UTC+12"},  /* New Zealand -> UTC+12 */
    {UI_TIME_ZONE_UTC13, "UTC+13"},  /* Tonga -> UTC+13 */
    {UI_TIME_ZONE_UTC14, "UTC+14"},  /* Kiribati -> UTC+14 */
};

static jz_popup_time_text_t s_time_text = {
    .year = UI_SETTING_TIME_YEAR,
    .month = UI_SETTING_TIME_MONTH,
    .day = UI_SETTING_TIME_DAY,
    .hour = UI_SETTING_TIME_HOUR,
    .minute = UI_SETTING_TIME_MINUTE
};

#define UI_SETTING_TIME_ZONE_COUNT JZ_LV_ARRAY_SIZE(s_timezone_mappings)

// clang-format off
static jz_lv_style_t s_time_style_d[] = {
    {
        "FLAG_CLICKABLE_STYLE",
        {
            {JZ_LV_STYLE_ADD_FLAG, {.flag = LV_OBJ_FLAG_CLICKABLE}}
        },
        1
    },
    {
        "FLAG_HIDDEN_STYLE",
        {
            {JZ_LV_STYLE_ADD_FLAG, {.flag = LV_OBJ_FLAG_HIDDEN}}
        },
        1
    },
    {
        "TIME_SET_AUTO",
        {
            {JZ_LV_STYLE_FLEX_FLOW, {.flex_flow = LV_FLEX_FLOW_ROW}},
            {JZ_LV_STYLE_WIDTH_PCT, {.num = 100}},
            {JZ_LV_STYLE_HEIGHT_AUTO, {}},
            {JZ_LV_STYLE_BG_OPA, {.opa = LV_OPA_TRANSP, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_PAD_VER, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_PAD_HOR, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BORDER_WIDTH, {.num = 0, .part = LV_PART_MAIN}}
        },
        7
    },
    {
        "NTP_ADDRESS_TEXT",
        {
            {JZ_LV_STYLE_WIDTH_PCT, {.num = 100}},
            {JZ_LV_STYLE_HEIGHT_AUTO, {}},
            {JZ_LV_STYLE_TEXT_FONT, {.font = &jz_ui_font_16, .part = LV_PART_MAIN}}
        },
        3
    },
    {
        "TIME_OTHER_SECTION",
        {
            {JZ_LV_STYLE_RADIUS, {.num = 12, .part = LV_PART_MAIN}},
        },
        1
    },
    {
        "TIME_ZONE_LABEL",
        {
            {JZ_LV_STYLE_PAD_RIGHT, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_TEXT_FONT, {.font = &jz_ui_font_16, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_SET_TEXT, {.text = UI_SETTING_TIME_ZONE}},
            {JZ_LV_STYLE_FLEX_GROW, {.num = 1}}
        },
        4
    },
    {
        "TIME_LIST",
        {
            {JZ_LV_STYLE_TEXT_FONT, {.font = UI_SETTING_TIME_ZONE_FONT, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_TEXT_FONT, {.font = &lv_font_montserrat_14, .part = LV_PART_INDICATOR}},
            {JZ_LV_STYLE_ALIGN, {.align.align= LV_ALIGN_RIGHT_MID, .align.x_ofs = 0, .align.y_ofs = 0}},
            {JZ_LV_STYLE_BORDER_WIDTH, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_WIDTH_PCT, {.num = 73}},
            {JZ_LV_STYLE_PAD_LEFT, {.num = 0, .part = LV_PART_MAIN}}
        },
        6
    },
};
// clang-format on

static void im_setting_ui_time_delete_kb(void)
{
    /* Shared teardown: the keyboard owns the pinyin IME binding. */
    jz_lv_keyboard_destroy(s_kb);
    s_kb = NULL;
}

/* Release the keyboard when the page goes away, however the user leaves it. */
static void im_setting_ui_time_page_delete_cb(lv_event_t *)
{
    im_setting_ui_time_delete_kb();
}

static void im_setting_ui_time_kb_event_cb(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    const char *ntp_server;
    error_code_t ret;

    if (code != LV_EVENT_READY) {
        return;
    }

    ntp_server = lv_textarea_get_text(s_ntp_addr_ta);
    ret = im_time_ntp_set_server(ntp_server);
    if (ret != IM_OK) {
        IM_LOGE("set ntp server failed: %d", (int)ret);
    }

    im_setting_ui_time_delete_kb();
}

static void im_setting_ui_time_ta_event_cb(lv_event_t *e)
{
    lv_obj_t *ta = lv_event_get_target(e);

    if (s_kb == NULL) {
        s_kb = jz_lv_keyboard_create(ta);
        if (s_kb == NULL) {
            IM_LOGE("create keyboard failed");
            return;
        }

        lv_obj_add_event_cb(s_kb, im_setting_ui_time_kb_event_cb, LV_EVENT_ALL, NULL);
    } else {
        lv_keyboard_set_textarea(s_kb, ta);
    }
}

/**
 * @brief Get the UTC string for a dropdown index
 */
static const char *im_setting_ui_time_get_utc_from_index(uint32_t index)
{
    if (index < UI_SETTING_TIME_ZONE_COUNT) {
        return s_timezone_mappings[index].utc;
    }

    return NULL;
}

/**
 * @brief Find the index of a UTC string
 * @return Index in s_timezone_mappings, or -1 when the string is unknown
 */
static int im_setting_ui_time_find_index_by_utc(const char *utc)
{
    int i;

    if (utc == NULL) {
        return -1;
    }

    for (i = 0; i < (int)UI_SETTING_TIME_ZONE_COUNT; i++) {
        if (strcmp(s_timezone_mappings[i].utc, utc) == 0) {
            return i;
        }
    }

    return -1;
}

static void im_setting_ui_time_time_list_cb(lv_event_t *e)
{
    lv_obj_t *dropdown = lv_event_get_target(e);
    uint16_t time_zone_id;
    const char *utc;
    error_code_t ret;

    if ((dropdown == NULL) || !lv_obj_is_valid(dropdown)) {
        IM_LOGW("time list obj invalid");
        return;
    }

    time_zone_id = lv_dropdown_get_selected(dropdown);
    utc = im_setting_ui_time_get_utc_from_index(time_zone_id);
    if (utc == NULL) {
        return;
    }

    ret = im_time_set_timezone(utc);
    if (ret != IM_OK) {
        IM_LOGE("set timezone failed: %d", (int)ret);
    }
}

static void im_setting_ui_time_time_sync_cb(lv_event_t *e)
{
    lv_obj_t *obj = lv_event_get_target(e);
    im_hmi_msg_t msg = {0};

    if ((obj == NULL) || !lv_obj_is_valid(obj)) {
        IM_LOGW("time sync obj invalid");
        return;
    }

    /* Hand the request to the service handler: the NTP query blocks, and
     * this is an LVGL event callback. */
    msg.msg_type = IM_HMI_TYPE_TIME_SYNC;
    if (!im_send_msg_to_service(msg)) {
        IM_LOGE("send time sync cmd failed");
    }
}

static void im_setting_ui_time_manual_time_ok_cb(lv_event_t *e)
{
    lv_obj_t *btn = lv_event_get_current_target(e);
    lv_obj_t *box = lv_obj_get_parent(lv_obj_get_parent(btn));
    lv_obj_t *roller_cont = lv_obj_get_child(box, 1);
    uint8_t hour;
    uint8_t min;

    hour = (uint8_t)lv_roller_get_selected(lv_obj_get_child(roller_cont, 0));
    min = (uint8_t)lv_roller_get_selected(lv_obj_get_child(roller_cont, 2));

    im_setting_time_set_clock(hour, min);
}

static void im_setting_ui_time_manual_date_ok_cb(lv_event_t *e)
{
    lv_obj_t *btn = lv_event_get_current_target(e);
    lv_obj_t *box = lv_obj_get_parent(lv_obj_get_parent(btn));
    lv_obj_t *roller_cont = lv_obj_get_child(box, 1);
    uint16_t year;
    uint8_t month;
    uint8_t day;

    /* The year roller lists 1900..2099, the month roller 01..12. */
    year = (uint16_t)(1900 + lv_roller_get_selected(lv_obj_get_child(roller_cont, 0)));
    month = (uint8_t)(lv_roller_get_selected(lv_obj_get_child(roller_cont, 2)) + 1);
    day = (uint8_t)(lv_roller_get_selected(lv_obj_get_child(roller_cont, 4)) + 1);

    im_setting_time_set_date(year, month, day);
}

static void im_setting_ui_time_auto_switch_event(lv_event_t *e)
{
    lv_obj_t *sw = lv_event_get_target(e);
    bool auto_on = lv_obj_has_state(sw, LV_STATE_CHECKED);
    error_code_t ret;

    if (auto_on) {
        jz_lv_apply_style_by_name(s_time_set_manual, "FLAG_HIDDEN_STYLE", s_time_style_d,
                                  JZ_LV_ARRAY_SIZE(s_time_style_d));
        jz_lv_apply_style_by_name(s_date_set_manual, "FLAG_HIDDEN_STYLE", s_time_style_d,
                                  JZ_LV_ARRAY_SIZE(s_time_style_d));
        lv_obj_mark_layout_as_dirty(lv_obj_get_parent(sw));
    } else {
        lv_obj_clear_flag(s_time_set_manual, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(s_date_set_manual, LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_to_index(s_time_set_manual, lv_obj_get_index(sw) + 1);
        lv_obj_move_to_index(s_date_set_manual, lv_obj_get_index(s_time_set_manual) + 1);
        lv_obj_mark_layout_as_dirty(lv_obj_get_parent(sw));
    }

    ret = im_time_get_config(&s_time_cfg);
    if (ret != IM_OK) {
        IM_LOGE("get time config failed: %d", (int)ret);
    }
    IM_LOGI("auto_time_enable:%d auto_on:%d", (int)s_time_cfg.auto_time_enable, (int)auto_on);
    if (s_time_cfg.auto_time_enable != auto_on) {
        s_time_cfg.auto_time_enable = auto_on;
        ret = im_time_update_config(&s_time_cfg);
        if (ret != IM_OK) {
            IM_LOGE("update time config failed: %d", (int)ret);
            return;
        }
        ret = im_time_save_config();
        if (ret != IM_OK) {
            IM_LOGE("save time config failed: %d", (int)ret);
        }
    }
}

/* Seed the popup rollers with the current clock. Before the first NTP sync the
 * software clock is invalid, so use the same placeholder date as the status
 * bar instead of leaving the roller at 1900. */
#define UI_SETTING_TIME_DEFAULT_YEAR 2026
#define UI_SETTING_TIME_DEFAULT_MONTH 1
#define UI_SETTING_TIME_DEFAULT_DAY 1

static void im_setting_ui_time_fill_popup_values(void)
{
    struct tm tm;
    error_code_t ret;

    ret = im_time_get_local_tm(&tm);
    if (ret != IM_OK) {
        memset(&tm, 0, sizeof(tm));
        tm.tm_year = UI_SETTING_TIME_DEFAULT_YEAR - 1900;
        tm.tm_mon = UI_SETTING_TIME_DEFAULT_MONTH - 1;
        tm.tm_mday = UI_SETTING_TIME_DEFAULT_DAY;
    }

    s_time_text.year_value = tm.tm_year + 1900;
    s_time_text.month_value = tm.tm_mon + 1;
    s_time_text.day_value = tm.tm_mday;
    s_time_text.hour_value = tm.tm_hour;
    s_time_text.minute_value = tm.tm_min;
}

static void im_setting_ui_time_manual_time_click_cb(lv_event_t *e)
{
    jz_popup_item_t popup_items[] = {
        JZ_POPUP_TIME(NULL, &s_time_text),
        JZ_POPUP_BUTTON(NULL, UI_GENERAL_BUTTON_CANCEL, jz_lv_button_cancel_cb, NULL),
        JZ_POPUP_BUTTON(NULL, UI_GENERAL_BUTTON_OK, im_setting_ui_time_manual_time_ok_cb, NULL),
    };
    lv_obj_t *popup;

    (void)e;

    im_setting_ui_time_fill_popup_values();

    popup = jz_lv_popup_create(lv_layer_top(), UI_SETTING_MANUAL_TIME, popup_items,
                               JZ_LV_ARRAY_SIZE(popup_items));
    if (popup == NULL) {
        IM_LOGE("create manual time popup failed");
    }
#if UI_LANDSCAPE_PANEL_UI
    else {
        im_setting_ui_apply_theme(popup);
    }
#endif
}

static void im_setting_ui_time_manual_date_click_cb(lv_event_t *e)
{
    jz_popup_item_t popup_items[] = {
        JZ_POPUP_DATE(NULL, &s_time_text),
        JZ_POPUP_BUTTON(NULL, UI_GENERAL_BUTTON_CANCEL, jz_lv_button_cancel_cb, NULL),
        JZ_POPUP_BUTTON(NULL, UI_GENERAL_BUTTON_OK, im_setting_ui_time_manual_date_ok_cb, NULL),
    };
    lv_obj_t *popup;

    (void)e;

    im_setting_ui_time_fill_popup_values();

    popup = jz_lv_popup_create(lv_layer_top(), UI_SETTING_MANUAL_DATE, popup_items,
                               JZ_LV_ARRAY_SIZE(popup_items));
    if (popup == NULL) {
        IM_LOGE("create manual date popup failed");
    }
#if UI_LANDSCAPE_PANEL_UI
    else {
        im_setting_ui_apply_theme(popup);
    }
#endif
}

lv_obj_t *im_setting_ui_create_time(lv_obj_t *parent)
{
    lv_obj_t *page;
    lv_obj_t *section;
    lv_obj_t *auto_switch;
    lv_obj_t *time_sync;
    lv_obj_t *time_zone;
    lv_obj_t *time_zone_label;
    lv_obj_t *time_list;
    lv_obj_t *dropdown_list;
    char timezone_name[UI_SETTING_TIME_NAME_MAX_LEN];
    error_code_t ret;
    int index;
    int i;
    int utc;

    if (parent == NULL) {
        IM_LOGE("create setting time: parent is null");
        return NULL;
    }

    ret = im_time_get_config(&s_time_cfg);
    if (ret != IM_OK) {
        IM_LOGE("get time config failed: %d", (int)ret);
    }
    IM_LOGI("auto time enable:%d ntp server ip:%s time zone:%s",
            (int)s_time_cfg.auto_time_enable, s_time_cfg.server_ip, s_time_cfg.time_zone);

    page = im_setting_ui_create_subpage(parent, UI_SETTING_PAGE_TIME, UI_SETTING_TIME_SETTING);
    if (page == NULL) {
        IM_LOGE("create time subpage failed");
        return NULL;
    }

    /* The keyboard lives on the top layer, so leaving this page while it is open
     * would leave it (and the pinyin IME) on screen; release both on teardown. */
    lv_obj_add_event_cb(page, im_setting_ui_time_page_delete_cb, LV_EVENT_DELETE, NULL);

    section = lv_obj_get_child(page, UI_SETTING_TIME_SECTION_INDEX);
    if (section == NULL) {
        IM_LOGE("time settings section is null");
        return page;
    }

    s_time_set_auto = lv_obj_create(section);
    if (s_time_set_auto == NULL) {
        IM_LOGE("create auto time container failed");
        return page;
    }
    jz_lv_apply_style_by_name(s_time_set_auto, "TIME_SET_AUTO", s_time_style_d,
                              JZ_LV_ARRAY_SIZE(s_time_style_d));

    s_ntp_addr_ta = lv_textarea_create(s_time_set_auto);
    if (s_ntp_addr_ta == NULL) {
        IM_LOGE("create ntp address textarea failed");
        return page;
    }
    if (s_time_cfg.server_ip[0]) {
        lv_textarea_set_text(s_ntp_addr_ta, s_time_cfg.server_ip);
    } else {
        lv_textarea_set_placeholder_text(s_ntp_addr_ta, UI_SETTING_NTP_TEXTAREA_HINT);
    }
    jz_lv_apply_style_by_name(s_ntp_addr_ta, "NTP_ADDRESS_TEXT", s_time_style_d,
                              JZ_LV_ARRAY_SIZE(s_time_style_d));
    lv_obj_add_event_cb(s_ntp_addr_ta, im_setting_ui_time_ta_event_cb, LV_EVENT_CLICKED, NULL);

    auto_switch = jz_lv_menu_switch_create(section, NULL, UI_SETTING_TIME_ATUO_SETTING,
                                           s_time_cfg.auto_time_enable,
                                           im_setting_ui_time_auto_switch_event, NULL);

    s_time_set_manual = jz_lv_menu_cont_create(section, LV_SYMBOL_RIGHT, UI_SETTING_MANUAL_TIME,
                                               JZ_LV_CONT_VARIANT_2,
                                               im_setting_ui_time_manual_time_click_cb, NULL);
    if (s_time_set_manual == NULL) {
        IM_LOGE("create manual time row failed");
        return page;
    }
    jz_lv_apply_style_by_name(s_time_set_manual, "FLAG_CLICKABLE_STYLE", s_time_style_d,
                              JZ_LV_ARRAY_SIZE(s_time_style_d));
    jz_lv_apply_style_by_name(s_time_set_manual, "FLAG_HIDDEN_STYLE", s_time_style_d,
                              JZ_LV_ARRAY_SIZE(s_time_style_d));

    s_date_set_manual = jz_lv_menu_cont_create(section, LV_SYMBOL_RIGHT, UI_SETTING_MANUAL_DATE,
                                               JZ_LV_CONT_VARIANT_2,
                                               im_setting_ui_time_manual_date_click_cb, NULL);
    if (s_date_set_manual == NULL) {
        IM_LOGE("create manual date row failed");
        return page;
    }
    jz_lv_apply_style_by_name(s_date_set_manual, "FLAG_CLICKABLE_STYLE", s_time_style_d,
                              JZ_LV_ARRAY_SIZE(s_time_style_d));
    jz_lv_apply_style_by_name(s_date_set_manual, "FLAG_HIDDEN_STYLE", s_time_style_d,
                              JZ_LV_ARRAY_SIZE(s_time_style_d));

    jz_lv_menu_cont_create(page, NULL, UI_SETTING_TIME_OTHER, JZ_LV_CONT_VARIANT_1, NULL, NULL);
    section = lv_menu_section_create(page);
    if (section == NULL) {
        IM_LOGE("create time section failed");
        return page;
    }
    jz_lv_apply_style_by_name(section, "TIME_OTHER_SECTION", s_time_style_d,
                              JZ_LV_ARRAY_SIZE(s_time_style_d));

    if (!s_time_cfg.auto_time_enable) {
        if (auto_switch != NULL) {
            lv_event_send(auto_switch, LV_EVENT_VALUE_CHANGED, NULL);
        } else {
            IM_LOGE("create auto time switch failed");
        }
    }

    time_sync = jz_lv_menu_cont_create(section, LV_SYMBOL_RIGHT, UI_SETTING_TIME_SYNC,
                                       JZ_LV_CONT_VARIANT_2, im_setting_ui_time_time_sync_cb, NULL);
    if (time_sync == NULL) {
        IM_LOGE("create time sync row failed");
        return page;
    }
    jz_lv_apply_style_by_name(time_sync, "FLAG_CLICKABLE_STYLE", s_time_style_d,
                              JZ_LV_ARRAY_SIZE(s_time_style_d));

    time_zone = lv_menu_cont_create(section);
    if (time_zone == NULL) {
        IM_LOGE("create timezone row failed");
        return page;
    }

    time_zone_label = lv_label_create(time_zone);
    if (time_zone_label == NULL) {
        IM_LOGE("create timezone label failed");
        return page;
    }
    lv_label_set_long_mode(time_zone_label, LV_LABEL_LONG_CLIP);
    jz_lv_apply_style_by_name(time_zone_label, "TIME_ZONE_LABEL", s_time_style_d,
                              JZ_LV_ARRAY_SIZE(s_time_style_d));

    time_list = lv_dropdown_create(time_zone);
    if (time_list == NULL) {
        IM_LOGE("create timezone dropdown failed");
        return page;
    }
    dropdown_list = lv_dropdown_get_list(time_list);
    if (dropdown_list != NULL) {
        lv_obj_set_style_text_font(dropdown_list, UI_SETTING_TIME_ZONE_FONT, LV_PART_MAIN);
    }
    lv_dropdown_clear_options(time_list);

    for (i = 0; i < (int)UI_SETTING_TIME_ZONE_COUNT; i++) {
        memset(timezone_name, 0, sizeof(timezone_name));
        utc = i - UI_SETTING_TIME_UTC_ZERO_INDEX;
        if (utc >= 0) {
            snprintf(timezone_name, sizeof(timezone_name), "(UTC+%d)%s", utc,
                     s_timezone_mappings[i].display_name);
        } else {
            snprintf(timezone_name, sizeof(timezone_name), "(UTC%d)%s", utc,
                     s_timezone_mappings[i].display_name);
        }
        lv_dropdown_add_option(time_list, timezone_name, LV_DROPDOWN_POS_LAST);
    }

    jz_lv_apply_style_by_name(time_list, "TIME_LIST", s_time_style_d,
                              JZ_LV_ARRAY_SIZE(s_time_style_d));
    lv_obj_add_event_cb(time_list, im_setting_ui_time_time_list_cb, LV_EVENT_VALUE_CHANGED, NULL);

    if (s_time_cfg.time_zone[0]) {
        index = im_setting_ui_time_find_index_by_utc(s_time_cfg.time_zone);
        if (index < 0) {
            /* Unknown saved zone: keep the old UTC-12 default. */
            index = 0;
        }
        lv_dropdown_set_selected(time_list, (uint16_t)index);
    } else {
        lv_dropdown_set_selected(time_list, 0);
    }

    return page;
}
