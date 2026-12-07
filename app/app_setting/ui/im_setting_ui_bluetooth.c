/**
 * @file im_setting_ui_bluetooth.c
 * @brief BLE provisioning settings page.
 *
 * Classic Bluetooth (A2DP speaker) has its own application now, so this page
 * only carries the BLE provisioning switch:
 *
 *   - BLE provisioning  -> im_ble_peripheral_start/stop()
 *
 * Classic Bluetooth has its own home-page application.
 */

#include "im_setting_ui_bluetooth.h"

#include "hmi_service.h"
#include "im_log.h"
#include "lv_port_lvgl_mutex.h"
#include "im_setting_ui.h"
#include "im_status_bar.h"

#if defined(CONFIG_APPLICATION_SERVICES_BLE)
#include "im_ble.h"
#include "im_setting_ble.h"
#endif

#if defined(CONFIG_APPLICATION_SERVICES_BLE)
static lv_obj_t *s_ble_switch;
static lv_obj_t *s_ble_uuid_info;

static void im_ui_ble_send_enable_msg(bool enabled)
{
    im_hmi_msg_t msg = {0};
    bool sent;

    msg.msg_type = IM_HMI_TYPE_BLE;
    msg.cmd = enabled ? IM_SETTING_BLE_SER_CMD_ENABLE : IM_SETTING_BLE_SER_CMD_DISABLE;

    sent = im_send_msg_to_service(msg);
    if (!sent) {
        IM_LOGW("send ble enable command failed");
    }
}

static void im_ui_ble_switch_event(lv_event_t *e)
{
    lv_obj_t *sw = lv_event_get_target(e);
    bool enabled = lv_obj_has_state(sw, LV_STATE_CHECKED);

    im_ui_ble_send_enable_msg(enabled);
}

static void im_ui_ble_msg_handler(const im_hmi_msg_t *msg)
{
    const im_setting_ble_state_t *state;

    if (msg == NULL) {
        return;
    }

    if (msg->cmd != IM_SETTING_BLE_UI_CMD_STATE_CHANGED) {
        return;
    }

    state = (const im_setting_ble_state_t *)msg->data;

    lv_port_lvgl_mutex_lock();
    im_status_bar_update_net_status();

    if ((s_ble_switch == NULL) || !lv_obj_is_valid(s_ble_switch)) {
        lv_port_lvgl_mutex_unlock();
        return;
    }

    if (state == NULL) {
        IM_LOGE("ble state is null");
        lv_port_lvgl_mutex_unlock();
        return;
    }

    if (state->enabled) {
        lv_obj_add_state(s_ble_switch, LV_STATE_CHECKED);
    } else {
        lv_obj_clear_state(s_ble_switch, LV_STATE_CHECKED);
    }

    if ((s_ble_uuid_info != NULL) && lv_obj_is_valid(s_ble_uuid_info)) {
        if (state->enabled) {
            lv_obj_clear_flag(s_ble_uuid_info, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(s_ble_uuid_info, LV_OBJ_FLAG_HIDDEN);
        }
    }

    if (state->result < 0) {
        IM_LOGE("ble switch failed: %d", (int)state->result);
    }

    lv_port_lvgl_mutex_unlock();
}
#endif /* CONFIG_APPLICATION_SERVICES_BLE */

void im_setting_ui_bluetooth_init(void)
{
#if defined(CONFIG_APPLICATION_SERVICES_BLE)
    if (im_hmi_register_ui_handler(IM_HMI_TYPE_BLE, im_ui_ble_msg_handler,
                                   "im_setting_ui_ble") != 0) {
        IM_LOGE("register ble ui handler failed");
    }

    im_setting_ble_init();
#endif
}

lv_obj_t *im_setting_ui_create_bluetooth(lv_obj_t *parent)
{
    lv_obj_t *page;
    lv_obj_t *section;

    if (parent == NULL) {
        return NULL;
    }

    /* Registers the UI handlers and lets each module take over its switch
     * policy. Idempotent: rebuilding the page does not register twice. */
    im_setting_ui_bluetooth_init();

    page = im_setting_ui_create_subpage(parent, UI_SETTING_PAGE_BLUETOOTH,
                                     UI_SETTING_BLUETOOTH_TITLE);
    if (page == NULL) {
        IM_LOGE("create bluetooth setting subpage failed");
        return NULL;
    }

    section = lv_obj_get_child(page, 2);
    if (section == NULL) {
        IM_LOGE("get bluetooth setting section failed");
        return page;
    }

#if defined(CONFIG_APPLICATION_SERVICES_BLE)
    {
        bool enabled = (im_ble_state_get() == IM_BLE_STATE_ENABLED);
        lv_obj_t *uuid_label;

        s_ble_switch = jz_lv_menu_switch_create(section, NULL,
                                                UI_SETTING_BLE_PERIPHERAL, enabled,
                                                im_ui_ble_switch_event, NULL);

        s_ble_uuid_info = jz_lv_menu_cont_create(section, NULL,
                                                 UI_SETTING_BLE_SERVICE_UUID "\n"
                                                 IM_BLE_PROV_SERVICE_UUID,
                                                 JZ_LV_CONT_VARIANT_1, NULL, NULL);
        if (s_ble_uuid_info == NULL) {
            IM_LOGE("create ble uuid info failed");
            return page;
        }

        uuid_label = lv_obj_get_child(s_ble_uuid_info, 0);
        if (uuid_label == NULL) {
            IM_LOGE("get ble uuid label failed");
            return page;
        }

        lv_label_set_long_mode(uuid_label, LV_LABEL_LONG_WRAP);
        lv_obj_set_width(uuid_label, LV_PCT(100));

        if (!enabled) {
            lv_obj_add_flag(s_ble_uuid_info, LV_OBJ_FLAG_HIDDEN);
        }
    }
#endif

    return page;
}
