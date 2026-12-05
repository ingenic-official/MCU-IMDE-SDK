/**
 * @file hmi_example.c
 * @brief Demo of the HMI message service.
 *
 * Mirrors the old project's simplest two-way business (ui_setble.c +
 * ble_service.c): the user toggles a BLE switch on the UI, the service does
 * the work and reports the new state back.
 *   - UI -> service is a pure control message: cmd only, no payload;
 *   - service -> UI carries a small state struct; free_cb stays NULL, HMI
 *     copies it, so the struct may be a local;
 *   - each side registers one handler per msg_type; the handler runs on the
 *     HMI dispatcher thread and dispatches on cmd.
 */
#include <stdio.h>

#include <common/im_log.h>
#include <os/thread.h>

#include "hmi_example.h"
#include "hmi_service.h"

#define HMI_EXAMPLE_ROUNDS     4U
#define HMI_EXAMPLE_SETTLE_MS  200U

/* cmd values, named like the old project's BLE_SER_CMD_* / BLE_UI_CMD_*:
 * SER = messages sent to the service, UI = messages sent to the UI */
enum {
    EXAMPLE_SER_CMD_BLE_ENABLE = 0,   /* UI -> service: turn BLE on */
    EXAMPLE_SER_CMD_BLE_DISABLE,      /* UI -> service: turn BLE off */
    EXAMPLE_UI_CMD_BLE_STATE,         /* service -> UI: state changed */
};

/* BLE state reported to the UI, like jz_ble_ui_state_t in the old project */
typedef struct {
    uint8_t enabled;   /* new BLE state */
    int8_t result;     /* 0 = success, negative = failure */
} hmi_example_ble_state_t;

static volatile uint32_t s_service_rx_cmd;
static volatile uint32_t s_ui_rx_state;

/* ---------------- UI side ---------------- */

/* UI -> service: the user toggled the BLE switch.
 * Pure control message: cmd only, data stays NULL. */
static void hmi_example_ui_send_to_service(uint8_t enabled)
{
    im_hmi_msg_t msg = {0};

    msg.msg_type = IM_HMI_TYPE_BLE;               /* category: which handler */
    if (enabled != 0U) {
        msg.cmd = EXAMPLE_SER_CMD_BLE_ENABLE;     /* operation: what to do */
    } else {
        msg.cmd = EXAMPLE_SER_CMD_BLE_DISABLE;
    }

    im_send_msg_to_service(msg);
}

/* Receive side of the UI: runs in the UI dispatcher thread. */
static void hmi_example_ui_handler(const im_hmi_msg_t *msg)
{
    const hmi_example_ble_state_t *ble_state_payload;

    if (msg->cmd != EXAMPLE_UI_CMD_BLE_STATE) {
        return;
    }
    if (msg->data == NULL || msg->len < sizeof(*ble_state_payload)) {
        IM_LOGE("[hmi] ui: bad ble state payload");
        return;
    }

    s_ui_rx_state++;
    ble_state_payload = msg->data;    /* valid only inside the handler */
    IM_LOGI("[hmi] ui: ble state changed, enabled=%u result=%d",
            (unsigned)ble_state_payload->enabled, (int)ble_state_payload->result);
    /* a real UI updates the switch widget here */
}

/* ---------------- service side ---------------- */

/* Service -> UI: report the new BLE state.
 * free_cb stays NULL: HMI copies the payload, the local struct may go out of
 * scope as soon as the send call returns. */
static void hmi_example_service_send_state_to_ui(uint8_t enabled, int8_t result)
{
    im_hmi_msg_t msg = {0};
    hmi_example_ble_state_t ble_state_payload = {0};

    ble_state_payload.enabled = enabled;
    ble_state_payload.result = result;

    msg.msg_type = IM_HMI_TYPE_BLE;
    msg.cmd = EXAMPLE_UI_CMD_BLE_STATE;
    msg.data = &ble_state_payload;
    msg.len = sizeof(ble_state_payload);

    im_send_message_to_ui(msg);
}

/* Receive side of the service: runs in the service dispatcher thread,
 * does the work, then reports the new state towards the UI. */
static void hmi_example_service_handler(const im_hmi_msg_t *msg)
{
    uint8_t enabled;

    switch (msg->cmd) {
    case EXAMPLE_SER_CMD_BLE_ENABLE:
        s_service_rx_cmd++;
        enabled = 1U;
        IM_LOGI("[hmi] service: ble enable");
        /* a real service calls ble_peripheral_start() here */
        break;
    case EXAMPLE_SER_CMD_BLE_DISABLE:
        s_service_rx_cmd++;
        enabled = 0U;
        IM_LOGI("[hmi] service: ble disable");
        /* a real service calls ble_peripheral_stop() here */
        break;
    default:
        return;
    }

    hmi_example_service_send_state_to_ui(enabled, 0);
}

static void hmi_example_print_pool(void)
{
    im_hmi_pool_stat_t stat[IM_HMI_POOL_TIERS];
    int n;
    int i;

    n = im_hmi_payload_pool_stat(stat, IM_HMI_POOL_TIERS);
    for (i = 0; i < n; i++) {
        IM_LOGI("[hmi] pool %4uB count=%u used=%u peak=%u fail=%u",
                (unsigned)stat[i].block_size,
                (unsigned)stat[i].count,
                (unsigned)stat[i].used,
                (unsigned)stat[i].peak,
                (unsigned)stat[i].fail);
    }
}

int hmi_example_run(void)
{
    uint32_t i;
    int ret = 0;

    IM_LOGI("[hmi] example start");

    /*
     * im_hmi_service_init: creates the two message queues and starts the two
     * dispatcher threads that drain them:
     *   - "im_ui_update_thread":      consumes im_ui_msg_queue      (service -> UI)
     *   - "im_process_ui_msg_thread": consumes im_service_msg_queue (UI -> service)
     * Call this once at startup, before any send or register.
     */
    im_hmi_service_init();

    /*
     * Register the receive callbacks. A handler is never called by business
     * code: the dispatcher thread looks it up by msg_type after taking a
     * message off its queue, then calls it in the dispatcher's own context:
     *   - 1) hmi_example_ui_handler runs in "im_ui_update_thread"; it receives
     *     what im_send_message_to_ui() posted (here: the BLE state reply);
     * 
     *   - 2) hmi_example_service_handler runs in "im_process_ui_msg_thread"; it
     *     receives what im_send_msg_to_service() posted (here: the switch
     *     command), processes it and answers towards the UI.
     */
    if (im_hmi_register_ui_handler(IM_HMI_TYPE_BLE, hmi_example_ui_handler,
                                   "example-ui") != 0) {
        IM_LOGE("[hmi] register ui handler failed");
        return -1;
    }
    if (im_hmi_register_service_handler(IM_HMI_TYPE_BLE,
                                        hmi_example_service_handler,
                                        "example-svc") != 0) {
        IM_LOGE("[hmi] register service handler failed");
        return -1;
    }

    /* Simulate the user toggling the switch: on, off, on, off ... */
    for (i = 0; i < HMI_EXAMPLE_ROUNDS; i++) {
        hmi_example_ui_send_to_service((uint8_t)(i & 1U));
    }

    /* Let both dispatcher threads drain their queues. */
    os_msleep(HMI_EXAMPLE_SETTLE_MS);

    IM_LOGI("[hmi] received: service cmd=%u, ui state=%u (expected %u each)",
            (unsigned)s_service_rx_cmd, (unsigned)s_ui_rx_state,
            (unsigned)HMI_EXAMPLE_ROUNDS);

    if ((s_service_rx_cmd != HMI_EXAMPLE_ROUNDS) ||
        (s_ui_rx_state != HMI_EXAMPLE_ROUNDS)) {
        IM_LOGE("[hmi] message count mismatch");
        ret = -1;
    }

    hmi_example_print_pool();

    IM_LOGI("[hmi] example done, ret=%d", ret);
    return ret;
}
