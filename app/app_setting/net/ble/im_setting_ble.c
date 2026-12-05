/**
 * @file im_setting_ble.c
 * @brief App-side BLE HMI glue: settings switch, state reports and status-bar refresh.
 *
 * The app-side BLE module: the switch policy for the settings page, plus the
 * status-bar refresh. See im_setting_ble.h for the responsibilities and the threading
 * rules.
 *
 * Carried over from the BLE service package's im_ble_service.c; the state
 * report, the service-side handler and the flasher write are here now -- they
 * used to live next to the capability layer, which no longer knows about the HMI
 * or about who wants the switch position remembered.
 */

#include "im_setting_ble.h"

#include "hmi_service.h"
#include "im_ble.h"
#include "im_log.h"
#include "im_net_ble_service.h"
#include "lv_port_lvgl_mutex.h"
/* For im_status_bar_update_net_status(), the one-shot refresh below. */
#include "im_status_bar.h"

/* The status bar is built well before BLE comes up, so the icon is painted OFF
 * and this is the only thing that flips it to the real state. 10 ms is one LVGL
 * tick of grace: enough for the timer to run on the first handler pass after the
 * launcher has finished starting the service, and it fires exactly once
 * (lv_timer_set_repeat_count(t, 1)). */
#define IM_SETTING_BLE_STATUS_BAR_DELAY_MS 10

static bool s_inited;

static void im_setting_ble_report_state(int result)
{
    im_hmi_msg_t msg = {0};
    im_setting_ble_state_t *state;
    bool sent;

    state = (im_setting_ble_state_t *)im_hmi_payload_alloc(sizeof(*state));
    if (state == NULL) {
        IM_LOGE("alloc ble state failed");
        return;
    }

    state->enabled = (im_ble_state_get() == IM_BLE_STATE_ENABLED);
    state->result = result;
    msg.msg_type = IM_HMI_TYPE_BLE;
    msg.cmd = IM_SETTING_BLE_UI_CMD_STATE_CHANGED;
    msg.data = state;
    msg.len = sizeof(*state);

    sent = im_send_message_to_ui(msg);
    if (!sent) {
        IM_LOGW("ble ui message queue full, state dropped");
    }
}

static void im_setting_ble_service_msg_handler(const im_hmi_msg_t *msg)
{
    bool enable;
    error_code_t ret;

    if (msg == NULL) {
        return;
    }

    switch (msg->cmd) {
    case IM_SETTING_BLE_SER_CMD_ENABLE:
        enable = true;
        break;

    case IM_SETTING_BLE_SER_CMD_DISABLE:
        enable = false;
        break;

    default:
        return;
    }

    /* The capability layer persists ble_enable itself. */
    ret = im_net_ble_set_enabled(enable);
    if (ret != IM_OK) {
        IM_LOGE("ble %s failed: %d", enable ? "enable" : "disable",
                (int)ret);
    }
    im_setting_ble_report_state((ret == IM_OK) ? 0 : -1);
}

static void im_setting_ble_status_bar_cb(lv_timer_t *timer)
{
    (void)timer;
    im_status_bar_update_net_status();
}

void im_setting_ble_init(void)
{
    lv_timer_t *timer;
    bool locked;
    error_code_t ret;

    if (s_inited) {
        return;
    }

    ret = im_net_ble_service_init();
    if (ret != IM_OK) {
        IM_LOGE("setting: ble service init failed ret=%d", (int)ret);
    }

    if (im_hmi_register_service_handler(IM_HMI_TYPE_BLE,
                                        im_setting_ble_service_msg_handler,
                                        "im_setting_ble") != 0) {
        IM_LOGE("register ble service handler failed");
        return;
    }

    /* Touching the LVGL timer list is only safe off the LVGL thread while its
     * mutex is held; a page rebuild already runs on the owning thread. */
    locked = false;
    if (!lv_port_lvgl_mutex_is_owner()) {
        lv_port_lvgl_mutex_lock();
        locked = true;
    }

    timer = lv_timer_create(im_setting_ble_status_bar_cb,
                            IM_SETTING_BLE_STATUS_BAR_DELAY_MS, NULL);
    if (timer != NULL) {
        lv_timer_set_repeat_count(timer, 1);
    } else {
        IM_LOGW("create ble status bar timer failed");
    }

    if (locked) {
        lv_port_lvgl_mutex_unlock();
    }

    s_inited = true;
}
