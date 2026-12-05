/**
 * @file im_net_wifi_driver_example.c
 * @brief Minimal Wi-Fi connect through the netif adapter, without the service.
 *
 * board bring-up -> im_net_wifi_init/start -> register the event callback ->
 * im_net_wifi_connect(). The result arrives asynchronously in the callback.
 *
 * Retry, failover and saved profiles belong to the Wi-Fi service
 * (im_net_wifi_example.c); this example only shows the adapter's own connect.
 */

#include <stdint.h>

#include "board_wifi.h"
#include "im_error.h"
#include "im_log.h"

#include "im_net_wifi.h"
#include "im_net_wifi_driver_example.h"

static void im_net_example_event_cb(im_net_wifi_t *wifi, uint32_t events,
                                    void *user_data)
{
    (void)wifi;
    (void)user_data;

    if ((events & IM_NET_WIFI_EVENT_CONNECT_SUCCESS) != 0U) {
        IM_LOGI("example: connected");
    } else if ((events & IM_NET_WIFI_EVENT_CONNECT_FAILED) != 0U) {
        IM_LOGW("example: connect failed");
    }
}

int im_net_example_wifi_driver_start(void)
{
    error_code_t ret;

    if (board_wifi_init() != IM_OK) {
        IM_LOGE("example: board Wi-Fi bring-up failed");
        return -1;
    }

    ret = im_net_wifi_init();
    if (ret != IM_OK) {
        IM_LOGE("example: adapter init failed ret=%d", (int)ret);
        return -1;
    }

    ret = im_net_wifi_start();
    if (ret != IM_OK) {
        IM_LOGE("example: adapter start failed ret=%d", (int)ret);
        return -1;
    }

    /* The callback can only be registered once the adapter is initialised. */
    ret = im_net_wifi_register_callback(im_net_example_event_cb, NULL);
    if (ret != IM_OK) {
        IM_LOGE("example: callback registration failed ret=%d", (int)ret);
        return -1;
    }

    ret = im_net_wifi_connect(IM_NET_EXAMPLE_WIFI_SSID,
                              IM_NET_EXAMPLE_WIFI_PASSWORD, 0);
    if (ret != IM_OK) {
        IM_LOGE("example: connect request failed ret=%d", (int)ret);
        return -1;
    }

    IM_LOGI("example: connecting to \"%s\"", IM_NET_EXAMPLE_WIFI_SSID);

    return 0;
}
