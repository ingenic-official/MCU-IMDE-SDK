/**
 * @file im_setting_ui_net.c
 * @brief Network settings page: Ethernet info, Wi-Fi switch, scan and join.
 */

#include "im_setting_ui_net.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "hmi_service.h"
#include "im_log.h"
#include "im_net_wifi_config.h"
#include "jz_lvgl_style.h"
#include "jz_lvgl_widget.h"
#include "lv_port_lvgl_mutex.h"
#include "im_setting_ui.h"
#include "im_status_bar.h"
#include "im_setting_wifi.h"

/* Refresh spinner animation: period and arc length. */
#define UI_SETTING_NET_SPINNER_PERIOD_MS 800
#define UI_SETTING_NET_SPINNER_ARC_DEG 60

static lv_obj_t *s_refresh_spinner_obj;
static lv_obj_t *s_refresh_btn;
static lv_obj_t *s_wifi_list_section;
static lv_obj_t *s_wifi_info;
static lv_obj_t *s_wifi_list;
static lv_obj_t *s_wifi_connected;
static lv_obj_t *s_wifi_info_page;
static lv_obj_t *s_wifi_label;
static lv_obj_t *s_ok_btn;

#if UI_LANDSCAPE_PANEL_UI
static lv_obj_t *s_wifi_summary;

static void im_setting_ui_net_refresh_summary(void)
{
    im_setting_wifi_link_info_t link;
    const char *status = UI_SETTING_WIFI_NOT_CONNECTED;

    if (s_wifi_summary == NULL) {
        return;
    }
    if (!im_setting_wifi_ready()) {
        status = UI_SETTING_WIFI_UNAVAILABLE;
    } else if (!im_setting_wifi_enabled()) {
        status = UI_SETTING_WIFI_OFF;
    } else if (im_setting_wifi_get_link_info(&link) == 0 && link.connected) {
        status = link.ssid[0] != '\0' ? link.ssid : UI_SETTING_WIFI_CONNECTED;
    }
    lv_label_set_text(s_wifi_summary, status);
}

static void im_setting_ui_net_summary_deleted(lv_event_t *e)
{
    (void)e;
    s_wifi_summary = NULL;
}

void im_setting_ui_net_bind_summary(lv_obj_t *label)
{
    s_wifi_summary = label;
    lv_obj_add_event_cb(label, im_setting_ui_net_summary_deleted, LV_EVENT_DELETE, NULL);
    im_setting_ui_net_refresh_summary();
}
#endif

/* Scan snapshot owned by the UI: the module never hands out a pointer into its
 * internal storage, the UI pulls the list into its own buffer. */
static im_setting_wifi_ap_t s_scan_results[IM_SETTING_WIFI_MAX_SCAN_RESULTS];

static bool im_setting_ui_net_wifi_get_connected(void)
{
    im_setting_wifi_link_info_t info;
    int ret;

    ret = im_setting_wifi_get_link_info(&info);
    if (ret != 0) {
        return false;
    }

    return info.connected;
}

/* Forward declarations: these are all called before their definitions appear
 * further down this file. */
static void im_setting_ui_net_clear_refresh_spinner(void);
static void im_setting_ui_net_clear_refresh_spinner_body(void);
static lv_obj_t *im_setting_ui_net_create_refresh_spinner(lv_obj_t *parent);
static lv_obj_t *im_setting_ui_net_create_ethernet(lv_obj_t *parent);
static lv_obj_t *im_setting_ui_net_create_wifi_info(lv_obj_t *parent);
static lv_obj_t *im_setting_ui_net_create_wifi(void);

/* Commands without a payload: the module's service-side handler performs them
 * on the HMI thread. The service is not called from here at all -- it only owns
 * configuration, the connection and the reconnection. */
static void im_setting_ui_net_wifi_send_simple_cmd(uint32_t cmd)
{
    im_hmi_msg_t msg = {0};
    bool sent;

    switch (cmd) {
    case IM_SETTING_WIFI_SER_CMD_ENABLE:
    case IM_SETTING_WIFI_SER_CMD_DISABLE:
    case IM_SETTING_WIFI_SER_CMD_SCAN:
        break;

    default:
        IM_LOGW("unsupported wifi simple cmd: %d", (int)cmd);
        return;
    }

    msg.msg_type = IM_HMI_TYPE_WIFI;
    msg.cmd = cmd;
    msg.data = NULL;
    msg.len = 0;

    sent = im_send_msg_to_service(msg);
    if (!sent) {
        IM_LOGW("send wifi cmd failed: %d", (int)cmd);
        im_setting_ui_net_clear_refresh_spinner_body();
    }
}

static void im_setting_ui_net_wifi_send_connect(const char *ssid, const char *pwd)
{
    im_hmi_msg_t msg = {0};
    im_setting_wifi_connect_req_t *connect_req;
    bool sent;

    connect_req = (im_setting_wifi_connect_req_t *)im_hmi_payload_alloc(sizeof(*connect_req));
    if (connect_req == NULL) {
        IM_LOGE("alloc wifi connect request failed");
        return;
    }

    memset(connect_req, 0, sizeof(*connect_req));
    if (ssid != NULL) {
        strncpy(connect_req->ssid, ssid, sizeof(connect_req->ssid) - 1);
    }
    if (pwd != NULL) {
        strncpy(connect_req->password, pwd, sizeof(connect_req->password) - 1);
    }

    msg.msg_type = IM_HMI_TYPE_WIFI;
    msg.cmd = IM_SETTING_WIFI_SER_CMD_CONNECT;
    msg.data = connect_req;
    msg.len = sizeof(*connect_req);

    sent = im_send_msg_to_service(msg);
    if (!sent) {
        IM_LOGE("send wifi connect request failed");
    }
}

// clang-format off
static jz_lv_style_t s_setting_net_style_d[] = {
    {
        "DISABLE_STYLE",
        {
            {JZ_LV_STYLE_TEXT_COLOR, {.color = 0x999999, .part = LV_PART_MAIN}} /* grey */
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
        "ETH_WIFI_INFO_PAGE",
        {
            {JZ_LV_STYLE_PAD_VER, {.num = 3, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_PAD_HOR, {.num = 5, .part = LV_PART_MAIN}}
        },
        2
    },
    {
        "ETH_WIFI_INFO_SEPRATOR",
        {
            {JZ_LV_STYLE_PAD_LEFT, {.num = 20, .part = LV_PART_MAIN}}
        },
        1
    },
    {
        "ETH_WIFI_INFO_LIST_SECTION",
        {
            {JZ_LV_STYLE_BG_COLOR, {.color = UI_SETTING_SECTION_COLOR, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_PAD_VER, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_PAD_HOR, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_PAD_ROW, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_RADIUS, {.num = 12, .part = LV_PART_MAIN}},
        },
        5
    },
    {
        "REFRESH_BTN",
        {
            {JZ_LV_STYLE_WIDTH_NUM, {.num = 32}},
            {JZ_LV_STYLE_HEIGHT_NUM, {.num = 32}},
            {JZ_LV_STYLE_BG_OPA, {.opa = LV_OPA_TRANSP, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BORDER_WIDTH, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_ALIGN, {.align.align= LV_ALIGN_RIGHT_MID, .align.x_ofs = -2, .align.y_ofs = 0}}
        },
        5
    },
    {
        "REFRESH_BTN_CLICK",
        {
            {JZ_LV_STYLE_BG_COLOR, {.color = 0x999999, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BG_OPA, {.opa = LV_OPA_70, .part = LV_PART_MAIN}}
        },
        2
    },
    {
        "REFRESH_LABEL",
        {
            {JZ_LV_STYLE_TEXT_FONT, {.font = &lv_font_montserrat_20, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_TEXT_COLOR, {.color = 0x000000, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_ALIGN, {.align.align= LV_ALIGN_CENTER, .align.x_ofs = 0, .align.y_ofs = 0}},
            {JZ_LV_STYLE_SET_TEXT, {.text = LV_SYMBOL_REFRESH}}
        },
        4
    },
    {
        "REFRESH_SPINNER_SECTION",
        {
            {JZ_LV_STYLE_BORDER_WIDTH, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_WIDTH_PCT, {.num = 100}},
            {JZ_LV_STYLE_HEIGHT_NUM, {.num = 120}},
            {JZ_LV_STYLE_ALIGN, {.align.align= LV_ALIGN_CENTER, .align.x_ofs = 0, .align.y_ofs = 0}}
        },
        4
    },
    {
        "REFRESH_SPINNER",
        {
            {JZ_LV_STYLE_SET_SIZE, {.width = 60, .height = 60}},
            {JZ_LV_STYLE_ALIGN, {.align.align= LV_ALIGN_CENTER, .align.x_ofs = 0, .align.y_ofs = 0}}
        },
        2
    },
    {
        "WIFI_LIST",
        {
            {JZ_LV_STYLE_WIDTH_PCT, {.num = 100}},
            {JZ_LV_STYLE_HEIGHT_AUTO, {}},
            {JZ_LV_STYLE_BG_OPA, {.opa = LV_OPA_TRANSP, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_PAD_VER, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_PAD_HOR, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BORDER_WIDTH, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_TEXT_FONT, {.font = &jz_ui_font_16, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_SCROLLBAR_MODE, {.scrollbar_mode = LV_SCROLLBAR_MODE_OFF}}
        },
        8
    },

};

// clang-format on
/* Network list key/value pairs (default KEY & VALUE). */
static const char *s_ethernet_list_keys[] = {
    UI_SETTING_ETHERNET_IP,
    UI_SETTING_ETHERNET_MASK,
    UI_SETTING_ETHERNET_GATE,
    "DNS:",
};
static const char *s_ethernet_list_values[] = {
    "192.168.1.100",
    "255.255.255.0",
    "192.168.1.1",
    "8.8.8.8",
};
static const char *s_wifi_info_list_keys[] = {
    "MAC:",
    UI_SETTING_ETHERNET_IP,
};
static const char *s_wifi_info_list_values[] = {
    "00:0A:02:0B:03:0C",
    "192.168.1.1",
};

static char s_ssid_buf[IM_NET_WIFI_SSID_MAX_LEN];

/* WiFi dialog callbacks. */
static void im_setting_ui_net_wifi_cancel_cb(lv_event_t *e)
{
    lv_obj_t *parent;

    parent = lv_obj_get_parent(lv_event_get_current_target(e));
    if (lv_obj_is_valid(parent)) {
        lv_obj_del(parent);
    }
}

static void im_setting_ui_net_wifi_ok_cb(lv_event_t *e)
{
    lv_obj_t *btn_cont;
    lv_obj_t *box;
    lv_obj_t *title_label;
    lv_obj_t *pwd_cont;
    lv_obj_t *ta;
    const char *wifi_name = NULL;
    const char *pwd = NULL;

    s_ok_btn = lv_event_get_current_target(e);
    btn_cont = lv_obj_get_parent(s_ok_btn);
    box = lv_obj_get_parent(btn_cont);

    /* Get the WiFi name (the title label is child 0 of the box). */
    title_label = lv_obj_get_child(box, 0);
    if ((title_label != NULL) && lv_obj_check_type(title_label, &lv_label_class)) {
        wifi_name = lv_label_get_text(title_label);
    }

    /* Get the password input (child 0 of child 2 of the box). */
    pwd_cont = lv_obj_get_child(box, 2);
    if (pwd_cont != NULL) {
        ta = lv_obj_get_child(pwd_cont, 0);
        if ((ta != NULL) && lv_obj_check_type(ta, &lv_textarea_class)) {
            pwd = lv_textarea_get_text(ta);
        }
    }

    /* The password is deliberately never logged. */
    if (wifi_name == NULL) {
        IM_LOGE("get wifi name failed");
        return;
    }
    IM_LOGI("wifi name: %s, len: %d", wifi_name, (int)strlen(wifi_name));

    strncpy(s_ssid_buf, wifi_name, sizeof(s_ssid_buf) - 1);
    s_ssid_buf[sizeof(s_ssid_buf) - 1] = '\0';

    /* The password goes straight into the HMI payload: the send call copies it
     * out synchronously and tolerates NULL, so it is never held in a static. */
    im_setting_ui_net_wifi_send_connect(s_ssid_buf, pwd);

    /* Wait for the WiFi connection result: show the hint and lock the button. */
    s_wifi_label = lv_obj_get_child(box, 1);
    if ((s_wifi_label != NULL) && lv_obj_check_type(s_wifi_label, &lv_label_class)) {
        lv_label_set_text(s_wifi_label, UI_SETTING_WIFI_CONNECTING);
    }

    if ((s_ok_btn != NULL) && lv_obj_check_type(s_ok_btn, &lv_btn_class)) {
        lv_obj_add_state(s_ok_btn, LV_STATE_DISABLED);
    }
}

static void im_setting_ui_net_start_scan(void)
{
    bool section_valid;

    if (s_refresh_spinner_obj != NULL) {
        return;
    }

    if ((s_wifi_list != NULL) && lv_obj_is_valid(s_wifi_list)) {
        lv_obj_clean(s_wifi_list);
    }

    if (s_refresh_btn != NULL && lv_obj_is_valid(s_refresh_btn)) {
        lv_obj_add_state(s_refresh_btn, LV_STATE_DISABLED);
    }

    section_valid = (s_wifi_list_section != NULL) && lv_obj_is_valid(s_wifi_list_section);
    if (section_valid) {
        im_setting_ui_net_create_refresh_spinner(s_wifi_list_section);
    } else {
        IM_LOGE("wifi list section is invalid");
    }

    im_setting_ui_net_wifi_send_simple_cmd(IM_SETTING_WIFI_SER_CMD_SCAN);
}

static void im_setting_ui_net_refresh_btn_event_cb(lv_event_t *e)
{
    (void)e;
    im_setting_ui_net_start_scan();
}

static void im_setting_ui_net_wifi_name_click_cb(lv_event_t *e)
{
    lv_obj_t *btn;
    lv_obj_t *label;
    const char *wifi_name;
    lv_obj_t *popup;
    jz_popup_item_t popup_items[] = {
        JZ_POPUP_LABEL(NULL, UI_SETTING_WIFI_ENTER_PWD, NULL, NULL),
        JZ_POPUP_TEXTAREA(NULL, NULL, "Password", true, true, NULL, NULL),
        JZ_POPUP_BUTTON(NULL, UI_GENERAL_BUTTON_CANCEL, im_setting_ui_net_wifi_cancel_cb, NULL),
        JZ_POPUP_BUTTON_ASYNC(NULL, UI_GENERAL_BUTTON_OK, im_setting_ui_net_wifi_ok_cb, NULL),
    };

    btn = lv_event_get_target(e);
    label = lv_obj_get_child(btn, 0);
    if ((label == NULL) || !lv_obj_check_type(label, &lv_label_class)) {
        IM_LOGE("wifi list label invalid");
        return;
    }
    wifi_name = lv_label_get_text(label);

    popup = jz_lv_popup_create(lv_layer_top(), wifi_name, popup_items,
                               JZ_LV_ARRAY_SIZE(popup_items));
    if (popup == NULL) {
        IM_LOGE("create wifi password popup failed");
    }
#if UI_LANDSCAPE_PANEL_UI
    else {
        im_setting_ui_apply_theme(popup);
    }
#endif
}

static void im_setting_ui_net_wifi_switch_event_cb(lv_event_t *e)
{
    lv_obj_t *sw;
    bool wifi_on;
    bool info_valid;
    bool section_valid;
    bool list_valid;
    bool connected;

    sw = lv_event_get_target(e);
    wifi_on = lv_obj_has_state(sw, LV_STATE_CHECKED);

    info_valid = (s_wifi_info != NULL) && lv_obj_is_valid(s_wifi_info);
    section_valid = (s_wifi_list_section != NULL) && lv_obj_is_valid(s_wifi_list_section);
    list_valid = (s_wifi_list != NULL) && lv_obj_is_valid(s_wifi_list);

    if (wifi_on) {
        if (info_valid) {
            lv_obj_move_to_index(s_wifi_info, lv_obj_get_index(sw) + 2);
            lv_obj_clear_flag(s_wifi_info, LV_OBJ_FLAG_HIDDEN);
        }
        if (section_valid) {
            if (info_valid) {
                lv_obj_move_to_index(s_wifi_list_section, lv_obj_get_index(s_wifi_info) + 1);
            }
            lv_obj_clear_flag(s_wifi_list_section, LV_OBJ_FLAG_HIDDEN);
        }

        connected = im_setting_ui_net_wifi_get_connected();
        if (connected) {
            IM_LOGI("wifi is already connected");
            return;
        }
        if (section_valid) {
            im_setting_ui_net_create_refresh_spinner(s_wifi_list_section);
        }
        lv_obj_mark_layout_as_dirty(lv_obj_get_parent(sw));

        im_setting_ui_net_wifi_send_simple_cmd(IM_SETTING_WIFI_SER_CMD_ENABLE);
    } else {
        if (info_valid) {
            jz_lv_apply_style_by_name(s_wifi_info, "FLAG_HIDDEN_STYLE",
                                      s_setting_net_style_d,
                                      JZ_LV_ARRAY_SIZE(s_setting_net_style_d));
        }
        if (section_valid) {
            jz_lv_apply_style_by_name(s_wifi_list_section, "FLAG_HIDDEN_STYLE",
                                      s_setting_net_style_d,
                                      JZ_LV_ARRAY_SIZE(s_setting_net_style_d));
        }
        if ((s_wifi_connected != NULL) && lv_obj_is_valid(s_wifi_connected)) {
            jz_lv_apply_style_by_name(s_wifi_connected, "FLAG_HIDDEN_STYLE",
                                      s_setting_net_style_d,
                                      JZ_LV_ARRAY_SIZE(s_setting_net_style_d));
        }
        if (list_valid) {
            lv_obj_clean(s_wifi_list);
        }
        if ((s_refresh_spinner_obj != NULL) && lv_obj_is_valid(s_refresh_spinner_obj)) {
            lv_obj_del(s_refresh_spinner_obj);
            s_refresh_spinner_obj = NULL;
        }
        lv_obj_mark_layout_as_dirty(lv_obj_get_parent(sw));

        memset(s_ssid_buf, 0, sizeof(s_ssid_buf));

        im_setting_ui_net_wifi_send_simple_cmd(IM_SETTING_WIFI_SER_CMD_DISABLE);
    }
}

/*
 * Set when a scan has been requested for the page that is currently built, so a
 * second click on the Network row does not start a second scan.
 */
static bool s_net_scan_requested = false;

void im_setting_ui_net_page_enter(void)
{
    if (s_net_scan_requested || !im_setting_wifi_enabled() || !im_setting_wifi_ready()) {
        return;
    }
#if !UI_LANDSCAPE_PANEL_UI
    im_setting_wifi_link_info_t link_info;
    if (im_setting_wifi_get_link_info(&link_info) != 0 || link_info.connected) {
        return;
    }
#endif

    s_net_scan_requested = true;
    im_setting_ui_net_start_scan();
}

static lv_obj_t *im_setting_ui_net_create_wifi(void)
{
    lv_obj_t *page;
    lv_obj_t *refresh_label;

    page = im_setting_ui_get_page(UI_SETTING_PAGE_NET);
    if (page == NULL) {
        IM_LOGE("get net subpage failed");
        return NULL;
    }

    s_wifi_info = jz_lv_menu_cont_create(page, NULL, UI_SETTING_WIFI_INFO,
                                         JZ_LV_CONT_VARIANT_1, NULL, NULL);
    if (s_wifi_info == NULL) {
        IM_LOGE("create wifi info row failed");
        return NULL;
    }
    jz_lv_apply_style_by_name(s_wifi_info, "FLAG_HIDDEN_STYLE", s_setting_net_style_d,
                              JZ_LV_ARRAY_SIZE(s_setting_net_style_d));

    s_refresh_btn = lv_btn_create(s_wifi_info);
    if (s_refresh_btn == NULL) {
        IM_LOGE("create wifi refresh button failed");
        return NULL;
    }
    jz_lv_apply_style_by_name(s_refresh_btn, "REFRESH_BTN", s_setting_net_style_d,
                              JZ_LV_ARRAY_SIZE(s_setting_net_style_d));
    /* Hit-testing extends past the visible circle: 32 + 2 * 6 = 44 px target. */
    lv_obj_set_ext_click_area(s_refresh_btn, 6);
    lv_obj_add_event_cb(s_refresh_btn, im_setting_ui_net_refresh_btn_event_cb, LV_EVENT_CLICKED, NULL);

    refresh_label = lv_label_create(s_refresh_btn);
    if (refresh_label == NULL) {
        IM_LOGE("create wifi refresh label failed");
        return NULL;
    }
    jz_lv_apply_style_by_name(refresh_label, "REFRESH_LABEL", s_setting_net_style_d,
                              JZ_LV_ARRAY_SIZE(s_setting_net_style_d));

    s_wifi_list_section = lv_menu_section_create(page);
    if (s_wifi_list_section == NULL) {
        IM_LOGE("create wifi list section failed");
        return NULL;
    }
    jz_lv_apply_style_by_name(s_wifi_list_section, "ETH_WIFI_INFO_LIST_SECTION",
                              s_setting_net_style_d,
                              JZ_LV_ARRAY_SIZE(s_setting_net_style_d));
    jz_lv_apply_style_by_name(s_wifi_list_section, "FLAG_HIDDEN_STYLE",
                              s_setting_net_style_d,
                              JZ_LV_ARRAY_SIZE(s_setting_net_style_d));

    s_wifi_list = lv_list_create(s_wifi_list_section);
    if (s_wifi_list == NULL) {
        IM_LOGE("create wifi list failed");
        return NULL;
    }
    jz_lv_apply_style_by_name(s_wifi_list, "WIFI_LIST", s_setting_net_style_d,
                              JZ_LV_ARRAY_SIZE(s_setting_net_style_d));

    return page;
}

static lv_obj_t *im_setting_ui_net_create_ethernet(lv_obj_t *parent)
{
    lv_obj_t *ethernet_page;
    lv_obj_t *ethernet_row;
    lv_obj_t *separator;
    lv_obj_t *ethernet_list_section;
    size_t key_cnt;

    if (parent == NULL) {
        return NULL;
    }

    ethernet_page = lv_menu_page_create(parent, NULL);
    if (ethernet_page == NULL) {
        IM_LOGE("create ethernet page failed");
        return NULL;
    }
    jz_lv_apply_style_by_name(ethernet_page, "ETH_WIFI_INFO_PAGE", s_setting_net_style_d,
                              JZ_LV_ARRAY_SIZE(s_setting_net_style_d));

    ethernet_row = jz_lv_menu_cont_create(ethernet_page, NULL, UI_SETTING_ETHERNET_SETTING,
                                          JZ_LV_CONT_VARIANT_1, NULL, NULL);
    if (ethernet_row == NULL) {
        IM_LOGE("create ethernet row failed");
        return NULL;
    }

    separator = lv_menu_separator_create(ethernet_page);
    if (separator == NULL) {
        IM_LOGE("create ethernet separator failed");
        return NULL;
    }
    jz_lv_apply_style_by_name(separator, "ETH_WIFI_INFO_SEPRATOR", s_setting_net_style_d,
                              JZ_LV_ARRAY_SIZE(s_setting_net_style_d));

    ethernet_list_section = lv_menu_section_create(ethernet_page);
    if (ethernet_list_section == NULL) {
        IM_LOGE("create ethernet list section failed");
        return NULL;
    }
    jz_lv_apply_style_by_name(ethernet_list_section, "ETH_WIFI_INFO_LIST_SECTION",
                              s_setting_net_style_d,
                              JZ_LV_ARRAY_SIZE(s_setting_net_style_d));

    key_cnt = JZ_LV_ARRAY_SIZE(s_ethernet_list_keys);
    jz_lv_kvpair_list_create(ethernet_list_section, (int)key_cnt, s_ethernet_list_keys,
                             s_ethernet_list_values, NULL);

    return ethernet_page;
}

static lv_obj_t *im_setting_ui_net_create_wifi_info(lv_obj_t *parent)
{
    lv_obj_t *wifi_info_row;
    lv_obj_t *separator;
    lv_obj_t *wifi_info_list_section;
    size_t key_cnt;

    if (parent == NULL) {
        return NULL;
    }

    s_wifi_info_page = lv_menu_page_create(parent, NULL);
    if (s_wifi_info_page == NULL) {
        IM_LOGE("create wifi info page failed");
        return NULL;
    }
    jz_lv_apply_style_by_name(s_wifi_info_page, "ETH_WIFI_INFO_PAGE",
                              s_setting_net_style_d,
                              JZ_LV_ARRAY_SIZE(s_setting_net_style_d));

    wifi_info_row = jz_lv_menu_cont_create(s_wifi_info_page, NULL, "WIFI",
                                           JZ_LV_CONT_VARIANT_1, NULL, NULL);
    if (wifi_info_row == NULL) {
        IM_LOGE("create wifi info row failed");
        return NULL;
    }

    separator = lv_menu_separator_create(s_wifi_info_page);
    if (separator == NULL) {
        IM_LOGE("create wifi info separator failed");
        return NULL;
    }
    jz_lv_apply_style_by_name(separator, "ETH_WIFI_INFO_SEPRATOR", s_setting_net_style_d,
                              JZ_LV_ARRAY_SIZE(s_setting_net_style_d));

    wifi_info_list_section = lv_menu_section_create(s_wifi_info_page);
    if (wifi_info_list_section == NULL) {
        IM_LOGE("create wifi info list section failed");
        return NULL;
    }
    jz_lv_apply_style_by_name(wifi_info_list_section, "ETH_WIFI_INFO_LIST_SECTION",
                              s_setting_net_style_d,
                              JZ_LV_ARRAY_SIZE(s_setting_net_style_d));

    key_cnt = JZ_LV_ARRAY_SIZE(s_wifi_info_list_keys);
    jz_lv_kvpair_list_create(wifi_info_list_section, (int)key_cnt, s_wifi_info_list_keys,
                             s_wifi_info_list_values, NULL);

    return s_wifi_info_page;
}

static void im_setting_ui_net_refresh_spinner_deleted(lv_event_t *e)
{
    (void)e;
    s_refresh_spinner_obj = NULL;
}

static lv_obj_t *im_setting_ui_net_create_refresh_spinner(lv_obj_t *parent)
{
    lv_obj_t *refresh_spinner;

    if (parent == NULL) {
        return NULL;
    }

    s_refresh_spinner_obj = lv_obj_create(parent);
    if (s_refresh_spinner_obj == NULL) {
        IM_LOGE("create refresh spinner container failed");
        return NULL;
    }
    lv_obj_add_event_cb(s_refresh_spinner_obj, im_setting_ui_net_refresh_spinner_deleted,
                        LV_EVENT_DELETE, NULL);
    jz_lv_apply_style_by_name(s_refresh_spinner_obj, "REFRESH_SPINNER_SECTION",
                              s_setting_net_style_d,
                              JZ_LV_ARRAY_SIZE(s_setting_net_style_d));

    refresh_spinner = lv_spinner_create(s_refresh_spinner_obj, UI_SETTING_NET_SPINNER_PERIOD_MS,
                                        UI_SETTING_NET_SPINNER_ARC_DEG);
    if (refresh_spinner == NULL) {
        IM_LOGE("create refresh spinner failed");
        return NULL;
    }
    jz_lv_apply_style_by_name(refresh_spinner, "REFRESH_SPINNER", s_setting_net_style_d,
                              JZ_LV_ARRAY_SIZE(s_setting_net_style_d));
#if UI_LANDSCAPE_PANEL_UI
    im_setting_ui_apply_theme(s_refresh_spinner_obj);
#endif

    return parent;
}

static void im_setting_ui_net_wifi_apply_enabled_layout(const char *active_ssid)
{
    lv_obj_t *ssid_label;
    bool connected;
    bool bar_valid;

    if ((s_wifi_info != NULL) && lv_obj_is_valid(s_wifi_info)) {
        lv_obj_clear_flag(s_wifi_info, LV_OBJ_FLAG_HIDDEN);
    }
    if ((s_wifi_list_section != NULL) && lv_obj_is_valid(s_wifi_list_section)) {
        lv_obj_clear_flag(s_wifi_list_section, LV_OBJ_FLAG_HIDDEN);
    }

    /* This row doubles as the "currently connected network" bar: it keeps the
     * original behaviour of only appearing once a link is up. */
    connected = im_setting_ui_net_wifi_get_connected();
    bar_valid = false;
    if (s_wifi_connected != NULL) {
        bar_valid = lv_obj_is_valid(s_wifi_connected);
    }

    if (connected && (active_ssid != NULL) && (active_ssid[0] != '\0') && bar_valid) {
        IM_LOGI("page jump wifi ssid: %s", active_ssid);
        lv_obj_clear_flag(s_wifi_connected, LV_OBJ_FLAG_HIDDEN);
        ssid_label = lv_obj_get_child(s_wifi_connected, 0);
        if (ssid_label != NULL) {
            lv_label_set_text(ssid_label, active_ssid);
        }
    } else if (bar_valid) {
        lv_obj_add_flag(s_wifi_connected, LV_OBJ_FLAG_HIDDEN);
    }
}

lv_obj_t *im_setting_ui_create_net(lv_obj_t *parent)
{
    lv_obj_t *ethernet_page;
    lv_obj_t *subpage;
    lv_obj_t *section;
    lv_obj_t *ethernet_cont;
    lv_obj_t *wifi_switch;
    lv_obj_t *wifi_page;
    char active_ssid[IM_NET_WIFI_SSID_MAX_LEN] = {0};
    bool wifi_enabled;

    if (parent == NULL) {
        return NULL;
    }

    ethernet_page = im_setting_ui_net_create_ethernet(parent);
    if (ethernet_page == NULL) {
        return NULL;
    }

    s_wifi_info_page = im_setting_ui_net_create_wifi_info(parent);
    if (s_wifi_info_page == NULL) {
        return NULL;
    }

    /* Registers the UI handler and makes the Wi-Fi module subscribe to the
     * service. Idempotent: rebuilding the page does not register twice. */
    im_setting_ui_net_init();

    /* One scan per page build, triggered by the settings menu's Network row. */
    s_net_scan_requested = false;

    subpage = im_setting_ui_create_subpage(parent, UI_SETTING_PAGE_NET, UI_SETTING_NET_SETTING);
    if (subpage == NULL) {
        IM_LOGE("create net setting subpage failed");
        return NULL;
    }

    section = lv_obj_get_child(subpage, 2);
    if (section == NULL) {
        IM_LOGE("get net setting section failed");
        return NULL;
    }

    ethernet_cont = jz_lv_menu_cont_create(section, LV_SYMBOL_RIGHT, UI_SETTING_ETHERNET,
                                           JZ_LV_CONT_VARIANT_2, NULL, NULL);
    if (ethernet_cont == NULL) {
        IM_LOGE("create ethernet setting row failed");
        return NULL;
    }
    jz_lv_apply_style_by_name(ethernet_cont, "DISABLE_STYLE", s_setting_net_style_d,
                              JZ_LV_ARRAY_SIZE(s_setting_net_style_d));
    lv_menu_set_load_page_event(parent, ethernet_cont, ethernet_page);
    lv_obj_add_state(ethernet_cont, LV_STATE_DISABLED);

    /* Everything the page shows about Wi-Fi comes from the module: no password
     * and no service header is reachable from here. */
    wifi_enabled = im_setting_wifi_enabled();
    im_setting_wifi_get_link_ssid(active_ssid, sizeof(active_ssid));

    IM_LOGI("wifi enable: %d, connected: %d", (int)wifi_enabled,
            (int)im_setting_ui_net_wifi_get_connected());

    if (active_ssid[0] != '\0') {
        IM_LOGI("active wifi ssid: %s, len: %d", active_ssid, (int)strlen(active_ssid));
    }

    wifi_switch = jz_lv_menu_switch_create(section, NULL, "WIFI", wifi_enabled,
                                           im_setting_ui_net_wifi_switch_event_cb, NULL);
    if (wifi_switch == NULL) {
        IM_LOGE("create wifi switch failed");
        return NULL;
    }

    /* Whether Wi-Fi can be used is a driver query through the module; the page
     * never assumes the driver is ready just because the device was configured
     * in. */
    if (!im_setting_wifi_ready()) {
        IM_LOGI("wifi driver is not ready");
        jz_lv_apply_style_by_name(wifi_switch, "DISABLE_STYLE", s_setting_net_style_d,
                                  JZ_LV_ARRAY_SIZE(s_setting_net_style_d));
        lv_obj_add_state(wifi_switch, LV_STATE_DISABLED);
    }

    s_wifi_connected = jz_lv_menu_cont_create(section, LV_SYMBOL_RIGHT, "",
                                              JZ_LV_CONT_VARIANT_2, NULL, NULL);
    if (s_wifi_connected == NULL) {
        IM_LOGE("create wifi connected row failed");
        return NULL;
    }
    jz_lv_apply_style_by_name(s_wifi_connected, "FLAG_HIDDEN_STYLE", s_setting_net_style_d,
                              JZ_LV_ARRAY_SIZE(s_setting_net_style_d));
    lv_menu_set_load_page_event(parent, s_wifi_connected, s_wifi_info_page);

    wifi_page = im_setting_ui_net_create_wifi();
    if (wifi_page == NULL) {
        return NULL;
    }

    if (wifi_enabled) {
        im_setting_ui_net_wifi_apply_enabled_layout((active_ssid[0] != '\0') ? active_ssid : NULL);
    }

    return im_setting_ui_get_page(UI_SETTING_PAGE_NET);
}

static void im_setting_ui_net_create_wifi_list(const char *ssid, const char *active_ssid)
{
    lv_obj_t *btn;
    bool list_valid;
    bool is_pending = false;
    bool is_active = false;

    if (!im_setting_ui_is_ready()) {
        IM_LOGE("net page is not created");
        return;
    }

    lv_port_lvgl_mutex_lock();

    if (ssid == NULL) {
        IM_LOGE("create wifi list: ssid is null");
        lv_port_lvgl_mutex_unlock();
        return;
    }

    list_valid = false;
    if (s_wifi_list != NULL) {
        list_valid = lv_obj_is_valid(s_wifi_list);
    }
    if (!list_valid) {
        IM_LOGE("wifi list is invalid");
        lv_port_lvgl_mutex_unlock();
        return;
    }

    /* The connected WiFi is not listed in the WiFi list. */
    if (s_ssid_buf[0] != '\0') {
        is_pending = (strcmp(s_ssid_buf, ssid) == 0);
    }
    if ((active_ssid != NULL) && (active_ssid[0] != '\0')) {
        is_active = (strcmp(active_ssid, ssid) == 0);
    }
    if (is_pending || is_active) {
        lv_port_lvgl_mutex_unlock();
        return;
    }

    btn = lv_list_add_btn(s_wifi_list, NULL, ssid);
    if (btn == NULL) {
        IM_LOGE("add wifi list button failed");
    } else {
        lv_obj_add_event_cb(btn, im_setting_ui_net_wifi_name_click_cb, LV_EVENT_CLICKED, NULL);
#if UI_LANDSCAPE_PANEL_UI
        im_setting_ui_apply_theme(btn);
#endif
    }

    lv_port_lvgl_mutex_unlock();
}

static void im_setting_ui_net_clear_wifi_list(void)
{
    bool list_valid;

    if (!im_setting_ui_is_ready()) {
        IM_LOGE("net page is not created");
        return;
    }

    lv_port_lvgl_mutex_lock();
    list_valid = (s_wifi_list != NULL) && lv_obj_is_valid(s_wifi_list);
    if (list_valid) {
        IM_LOGI("clean wifi list");
        lv_obj_clean(s_wifi_list);
    } else {
        IM_LOGE("wifi list is null");
    }
    lv_port_lvgl_mutex_unlock();
}

static void im_setting_ui_net_clear_refresh_spinner_body(void)
{
    bool spinner_valid;
    bool btn_valid;

    if (!im_setting_ui_is_ready()) {
        IM_LOGE("net page is not created");
        return;
    }

    spinner_valid = (s_refresh_spinner_obj != NULL) && lv_obj_is_valid(s_refresh_spinner_obj);
    if (spinner_valid) {
        IM_LOGI("delete refresh spinner");
        lv_obj_del(s_refresh_spinner_obj);
        s_refresh_spinner_obj = NULL;
    }

    btn_valid = (s_refresh_btn != NULL) && lv_obj_is_valid(s_refresh_btn);
    if (btn_valid) {
        IM_LOGI("set refresh button style");
        lv_obj_set_style_bg_opa(s_refresh_btn, LV_OPA_TRANSP, LV_PART_MAIN);
        lv_obj_clear_state(s_refresh_btn, LV_STATE_DISABLED);
    } else {
        IM_LOGE("refresh button is null");
    }
}

/* For the HMI thread, which is not inside the LVGL lock. */
static void im_setting_ui_net_clear_refresh_spinner(void)
{
    lv_port_lvgl_mutex_lock();
    im_setting_ui_net_clear_refresh_spinner_body();
    lv_port_lvgl_mutex_unlock();
    IM_LOGI("clear refresh spinner finished");
}

static void im_setting_ui_net_clear_connect_bar(void)
{
    if (!im_setting_ui_is_ready()) {
        IM_LOGE("net page is not created");
        return;
    }

    lv_port_lvgl_mutex_lock();
    if ((s_wifi_connected != NULL) && lv_obj_is_valid(s_wifi_connected)) {
        lv_obj_add_flag(s_wifi_connected, LV_OBJ_FLAG_HIDDEN);
    }
    lv_port_lvgl_mutex_unlock();
}

static void im_setting_ui_net_update_wifi_status(bool success, const char *connected_ssid,
                                              im_setting_wifi_error_t error)
{
    lv_obj_t *btn_cont;
    lv_obj_t *box;
    lv_obj_t *box_parent;
    lv_obj_t *child;
    lv_obj_t *label;
    uint32_t cnt;
    uint32_t i;
    bool ok_btn_valid;
    bool label_valid;
    bool is_label;
    bool is_btn;
    bool child_valid;
    bool is_keyboard;
    bool list_valid;
    bool box_valid;

    if (connected_ssid == NULL) {
        connected_ssid = "";
    }

    if (!im_setting_ui_is_ready()) {
        IM_LOGE("net page is not created");
        return;
    }

    lv_port_lvgl_mutex_lock();
    if (success) {
        IM_LOGI("wifi connect successful");
        ok_btn_valid = (s_ok_btn != NULL) && lv_obj_is_valid(s_ok_btn);
        if (ok_btn_valid) {
            btn_cont = lv_obj_get_parent(s_ok_btn);
            box = lv_obj_get_parent(btn_cont);
            box_parent = lv_obj_get_parent(box);
            while ((box_parent != NULL) && (box_parent != lv_layer_top())) {
                box = box_parent;
                box_parent = lv_obj_get_parent(box);
            }

            cnt = lv_obj_get_child_cnt(lv_layer_top());
            for (i = 0; i < cnt; i++) {
                child = lv_obj_get_child(lv_layer_top(), i);
                if (child != NULL) {
                    child_valid = lv_obj_is_valid(child);
                    is_keyboard = lv_obj_check_type(child, &lv_keyboard_class);
                    if (child_valid && is_keyboard) {
                        /* The keyboard owns the pinyin IME; a raw lv_obj_del() leaves
                         * the candidate panel behind on the top layer. */
                        jz_lv_keyboard_destroy(child);
                    }
                }
            }
            box_valid = lv_obj_is_valid(box);
            if (box_valid) {
                lv_obj_del(box);
            }
        }

        /* Reset the global pointers. */
        if (s_ok_btn != NULL) {
            s_ok_btn = NULL;
        }
        if (s_wifi_label != NULL) {
            s_wifi_label = NULL;
        }

        IM_LOGI("delete connected wifi list item");
        list_valid = false;
        if (s_wifi_list != NULL) {
            list_valid = lv_obj_is_valid(s_wifi_list);
        }
        if (list_valid && (s_ssid_buf[0] != '\0')) {
            cnt = lv_obj_get_child_cnt(s_wifi_list);
            for (i = 0; i < cnt; i++) {
                lv_obj_t *list_item = lv_obj_get_child(s_wifi_list, i);
                const char *item_ssid;

                if (list_item == NULL || !lv_obj_is_valid(list_item)) {
                    continue;
                }
                label = lv_obj_get_child(list_item, 0);
                if (label == NULL || !lv_obj_is_valid(label) ||
                    !lv_obj_check_type(label, &lv_label_class)) {
                    continue;
                }

                item_ssid = lv_label_get_text(label);
                if (item_ssid != NULL && strcmp(item_ssid, s_ssid_buf) == 0) {
                    lv_obj_del(list_item);
                    break;
                }
            }
        }
        IM_LOGI("set wifi connect list");
        if ((s_wifi_connected != NULL) && lv_obj_is_valid(s_wifi_connected)) {
            IM_LOGI("wifi connected is not null, ssid len: %d",
                    (int)strlen(connected_ssid));
            lv_obj_clear_flag(s_wifi_connected, LV_OBJ_FLAG_HIDDEN);
            if (connected_ssid[0] != '\0') {
                label = lv_obj_get_child(s_wifi_connected, 0);
                if (label != NULL) {
                    lv_label_set_text(label, connected_ssid);
                }
            }
        }

        memset(s_ssid_buf, 0, sizeof(s_ssid_buf));

        IM_LOGI("wifi ssid: %s", connected_ssid);
    } else {
        IM_LOGI("wifi connect failed: %d", (int)error);
        /* Connection failed: notify the user and re-enable the button. */
        label_valid = false;
        if (s_wifi_label != NULL) {
            label_valid = lv_obj_is_valid(s_wifi_label);
            is_label = lv_obj_check_type(s_wifi_label, &lv_label_class);
            if (label_valid && is_label) {
                lv_label_set_text(s_wifi_label, UI_SETTING_WIFI_CONNECT_FAILED);
            }
        }

        ok_btn_valid = false;
        if (s_ok_btn != NULL) {
            ok_btn_valid = lv_obj_is_valid(s_ok_btn);
            is_btn = lv_obj_check_type(s_ok_btn, &lv_btn_class);
            if (ok_btn_valid && is_btn) {
                lv_obj_clear_state(s_ok_btn, LV_STATE_DISABLED);
            }
        }
        if ((s_refresh_btn != NULL) && lv_obj_is_valid(s_refresh_btn)) {
            lv_obj_clear_state(s_refresh_btn, LV_STATE_DISABLED);
        }
        if ((s_refresh_spinner_obj != NULL) && lv_obj_is_valid(s_refresh_spinner_obj)) {
            lv_obj_del(s_refresh_spinner_obj);
            s_refresh_spinner_obj = NULL;
        }

        if ((s_wifi_connected != NULL) && lv_obj_is_valid(s_wifi_connected)) {
            lv_obj_add_flag(s_wifi_connected, LV_OBJ_FLAG_HIDDEN);
        }
    }
    lv_port_lvgl_mutex_unlock();
}

/* WiFi UI message handling and registration. */
void im_setting_ui_net_msg_handler(const im_hmi_msg_t *msg)
{
    if (msg == NULL) {
        return;
    }

    switch (msg->cmd) {
    case IM_SETTING_WIFI_UI_CMD_SWITCHING_NETWORK:
        im_setting_ui_net_clear_connect_bar();
        lv_port_lvgl_mutex_lock();
#if UI_LANDSCAPE_PANEL_UI
        if (s_wifi_summary != NULL) {
            lv_label_set_text(s_wifi_summary, UI_SETTING_WIFI_SWITCHING);
        }
#endif
        im_status_bar_update_net_status();
        lv_port_lvgl_mutex_unlock();
        break;

    case IM_SETTING_WIFI_UI_CMD_DISCONNECTED:
    {
        im_setting_wifi_link_info_t link_info;
        int ret;

        im_setting_ui_net_clear_connect_bar();

        ret = im_setting_wifi_get_link_info(&link_info);
        if ((ret == 0) && !link_info.connected) {
            im_setting_ui_net_clear_wifi_list();
            im_setting_ui_net_clear_refresh_spinner();
        }

        lv_port_lvgl_mutex_lock();
#if UI_LANDSCAPE_PANEL_UI
        im_setting_ui_net_refresh_summary();
#endif
        im_status_bar_update_net_status();
        lv_port_lvgl_mutex_unlock();
        break;
    }

    case IM_SETTING_WIFI_UI_CMD_SCAN_DONE:
    {
        const im_setting_wifi_msg_t *payload;
        const im_setting_wifi_ap_t *aps;
        char active_ssid[IM_NET_WIFI_SSID_MAX_LEN] = {0};
        uint16_t count = 0;
        uint16_t ap_count;
        uint16_t i;
        int ret;

        payload = (const im_setting_wifi_msg_t *)msg->data;
        if ((payload == NULL) || (msg->len < sizeof(*payload))) {
            IM_LOGE("wifi scan payload invalid");
            break;
        }

        ret = im_setting_wifi_get_scan_results(s_scan_results,
                                           IM_SETTING_WIFI_MAX_SCAN_RESULTS, &count);
        if (ret != 0) {
            IM_LOGE("get wifi scan results failed: %d", ret);
            break;
        }
        aps = s_scan_results;
        ap_count = count;

        ret = im_setting_wifi_get_link_ssid(active_ssid, sizeof(active_ssid));
        if (ret != 0) {
            IM_LOGD("get wifi link ssid failed: %d", ret);
        }

        im_setting_ui_net_clear_wifi_list();
        im_setting_ui_net_clear_refresh_spinner();
#if UI_LANDSCAPE_PANEL_UI
        lv_port_lvgl_mutex_lock();
        im_setting_ui_net_refresh_summary();
        lv_port_lvgl_mutex_unlock();
#endif
        for (i = 0; i < ap_count; i++) {
            im_setting_ui_net_create_wifi_list(aps[i].ssid, active_ssid);
        }
        break;
    }

    case IM_SETTING_WIFI_UI_CMD_CONNECT_DONE:
    {
        const im_setting_wifi_msg_t *payload;
        char ssid[IM_NET_WIFI_SSID_MAX_LEN] = {0};
        bool success;
        im_setting_wifi_error_t error;

        payload = (const im_setting_wifi_msg_t *)msg->data;
        if ((payload == NULL) || (msg->len < sizeof(*payload))) {
            IM_LOGE("wifi connect payload invalid");
            break;
        }

        success = payload->success;
        error = payload->error;
        strncpy(ssid, payload->ssid, sizeof(ssid) - 1);

        IM_LOGI("connect result: %d, err: %d", (int)success, (int)error);
        im_setting_ui_net_update_wifi_status(success, ssid, error);

        lv_port_lvgl_mutex_lock();
#if UI_LANDSCAPE_PANEL_UI
        im_setting_ui_net_refresh_summary();
#endif
        im_status_bar_update_net_status();
        lv_port_lvgl_mutex_unlock();
        break;
    }

    default:
        IM_LOGW("no handler for wifi ui cmd: %d", (int)msg->cmd);
        break;
    }
}

static void im_setting_ui_net_register_ui_handler(void)
{
    int ret;

    ret = im_hmi_register_ui_handler(IM_HMI_TYPE_WIFI, im_setting_ui_net_msg_handler,
                                     "im_setting_ui_net");
    if (ret != 0) {
        IM_LOGE("register wifi ui handler failed: %d", ret);
    }
}

void im_setting_ui_net_init(void)
{
    im_setting_ui_net_register_ui_handler();
    im_setting_wifi_init();
}
