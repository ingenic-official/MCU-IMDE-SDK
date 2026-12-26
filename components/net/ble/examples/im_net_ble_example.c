/**
 * @file im_net_ble_example.c
 * @brief How an application uses BLE provisioning.
 *
 * The product flow:
 *
 *   1. bring the Wi-Fi service up -- the provisioning command subscribes to
 *      it while it initialises, so it must come first
 *   2. start the BLE capability layer. It advertises by itself while
 *      `ble_enable` is set (the default)
 *   3. the phone writes the Wi-Fi credentials as command 0x0101; the service
 *      saves them as the active profile and asks the Wi-Fi service to join
 *   4. the link coming up ends the attempt, but BLE stays up: the phone keeps
 *      its connection and can provision another network at any time
 *
 * The radio is driven by the SDK BLE adapter: a wireless driver with BLE
 * support (the SKW6621 backend, CONFIG_WIRELESS_SKW6621_BLE) registers its
 * operation table during Wi-Fi init. Without a registered backend the radio
 * calls report IM_ERR_NOT_READY.
 */

#include <stdbool.h>

#include "im_error.h"
#include "im_log.h"
#include "os/thread.h"

#include "board_wifi.h"
#include "im_net_ble_example.h"
#include "im_net_ble_service.h"
#include "im_net_wifi_service.h"

#define IM_NET_EXAMPLE_STACK_BYTES (16U * 1024U)
#define IM_NET_EXAMPLE_STATUS_PERIOD_MS 10000U
#define IM_NET_EXAMPLE_TICK_MS 1000U

static volatile bool g_net_example_connected;

static void im_net_example_ble_result_cb(im_net_wifi_connect_result_t result)
{
    switch (result) {
    case IM_NET_WIFI_CONNECT_RESULT_CONNECTED:
        g_net_example_connected = true;
        IM_LOGI("example: join result: connected");
        break;
    case IM_NET_WIFI_CONNECT_RESULT_GOT_IP:
        IM_LOGI("example: join result: got an IP address");
        break;
    case IM_NET_WIFI_CONNECT_RESULT_TIMEOUT:
        g_net_example_connected = false;
        IM_LOGW("example: join result: timeout (no answer from the network "
                "before the deadline)");
        break;
    case IM_NET_WIFI_CONNECT_RESULT_CANCELLED:
        g_net_example_connected = false;
        IM_LOGW("example: join result: cancelled");
        break;
    case IM_NET_WIFI_CONNECT_RESULT_FAILED:
    default:
        g_net_example_connected = false;
        IM_LOGW("example: join result: failed (the credentials were rejected "
                "or the network refused the join)");
        break;
    }
}

static void im_net_example_ble_thread(void *data)
{
    uint32_t since_status_ms = 0;
    bool last_connected = false;

    (void)data;

    if (board_wifi_init() != IM_OK) {
        IM_LOGE("example: board Wi-Fi bring-up failed");
        return;
    }

    if (im_net_wifi_service_init() != IM_OK) {
        IM_LOGE("example: Wi-Fi service init failed");
        return;
    }

    (void)im_net_wifi_service_subscribe_result(im_net_example_ble_result_cb);

    /* Starts advertising by itself when ble_enable is set (the default). */
    if (im_net_ble_service_init() != IM_OK) {
        IM_LOGE("example: BLE service init failed");
        return;
    }
    IM_LOGI("example: provisioning ready; connect a phone and send the "
            "Wi-Fi credentials");

    while(1) {
        if (g_net_example_connected != last_connected) {
            last_connected = g_net_example_connected;
            /* BLE is left running on purpose: the phone stays connected and
             * can provision another network without re-pairing. */
            IM_LOGI("example: Wi-Fi connected=%d; BLE provisioning remains "
                    "available", g_net_example_connected ? 1 : 0);
        }

        since_status_ms += IM_NET_EXAMPLE_TICK_MS;
        if (since_status_ms >= IM_NET_EXAMPLE_STATUS_PERIOD_MS) {
            since_status_ms = 0;
            IM_LOGI("example: Wi-Fi connected=%d, BLE provisioning available",
                    g_net_example_connected ? 1 : 0);
        }
        os_msleep(IM_NET_EXAMPLE_TICK_MS);
    }
}

int im_net_example_ble_start(void)
{
    thread_ptr_t thread;

    thread = os_thread_create("ble_example", IM_NET_EXAMPLE_STACK_BYTES,
                              im_net_example_ble_thread, NULL);
    if (thread == NULL) {
        IM_LOGE("example: failed to create the BLE example thread");
        return -1;
    }

    return 0;
}
