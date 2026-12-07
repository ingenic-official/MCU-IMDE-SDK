/**
 * @file im_setting_wifi.c
 * @brief App-side Wi-Fi HMI glue: page commands, scan snapshots and reconnect hold.
 *
 * Wi-Fi settings HMI glue.
 *
 * The current SDK splits the Wi-Fi stack into:
 *   - components/net/wifi (im_net_wifi_service_*): persisted profiles and the
 *     connect/retry state machine;
 *   - code/middleware/net/net_adapter/wireless/wifi (im_net_wifi_*): the
 *     driver-level adapter used for scan, link state and RSSI.
 *
 * The adapter's single event slot belongs to the service, so the scan result
 * is snapshotted by an LVGL watchdog timer that waits for the adapter's
 * scan-done counter to move; connect results arrive through the service
 * subscription.
 */
#include "im_setting_wifi.h"

#include <string.h>

#include "board_wifi.h"
#include "hmi_service.h"
#include "im_log.h"
#include "im_net_wifi.h"
#include "im_net_wifi_config.h"
#include "im_net_wifi_service.h"
#include "im_status_bar.h"
#include "lv_port_lvgl_mutex.h"
#include "lvgl.h"
#include "os/mutex.h"
#include "systick.h"

/* How long a scan may stay unanswered before the radio is handed back. */
#define IM_SETTING_WIFI_SCAN_TIMEOUT_MS 15000
/* How often the scan-done counter and the expiry are checked. */
#define IM_SETTING_WIFI_SCAN_WATCHDOG_MS 1000

/* ------------------------------------------------------------------- state */

static DEFINE_MUTEX(s_lock);

static bool s_started;
static bool s_subscribed;
static bool s_scan_running;
static uint64_t s_scan_deadline_ms;
static uint32_t s_scan_done_baseline;
static bool s_connect_pending;
static bool s_switching_network;

static im_setting_wifi_ap_t s_scan_results[IM_SETTING_WIFI_MAX_SCAN_RESULTS];
static uint16_t s_scan_count;

/* ----------------------------------------------------------------- helpers */

static void im_setting_wifi_copy_str(char *dst, size_t dst_size, const char *src)
{
    if ((dst == NULL) || (dst_size == 0U)) {
        return;
    }

    memset(dst, 0, dst_size);
    if (src != NULL) {
        strncpy(dst, src, dst_size - 1U);
    }
}

static void im_setting_wifi_set_scan_running(bool running)
{
    uint64_t now = systick_get_time_ms();
    /* Sampled before the scan is issued: any completion after this point is
     * the one the watchdog is waiting for. */
    uint32_t done_count = im_net_wifi_scan_done_count_get();

    os_mutex_lock(&s_lock);
    s_scan_running = running;
    s_scan_deadline_ms = running ? now + IM_SETTING_WIFI_SCAN_TIMEOUT_MS : 0U;
    s_scan_done_baseline = running ? done_count : 0U;
    os_mutex_unlock(&s_lock);
}

static bool im_setting_wifi_is_scan_running(void)
{
    bool running;

    os_mutex_lock(&s_lock);
    running = s_scan_running;
    os_mutex_unlock(&s_lock);

    return running;
}

/* Releasing the hold is best effort: IM_ERR_NOT_READY means the service was
 * never in a position to hold the radio. */
static void im_setting_wifi_release_reconnect_hold(void)
{
    error_code_t ret;

    ret = im_net_wifi_service_set_reconnect_hold(false);
    if ((ret != IM_OK) && (ret != IM_ERR_NOT_READY)) {
        IM_LOGW("release wifi reconnect hold failed: %d", (int)ret);
    }
}

static void im_setting_wifi_set_connect_pending(bool pending)
{
    os_mutex_lock(&s_lock);
    s_connect_pending = pending;
    os_mutex_unlock(&s_lock);
}

static bool im_setting_wifi_is_connect_pending(void)
{
    bool pending;

    os_mutex_lock(&s_lock);
    pending = s_connect_pending;
    os_mutex_unlock(&s_lock);

    return pending;
}

static void im_setting_wifi_set_switching_network(bool switching)
{
    os_mutex_lock(&s_lock);
    s_switching_network = switching;
    os_mutex_unlock(&s_lock);
}

static bool im_setting_wifi_is_switching_network(void)
{
    bool switching;

    os_mutex_lock(&s_lock);
    switching = s_switching_network;
    os_mutex_unlock(&s_lock);

    return switching;
}

static void im_setting_wifi_refresh_status_bar(void)
{
    lv_port_lvgl_mutex_lock();
    im_status_bar_update_net_status();
    lv_port_lvgl_mutex_unlock();
}

/* ----------------------------------------------------------------- outbound */

static void im_setting_wifi_post_ui_msg(const im_setting_wifi_msg_t *block, uint32_t cmd)
{
    im_hmi_msg_t msg = {0};
    im_setting_wifi_msg_t *dst;

    dst = (im_setting_wifi_msg_t *)im_hmi_payload_alloc(sizeof(*dst));
    if (dst == NULL) {
        IM_LOGE("wifi hmi payload alloc failed, ui event dropped");
        return;
    }

    *dst = *block;

    msg.msg_type = IM_HMI_TYPE_WIFI;
    msg.cmd = cmd;
    msg.data = dst;
    msg.len = sizeof(*dst);

    if (!im_send_message_to_ui(msg)) {
        IM_LOGE("wifi ui message queue full, event dropped");
    }
}

static void im_setting_wifi_send_connect_done(bool success)
{
    im_setting_wifi_msg_t block;
    int ret;

    memset(&block, 0, sizeof(block));
    block.success = success;
    block.error = success ? IM_SETTING_WIFI_ERR_NONE : IM_SETTING_WIFI_ERR_JOIN_FAILED;
    ret = im_setting_wifi_get_link_ssid(block.ssid, sizeof(block.ssid));
    if (ret != 0) {
        /* Leave the SSID empty: the connect result itself is still valid. */
        IM_LOGD("wifi connect done without linked ssid");
    }

    im_setting_wifi_post_ui_msg(&block, (uint32_t)IM_SETTING_WIFI_UI_CMD_CONNECT_DONE);
}

static void im_setting_wifi_send_scan_done(void)
{
    im_setting_wifi_msg_t block;

    memset(&block, 0, sizeof(block));
    im_setting_wifi_post_ui_msg(&block, (uint32_t)IM_SETTING_WIFI_UI_CMD_SCAN_DONE);
}

static void im_setting_wifi_send_disconnected(void)
{
    im_setting_wifi_msg_t block;

    memset(&block, 0, sizeof(block));
    im_setting_wifi_post_ui_msg(&block, (uint32_t)IM_SETTING_WIFI_UI_CMD_DISCONNECTED);
}

static void im_setting_wifi_send_switching_network(void)
{
    im_setting_wifi_msg_t block;

    memset(&block, 0, sizeof(block));
    im_setting_wifi_post_ui_msg(&block,
                                (uint32_t)IM_SETTING_WIFI_UI_CMD_SWITCHING_NETWORK);
}

static void im_setting_wifi_service_result_cb(im_net_wifi_connect_result_t result)
{
    /* This callback can run before the settings page has registered its HMI
     * UI handler. Refresh the global status bar directly so boot-time auto
     * connect results are not lost with an unhandled UI message. */
    im_setting_wifi_refresh_status_bar();

    if (result == IM_NET_WIFI_CONNECT_RESULT_CANCELLED) {
        if (im_setting_wifi_is_switching_network()) {
            return;
        }
        im_setting_wifi_set_connect_pending(false);
        im_setting_wifi_send_disconnected();
        return;
    }

    if (result == IM_NET_WIFI_CONNECT_RESULT_CONNECTED) {
        im_setting_wifi_set_connect_pending(false);
        im_setting_wifi_set_switching_network(false);
        im_setting_wifi_send_connect_done(true);
        return;
    }

    /* FAILED / TIMEOUT: report the manual attempt; the service keeps retrying
     * automatic reconnection on its own. */
    if (im_setting_wifi_is_connect_pending()) {
        im_setting_wifi_set_connect_pending(false);
        im_setting_wifi_set_switching_network(false);
        im_setting_wifi_send_connect_done(false);
    }
}

/* ---------------------------------------------------------------- scan path */

static void im_setting_wifi_scan_snapshot_fetch(void)
{
    im_net_wifi_scan_result_t raw[IM_SETTING_WIFI_MAX_SCAN_RESULTS];
    int count = 0;
    uint16_t copied;
    int i;

    memset(raw, 0, sizeof(raw));

    if (im_net_wifi_scan_results_get(raw, IM_SETTING_WIFI_MAX_SCAN_RESULTS,
                                     &count) != IM_OK) {
        count = 0;
    }
    if (count > IM_SETTING_WIFI_MAX_SCAN_RESULTS) {
        count = IM_SETTING_WIFI_MAX_SCAN_RESULTS;
    }
    copied = (uint16_t)count;

    os_mutex_lock(&s_lock);
    memset(s_scan_results, 0, sizeof(s_scan_results));
    for (i = 0; i < (int)copied; i++) {
        im_setting_wifi_copy_str(s_scan_results[i].ssid,
                             sizeof(s_scan_results[i].ssid), raw[i].ssid);
        memcpy(s_scan_results[i].bssid, raw[i].bssid,
               sizeof(s_scan_results[i].bssid));
        s_scan_results[i].channel = raw[i].channel;
        s_scan_results[i].rssi = raw[i].rssi;
    }
    s_scan_count = copied;
    s_scan_running = false;
    os_mutex_unlock(&s_lock);

    IM_LOGI("wifi scan complete: %d AP(s)", (int)copied);
}

static void im_setting_wifi_scan_watchdog(lv_timer_t *timer)
{
    bool running;
    uint64_t now = systick_get_time_ms();
    uint64_t deadline;
    uint32_t baseline;

    (void)timer;

    os_mutex_lock(&s_lock);
    running = s_scan_running;
    deadline = s_scan_deadline_ms;
    baseline = s_scan_done_baseline;
    os_mutex_unlock(&s_lock);

    if (!running) {
        return;
    }

    if (now >= deadline) {
        IM_LOGW("wifi scan timed out, radio released");
        im_setting_wifi_release_reconnect_hold();
        im_setting_wifi_set_scan_running(false);
        im_setting_wifi_send_scan_done();
        return;
    }

    /* Take the snapshot only once the driver reports that the scan is over;
     * a fixed delay would read a half-filled list. */
    if (im_net_wifi_scan_done_count_get() == baseline) {
        return;
    }

    im_setting_wifi_scan_snapshot_fetch();
    im_setting_wifi_release_reconnect_hold();
    im_setting_wifi_send_scan_done();
}

/* --------------------------------------------------------------- inbound */

static void im_setting_wifi_start_scan(void)
{
    error_code_t ret;

    if (!im_setting_wifi_ready()) {
        IM_LOGW("wifi scan skipped, driver not ready");
        im_setting_wifi_send_scan_done();
        return;
    }

    ret = im_net_wifi_service_set_reconnect_hold(true);
    if ((ret != IM_OK) && (ret != IM_ERR_NOT_READY)) {
        IM_LOGW("set wifi reconnect hold failed: %d", (int)ret);
    }
    im_setting_wifi_set_scan_running(true);

    if (im_net_wifi_scan() != IM_OK) {
        IM_LOGE("wifi scan start failed");
        im_setting_wifi_release_reconnect_hold();
        im_setting_wifi_set_scan_running(false);
        im_setting_wifi_send_scan_done();
    }
}

static void im_setting_wifi_handle_enable(void)
{
    error_code_t ret;

    if (!im_net_wifi_is_enabled()) {
        ret = im_net_wifi_set_enabled(true);
        if (ret != IM_OK) {
            IM_LOGE("set wifi enable flag failed: %d", (int)ret);
            return;
        }

        ret = im_net_wifi_save_config();
        if (ret != IM_OK) {
            IM_LOGE("save net config failed: %d", (int)ret);
        }
    }

    im_setting_wifi_start_scan();
}

static void im_setting_wifi_handle_disable(void)
{
    error_code_t ret;

    im_setting_wifi_set_switching_network(false);

    if (im_net_wifi_is_enabled()) {
        ret = im_net_wifi_set_enabled(false);
        if (ret != IM_OK) {
            IM_LOGE("clear wifi enable flag failed: %d", (int)ret);
        } else {
            ret = im_net_wifi_save_config();
            if (ret != IM_OK) {
                IM_LOGE("save net config failed: %d", (int)ret);
            }
        }
    }

    ret = im_net_wifi_service_disconnect();
    if (ret != IM_OK) {
        IM_LOGW("wifi disconnect failed: %d", (int)ret);
    }

    im_setting_wifi_set_connect_pending(false);
    im_setting_wifi_set_scan_running(false);
    im_setting_wifi_release_reconnect_hold();
}

static void im_setting_wifi_handle_scan(void)
{
    if (im_setting_wifi_is_connect_pending()) {
        IM_LOGI("wifi scan skipped, manual connect active");
        im_setting_wifi_send_scan_done();
        return;
    }

    if (im_setting_wifi_is_scan_running()) {
        IM_LOGI("wifi scan already running, request dropped");
        return;
    }

    im_setting_wifi_start_scan();
}

static void im_setting_wifi_handle_connect(const im_hmi_msg_t *msg)
{
    const im_setting_wifi_connect_req_t *req;
    im_setting_wifi_link_info_t link_info;
    bool disconnect_current_network;
    error_code_t ret;

    if ((msg->data == NULL) || (msg->len < sizeof(*req))) {
        IM_LOGE("wifi connect request payload invalid");
        return;
    }

    req = (const im_setting_wifi_connect_req_t *)msg->data;
    memset(&link_info, 0, sizeof(link_info));
    disconnect_current_network =
            (im_setting_wifi_get_link_info(&link_info) == 0) && link_info.connected;

    if (disconnect_current_network) {
        /* Do not let the cancellation result for the old attempt clear the
         * pending state of the new SSID. */
        im_setting_wifi_set_connect_pending(false);
        im_setting_wifi_set_switching_network(true);
        ret = im_net_wifi_service_disconnect();
        if (ret != IM_OK) {
            IM_LOGW("disconnect current wifi before switch failed: %d", (int)ret);
            im_setting_wifi_set_switching_network(false);
            im_setting_wifi_send_connect_done(false);
            return;
        }

        /* Preserve the scanned AP list while the old link is down and the new
         * profile is joining. A normal DISCONNECTED message clears that list. */
        im_setting_wifi_send_switching_network();
    } else {
        im_setting_wifi_set_switching_network(false);
    }

    im_setting_wifi_set_connect_pending(true);

    ret = im_net_wifi_set_profile(req->ssid, req->password);
    if (ret != IM_OK) {
        IM_LOGE("save wifi profile failed: %d", (int)ret);
        im_setting_wifi_set_connect_pending(false);
        im_setting_wifi_set_switching_network(false);
        im_setting_wifi_send_connect_done(false);
        return;
    }

    ret = im_net_wifi_save_config();
    if (ret != IM_OK) {
        IM_LOGE("save net config failed: %d", (int)ret);
        im_setting_wifi_set_connect_pending(false);
        im_setting_wifi_set_switching_network(false);
        im_setting_wifi_send_connect_done(false);
        return;
    }

    ret = im_net_wifi_service_reconnect();
    if (ret != IM_OK) {
        IM_LOGW("wifi connect request rejected: %d", (int)ret);
        im_setting_wifi_set_connect_pending(false);
        im_setting_wifi_set_switching_network(false);
        im_setting_wifi_send_connect_done(false);
    }
}

static void im_setting_wifi_service_msg_handler(const im_hmi_msg_t *msg)
{
    if (msg == NULL) {
        return;
    }

    if (!s_subscribed) {
        IM_LOGW("wifi hmi request before ui init, cmd:%d ignored", (int)msg->cmd);
        return;
    }

    switch (msg->cmd) {
    case IM_SETTING_WIFI_SER_CMD_ENABLE:
        im_setting_wifi_handle_enable();
        break;

    case IM_SETTING_WIFI_SER_CMD_DISABLE:
        im_setting_wifi_handle_disable();
        break;

    case IM_SETTING_WIFI_SER_CMD_SCAN:
        im_setting_wifi_handle_scan();
        break;

    case IM_SETTING_WIFI_SER_CMD_CONNECT:
        im_setting_wifi_handle_connect(msg);
        break;

    default:
        IM_LOGW("no wifi handler for hmi cmd: %d", (int)msg->cmd);
        break;
    }
}

/* -------------------------------------------------------------------- setup */

void im_setting_wifi_init(void)
{
    error_code_t ret;
    lv_timer_t *timer;

    if (!s_started) {
        s_started = true;

        ret = board_wifi_init();
        if (ret != IM_OK) {
            IM_LOGE("setting: board wifi init failed ret=%d", (int)ret);
        }

        ret = im_net_wifi_service_init();
        if (ret != IM_OK) {
            IM_LOGE("setting: wifi service init failed ret=%d", (int)ret);
        }
    }

    if (s_subscribed) {
        return;
    }

    if (im_hmi_register_service_handler(IM_HMI_TYPE_WIFI,
                                        im_setting_wifi_service_msg_handler,
                                        "im_setting_wifi") != 0) {
        IM_LOGE("register wifi hmi service handler failed");
        return;
    }

    if (im_net_wifi_service_subscribe_result(im_setting_wifi_service_result_cb) != IM_OK) {
        IM_LOGE("subscribe wifi result failed");
        return;
    }

    /* Auto-connect starts inside service_init(), before this subscriber is
     * installed. Query the current link once to cover a very fast connection
     * that completed in that window. */
    im_setting_wifi_refresh_status_bar();

    s_subscribed = true;
    IM_LOGI("wifi app ready");

    timer = lv_timer_create(im_setting_wifi_scan_watchdog,
                            IM_SETTING_WIFI_SCAN_WATCHDOG_MS, NULL);
    if (timer == NULL) {
        IM_LOGW("create wifi scan watchdog failed");
    }
}

/* ------------------------------------------------------------ link queries */

int im_setting_wifi_get_link_ssid(char *out, size_t out_size)
{
    if ((out == NULL) || (out_size == 0U)) {
        return -1;
    }

    out[0] = '\0';
    if (im_net_wifi_service_get_ssid(out, out_size) != IM_OK) {
        out[0] = '\0';
        return -1;
    }

    return (out[0] != '\0') ? 0 : -1;
}

int im_setting_wifi_get_link_info(im_setting_wifi_link_info_t *info)
{
    im_net_wifi_link_info_t link;
    int ret;

    if (info == NULL) {
        return -1;
    }

    memset(info, 0, sizeof(*info));
    memset(&link, 0, sizeof(link));

    if (im_net_wifi_link_state_get(&link) != IM_OK) {
        info->rssi = -1;
        return 0;
    }

    info->connected = link.associated;
    info->got_ip = link.associated &&
                   (link.state == IM_NET_LINK_STATE_GOT_IP);
    info->rssi = link.rssi;
    info->rssi_valid = true;
    ret = im_setting_wifi_get_link_ssid(info->ssid, sizeof(info->ssid));
    if (ret != 0) {
        IM_LOGD("wifi link info without ssid");
    }

    return 0;
}

bool im_setting_wifi_ready(void)
{
    return im_net_wifi_init_status_get() != 0;
}

bool im_setting_wifi_enabled(void)
{
    return im_net_wifi_is_enabled();
}

int im_setting_wifi_get_scan_results(im_setting_wifi_ap_t *out, uint16_t max,
                                 uint16_t *count)
{
    if ((out == NULL) || (count == NULL)) {
        return -1;
    }

    os_mutex_lock(&s_lock);
    if (s_scan_count > max) {
        *count = 0U;
        os_mutex_unlock(&s_lock);
        return -1;
    }
    if (s_scan_count > 0U) {
        memcpy(out, s_scan_results, (size_t)s_scan_count * sizeof(*out));
    }
    *count = s_scan_count;
    os_mutex_unlock(&s_lock);

    return 0;
}
