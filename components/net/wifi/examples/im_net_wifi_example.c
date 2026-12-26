/**
 * @file im_net_wifi_example.c
 * @brief Minimal Wi-Fi station application: save credentials, start the
 *        service, let it connect and reconnect on its own.
 *
 * The flow is deliberately short:
 *
 *   1. board bring-up -- power GPIO and SDIO controller registration
 *   2. load the settings file (/data/net_config.json) and, when the compiled-in
 *      credentials are non-empty, save them as the active profile
 *   3. im_net_wifi_service_init() -- brings the adapter up, starts the service
 *      thread and asks it to join the active profile by itself
 *   4. subscribe to the connect result; only logging is left for the
 *      application
 *
 * There is no connection logic here. The service retries, fails over between
 * the saved profiles and reconnects after a link drop. A setup screen that
 * scans first, or a provisioning flow, is built on top of these calls
 * (im_net_wifi_service_set_reconnect_hold() for the scan, for example).
 *
 * Order matters: the credentials must be saved BEFORE
 * im_net_wifi_service_init(), because the automatic join reads the
 * configuration as it is when init returns.
 */

#include "board_wifi.h"
#include "im_error.h"
#include "im_log.h"

#include "im_net_wifi_config.h"
#include "im_net_wifi_example.h"
#include "im_net_wifi_service.h"

/* Save the compiled-in network as the active profile. An empty SSID means
 * "use the profiles already in the settings file". */
static int im_net_example_set_network(const char *ssid, const char *password)
{
    error_code_t ret;

    if (ssid == NULL || ssid[0] == '\0') {
        return 0;
    }

    ret = im_net_wifi_set_profile(ssid, password);
    if (ret != IM_OK) {
        IM_LOGE("example: saving network \"%s\" failed ret=%d", ssid, (int)ret);
        return -1;
    }

    ret = im_net_wifi_save_config();
    if (ret != IM_OK) {
        /* The network is still usable for this boot: the service reconnects
         * from RAM. Only the next boot would lose it. */
        IM_LOGW("example: network \"%s\" not persisted ret=%d", ssid,
                (int)ret);
    }

    return 0;
}

/* One notification per join attempt, plus one when the join gets an IPv4
 * address: this is the text a user interface would put next to the network
 * name. It runs on the service thread. */
static void im_net_example_result_cb(im_net_wifi_connect_result_t result)
{
    switch (result) {
    case IM_NET_WIFI_CONNECT_RESULT_CONNECTED:
        IM_LOGI("example: join result: connected");
        break;
    case IM_NET_WIFI_CONNECT_RESULT_GOT_IP:
        IM_LOGI("example: join result: got an IP address");
        break;
    case IM_NET_WIFI_CONNECT_RESULT_FAILED:
        IM_LOGW("example: join result: failed (the network rejected the join; "
                "check the password)");
        break;
    case IM_NET_WIFI_CONNECT_RESULT_TIMEOUT:
        IM_LOGW("example: join result: timeout (no answer from the network "
                "before the deadline)");
        break;
    case IM_NET_WIFI_CONNECT_RESULT_CANCELLED:
    default:
        IM_LOGW("example: join result: cancelled");
        break;
    }
}

int im_net_example_wifi_start(void)
{
    error_code_t ret;

    if (board_wifi_init() != IM_OK) {
        IM_LOGE("example: board Wi-Fi bring-up failed");
        return -1;
    }

    ret = im_net_wifi_config_init(NULL);
    if (ret != IM_OK) {
        IM_LOGE("example: Wi-Fi configuration init failed ret=%d", (int)ret);
        return -1;
    }

    if (im_net_example_set_network(IM_NET_EXAMPLE_WIFI_SSID,
                                   IM_NET_EXAMPLE_WIFI_PASSWORD) != 0) {
        return -1;
    }

    /* Starts the adapter, the service thread and the automatic join to the
     * active profile. From here on the service owns the state machine. */
    ret = im_net_wifi_service_init();
    if (ret != IM_OK) {
        IM_LOGE("example: Wi-Fi service init failed ret=%d", (int)ret);
        return -1;
    }

    if (im_net_wifi_get_profile_count() == 0) {
        IM_LOGW("example: no saved network; the service stays idle until one "
                "is saved");
    }

    /* Subscribe after init: init resets the subscriber table. The automatic
     * join has been requested already, but association takes long enough for
     * its outcome to arrive here. */
    ret = im_net_wifi_service_subscribe_result(im_net_example_result_cb);
    if (ret != IM_OK) {
        IM_LOGW("example: could not subscribe to the join result ret=%d",
                (int)ret);
    }

    IM_LOGI("example: Wi-Fi service started; connecting to the active profile");

    return 0;
}
