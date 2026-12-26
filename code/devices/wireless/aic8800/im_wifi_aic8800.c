/**
 * @file im_wifi_aic8800.c
 * @brief AIC8800 vendor adaptation layer — bridges the AIC vendor SDK to
 *        the proj im_wireless_ops_t interface.
 *
 * This file implements:
 *  - im_wireless_ops_get()           → fully populated ops table
 *  - im_wifi_aic8800_drv_init()      → power-on → SDIO enum → hw init → probe
 *  - im_wifi_aic8800_drv_deinit()    → SDIO deinit → power-off → GPIO release
 *  - All 11 wireless_ops function pointers
 *  - Event callback registration
 *  - AIC event → im_wireless_driver_event_t translation
 *  - AP mode lwIP IP configuration
 *
 * Adapted from aic_device.c (fpga_test → proj porting).
 */

#include "devices/wireless/im_wireless.h"
#include "devices/wireless/im_wireless_device.h"
#include "im_config.h"
#include "im_log.h"
#include "im_msc_device.h"

#include <os/thread.h>
#include <os/mutex.h>
#include <os/semaphore.h>
#include <string.h>

#if defined(CONFIG_WIRELESS_AIC8800_BLE)
#include "im_ble_aic8800.h"
#endif

/* --------------------------------------------------------------------------
 *  External symbols from the AIC vendor platform (no header declarations)
 * -------------------------------------------------------------------------- */

extern void aic_platform_init(void);
extern void wifi_driver_init(void);

/* --------------------------------------------------------------------------
 *  AIC vendor SDK includes
 * -------------------------------------------------------------------------- */

#include "sdio.h"
#include "sdio_port.h"
#include "wifi_api.h"
#include "wifi_if.h"
#include "wifi_port_priv.h"
#include "netif_api.h"
#include "netif_port.h"
#include "rtos_port.h"
#include "lwip/netif.h"

/* --------------------------------------------------------------------------
 *  Constants
 * -------------------------------------------------------------------------- */

#define AIC_WIFI_INIT_TIMEOUT_MS            10000
#define AIC_WIFI_INIT_POLL_MS               20
#define AIC_WIFI_STA_CONNECT_TIMEOUT_MS     30000
/* 连接超时兜底: 比 vendor 状态机自己的超时略长, 仅在 vendor 完全不上报时生效 */
#define AIC_WIFI_STA_CONNECT_BACKSTOP_MS    35000
/* vendor 的 aic_wifi_start_sta() 内部会阻塞到关联结束 (实测 ~3s, 失败时直到
 * 30s 超时), 所以连接请求必须离开调用者线程 */
#define AIC_WIFI_JOIN_THREAD_STACK          4096U
#define AIC_WIFI_SDIO_MAX_FREQ_HZ           (50U * 1000U * 1000U)
#define AIC_WIFI_AP_DEFAULT_CHANNEL         6
#define AIC_WIFI_AP_MAX_INACTIVITY_S        60
#define AIC_WIFI_AP_BEACON_INTERVAL         100

/* --------------------------------------------------------------------------
 *  Driver state
 * -------------------------------------------------------------------------- */

/** WiFi init done flag. */
static int                g_wifi_init_done;

/** SDIO transport context. */
static im_msc_device_sdio_t s_sdio;

/** Cached scan results for get_scan_info (not event-driven for AIC). */
static wifi_ap_list_t     g_scan_ap_list;

/** Whether cached scan results are valid. */
static int                g_scan_results_valid;

/** Middleware callback registered via driver_register_callback(). */
static im_wireless_driver_callback_t  s_driver_cb;

/** Set from join_ap until the vendor reports the connect result. */
static volatile int  s_sta_connect_pending;

/** Backstop fired without a vendor report: tear the stale attempt down
 *  before the next join instead of doing it in the timer task. */
static volatile int  s_sta_stop_needed;

/** One-shot backstop for a connect the vendor never reports on. */
static rtos_timer    s_sta_connect_timer;

/** Whether s_sta_connect_timer is currently running (FreeRTOS logs an error
 *  when stopping a timer that was never started). */
static volatile int  s_sta_timer_armed;

/** Set while the join worker is inside the blocking vendor call.  A
 *  DISCONNECTED reported in that window comes from the vendor tearing the
 *  old profile down, not from a failed connect. */
static volatile int  s_sta_in_vendor_call;

/** Join worker: owns the blocking vendor call so join_ap never blocks. */
static thread_ptr_t  s_join_thread;
static semaphore_t   s_join_sema;
static mutex_t       s_join_lock;
static char          s_join_ssid[AIC_MAX_SSID_LEN + 1];
static char          s_join_pwd[AIC_MAX_PASSWD_LEN + 1];
static unsigned int  s_join_seq;
static unsigned int  s_join_done_seq;
static int           s_join_stop;

/* --------------------------------------------------------------------------
 *  Callback registration (called by middleware)
 * -------------------------------------------------------------------------- */

static void aic_event_notify(AIC_WIFI_EVENT event,
                             aic_wifi_event_data *event_data);

/**
 * @brief Register the network middleware callback.
 *
 * The callback is retained and invoked from the AIC driver event context.
 *
 * @param callback Middleware callback, or NULL to unregister.
 */
void driver_register_callback(im_wireless_driver_callback_t callback)
{
    s_driver_cb = callback;
    g_aic_wifi_event_cb = (callback != NULL) ? aic_event_notify : NULL;
}

/**
 * @brief Return the currently registered middleware callback.
 *
 * @return Registered callback, or NULL when no callback is registered.
 */
im_wireless_driver_callback_t driver_get_callback(void)
{
    return s_driver_cb;
}

/* --------------------------------------------------------------------------
 *  Internal: event notification
 * -------------------------------------------------------------------------- */

/**
 * @brief Notify the middleware of a driver-level event.
 */
static void aic_driver_event_notify(im_wireless_driver_event_t event)
{
    im_wireless_driver_callback_t cb = driver_get_callback();

    if (cb != NULL) {
        cb(event, NULL);
    }
}

/**
 * @brief Stop the backstop timer if it is running.
 */
static void aic_sta_connect_timer_stop(void)
{
    if (s_sta_timer_armed) {
        s_sta_timer_armed = 0;
        (void)aicwf_rtos_timer_stop(s_sta_connect_timer);
    }
}

/**
 * @brief Async STA status from the vendor MAC status callback.
 *
 * Called from the vendor event context (wpa/RX task).  A status that lands
 * while a join is pending resolves that join; a later disconnect is reported
 * as a plain DISCONNECTED so the middleware can bring the link down.
 *
 * @param connected Non-zero when the STA associated/authorized.
 */
static void aic_sta_status_notify(int connected)
{
    if (connected) {
        s_sta_stop_needed = 0;
        if (s_sta_connect_pending) {
            s_sta_connect_pending = 0;
            aic_sta_connect_timer_stop();
        }
        aic_driver_event_notify(IM_WIRELESS_DRV_EVENT_CONNECT_SUCCESS);
    } else if (s_sta_connect_pending && s_sta_in_vendor_call) {
        /* The vendor tears down the previous profile while the connect
         * request is being set up; that is not a connect result. */
        IM_LOGI("[aic] ignoring disconnect during join setup");
    } else if (s_sta_connect_pending) {
        s_sta_connect_pending = 0;
        aic_sta_connect_timer_stop();
        aic_driver_event_notify(IM_WIRELESS_DRV_EVENT_CONNECT_FAILED);
    } else {
        aic_driver_event_notify(IM_WIRELESS_DRV_EVENT_DISCONNECTED);
    }
}

/**
 * @brief Connect-timeout backstop, runs in the RTOS timer task.
 *
 * Only reports failure: tearing the STA down here would run the full WPA
 * teardown in the timer task, which has a small stack.  The vendor state
 * machine owns the connect attempt and tears it down on its own timeout
 * (the same timeout the AT "sta conn" command exposes); should it never
 * report back, the next join stops the stale attempt first.
 */
static void aic_sta_connect_timeout(void *arg)
{
    (void)arg;

    if (!s_sta_connect_pending) {
        return;
    }

    s_sta_connect_pending = 0;
    s_sta_timer_armed = 0;

    /* The vendor may have associated without delivering the status callback;
     * report what the driver state actually says instead of a false failure
     * (a late CONNECT_FAILED would stop DHCP on a live link). */
    if (aic_wifi_get_sta_status() != 0) {
        aic_driver_event_notify(IM_WIRELESS_DRV_EVENT_CONNECT_SUCCESS);
        return;
    }

    s_sta_stop_needed = 1;
    aic_driver_event_notify(IM_WIRELESS_DRV_EVENT_CONNECT_FAILED);
}

/**
 * @brief Join worker: runs the blocking vendor connect request.
 *
 * aic_wifi_start_sta() waits for the vendor state machine, so running it on
 * the caller's thread would keep im_net_wifi_connect() blocked for seconds
 * (or the full connect timeout).  The result is still reported through
 * aic_sta_status_notify(); this thread only turns the vendor's return code
 * into a failure event.
 */
static void aic_join_worker(void *arg)
{
    (void)arg;

    for (;;) {
        unsigned int seq;
        char ssid[sizeof(s_join_ssid)];
        char pwd[sizeof(s_join_pwd)];
        int ret;

        os_semaphore_wait(&s_join_sema);

        os_mutex_lock(&s_join_lock);
        if (s_join_stop) {
            os_mutex_unlock(&s_join_lock);
            break;
        }
        seq = s_join_seq;
        (void)memcpy(ssid, s_join_ssid, sizeof(ssid));
        (void)memcpy(pwd, s_join_pwd, sizeof(pwd));
        os_mutex_unlock(&s_join_lock);

        if (seq == s_join_done_seq) {
            continue;   /* superseded request already processed */
        }
        s_join_done_seq = seq;

        /* A previous attempt timed out without the vendor reporting back;
         * clear it before issuing a new one. */
        if (s_sta_stop_needed) {
            s_sta_stop_needed = 0;
            (void)app_wlan_sta_stop();
        }

        s_sta_in_vendor_call = 1;
        ret = app_wlan_sta_start_async((uint8_t *)ssid, (uint8_t *)pwd,
                                       AIC_WIFI_STA_CONNECT_TIMEOUT_MS);
        s_sta_in_vendor_call = 0;

        if ((ret < 0) && (seq == s_join_seq) && s_sta_connect_pending) {
            s_sta_connect_pending = 0;
            aic_sta_connect_timer_stop();
            IM_LOGE("[aic] STA start failed: %d", ret);
            aic_driver_event_notify(IM_WIRELESS_DRV_EVENT_CONNECT_FAILED);
        }
    }
}

void aic_wireless_event_notify(AIC_WIFI_EVENT event,
                               aic_wifi_event_data *event_data)
{
    aic_event_notify(event, event_data);
}

/**
 * @brief AIC vendor event callback — translates AIC events to
 *        im_wireless_driver_event_t and forwards to the middleware.
 */
static void aic_event_notify(AIC_WIFI_EVENT event,
                             aic_wifi_event_data *event_data)
{
    im_wireless_driver_event_t driver_event;

    (void)event_data;

    switch (event) {
    case SCAN_DONE_EVENT:
        /*
         * aic_wifi_scan() completes synchronously in our scan()
         * implementation.  SCAN_DONE_EVENT from the vendor is suppressed
         * here to avoid a duplicate notification.
         */
        return;
    case JOIN_SUCCESS_EVENT:
        driver_event = IM_WIRELESS_DRV_EVENT_CONNECT_SUCCESS;
        break;
    case JOIN_FAIL_EVENT:
        driver_event = IM_WIRELESS_DRV_EVENT_CONNECT_FAILED;
        break;
    case LEAVE_RESULT_EVENT:
    case STA_DISCONNECT_EVENT:
        driver_event = IM_WIRELESS_DRV_EVENT_DISCONNECTED;
        break;
    default:
        return;
    }

    aic_driver_event_notify(driver_event);
}

/* --------------------------------------------------------------------------
 *  Internal: scan result caching and reporting
 * -------------------------------------------------------------------------- */

/**
 * @brief Refresh cached scan results from the AIC driver.
 *
 * @return Number of APs found, or negative on error.
 */
static int aic_scan_results_refresh(void)
{
    int ap_count;

    if (!GetWiFiInitStat()) {
        return -1;
    }

    memset(&g_scan_ap_list, 0, sizeof(g_scan_ap_list));
    aic_wifi_getscan(&g_scan_ap_list);

    ap_count = (int)g_scan_ap_list.ap_count;
    if (ap_count > MAX_AP_COUNT) {
        ap_count = MAX_AP_COUNT;
    }

    g_scan_results_valid = 1;
    return ap_count;
}

/* --------------------------------------------------------------------------
 *  Ops: get_init_status
 * -------------------------------------------------------------------------- */

static int aic_get_init_status(void)
{
    return g_wifi_init_done ? 1 : 0;
}

/* --------------------------------------------------------------------------
 *  Ops: get_rssi
 * -------------------------------------------------------------------------- */

static int aic_get_rssi(void)
{
    if (!g_wifi_init_done) {
        return 0;
    }

    return (int)aic_wifi_ap_rssi_get();
}

/* --------------------------------------------------------------------------
 *  Ops: get_link_info
 * -------------------------------------------------------------------------- */

static error_code_t aic_get_link_info(void)
{
    uint32_t rx_rate_bps;
    uint32_t tx_rate_bps;

    if (!g_wifi_init_done) {
        return IM_ERR_NOT_READY;
    }

    rx_rate_bps = aic_wifi_rx_data_rate_get();
    tx_rate_bps = aic_wifi_tx_data_rate_get();
    IM_LOGI("[aic] link info: tx_phy_rate=%lu bps, rx_phy_rate=%lu bps",
            (unsigned long)tx_rate_bps, (unsigned long)rx_rate_bps);
    return IM_OK;
}

/* --------------------------------------------------------------------------
 *  Ops: mode_set
 * -------------------------------------------------------------------------- */

static error_code_t aic_mode_set(im_wireless_mode_t mode)
{
    int ret;

    if (!g_wifi_init_done) {
        IM_LOGE("[aic] wifi not init done, cannot set mode");
        return IM_ERR_NOT_READY;
    }

    switch (mode) {
    case IM_WIRELESS_MODE_STA:
        ret = wifi_switch_mode(WIFI_MODE_STA);
        break;
    case IM_WIRELESS_MODE_AP:
        ret = wifi_switch_mode(WIFI_MODE_AP);
        break;
    default:
        IM_LOGE("[aic] unsupported mode: %d", (int)mode);
        return IM_ERR_INVALID_PARAM;
    }

    if (ret != 0) {
        IM_LOGE("[aic] mode_set(%d) failed: %d", (int)mode, ret);
        return IM_ERR_HARDWARE;
    }

    IM_LOGI("[aic] mode set to %d", (int)mode);
    return IM_OK;
}

/* Forward declaration — used by aic_scan() */
static void aic_scan_results_report(void);

/* --------------------------------------------------------------------------
 *  Ops: scan
 * -------------------------------------------------------------------------- */

static error_code_t aic_scan(void)
{
    int scan_result_count;
    int ret;

    g_scan_results_valid = 0;

    ret = app_wlan_scan_start();
    if (ret < 0) {
        IM_LOGE("[aic] scan start failed: %d", ret);
        return IM_ERR_HARDWARE;
    }

    /* AIC scan completes synchronously — retrieve results immediately. */
    scan_result_count = aic_scan_results_refresh();
    if (scan_result_count < 0) {
        IM_LOGE("[aic] scan result retrieval failed: %d", scan_result_count);
        return IM_ERR_HARDWARE;
    }

    /* Report results to the log. */
    aic_scan_results_report();

    /* Notify middleware that scan is complete. */
    aic_driver_event_notify(IM_WIRELESS_DRV_EVENT_SCAN_COMPLETE);

    return IM_OK;
}

/* --------------------------------------------------------------------------
 *  Ops: scan_result_report
 * -------------------------------------------------------------------------- */

static void aic_scan_results_report(void)
{
    char ssid[AIC_MAX_SSID_LEN + 1];
    int ap_count;
    int i;

    if (!g_scan_results_valid) {
        ap_count = aic_scan_results_refresh();
        if (ap_count < 0) {
            IM_LOGE("[aic] scan result retrieval failed: %d", ap_count);
            return;
        }
    }

    ap_count = (int)g_scan_ap_list.ap_count;
    if (ap_count > MAX_AP_COUNT) {
        ap_count = MAX_AP_COUNT;
    }

    IM_LOGI("[aic] scan complete: %d AP(s)", ap_count);
    for (i = 0; i < ap_count; i++) {
        memset(ssid, 0, sizeof(ssid));
        memcpy(ssid, g_scan_ap_list.ap_info[i].ssid,
               sizeof(g_scan_ap_list.ap_info[i].ssid));
        IM_LOGI("[aic] AP[%d]: ssid=%s bssid=%02x:%02x:%02x:%02x:%02x:%02x "
                "channel=%u rssi=%d dBm",
                i + 1,
                ssid,
                g_scan_ap_list.ap_info[i].bssid[0],
                g_scan_ap_list.ap_info[i].bssid[1],
                g_scan_ap_list.ap_info[i].bssid[2],
                g_scan_ap_list.ap_info[i].bssid[3],
                g_scan_ap_list.ap_info[i].bssid[4],
                g_scan_ap_list.ap_info[i].bssid[5],
                g_scan_ap_list.ap_info[i].channel,
                (int)(int8_t)g_scan_ap_list.ap_info[i].rssi);
    }
}

/* --------------------------------------------------------------------------
 *  Ops: get_scan_info
 * -------------------------------------------------------------------------- */

static int aic_get_scan_info(im_wireless_scan_result_t *results_out,
                             int max_ap_count)
{
    int ap_count;
    int i;

    if ((results_out == NULL) || (max_ap_count <= 0)) {
        return -1;
    }
    if (!g_wifi_init_done) {
        return -1;
    }

    if (!g_scan_results_valid) {
        ap_count = aic_scan_results_refresh();
        if (ap_count < 0) {
            return ap_count;
        }
    }

    ap_count = (int)g_scan_ap_list.ap_count;
    if (ap_count > max_ap_count) {
        ap_count = max_ap_count;
    }
    if (ap_count > MAX_AP_COUNT) {
        ap_count = MAX_AP_COUNT;
    }

    memset(results_out, 0, (size_t)ap_count * sizeof(*results_out));
    for (i = 0; i < ap_count; i++) {
        memcpy(results_out[i].ssid, g_scan_ap_list.ap_info[i].ssid,
               sizeof(g_scan_ap_list.ap_info[i].ssid));
        memcpy(results_out[i].bssid, g_scan_ap_list.ap_info[i].bssid,
               sizeof(results_out[i].bssid));
        results_out[i].channel = (uint8_t)g_scan_ap_list.ap_info[i].channel;
        results_out[i].rssi    = (int8_t)g_scan_ap_list.ap_info[i].rssi;
    }

    return ap_count;
}

/* --------------------------------------------------------------------------
 *  Ops: join_ap
 * -------------------------------------------------------------------------- */

static error_code_t aic_join_ap(const char *ssid, const char *pwd, int channel)
{
    size_t ssid_len;
    size_t password_len;

    (void)channel;

    if (ssid == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    if (!g_wifi_init_done || (s_join_thread == NULL)) {
        return IM_ERR_NOT_READY;
    }

    ssid_len = strlen(ssid);
    password_len = (pwd == NULL) ? 0 : strlen(pwd);
    if ((ssid_len == 0) || (ssid_len > AIC_MAX_SSID_LEN) ||
        (password_len > AIC_MAX_PASSWD_LEN)) {
        return IM_ERR_INVALID_PARAM;
    }

    IM_LOGI("[aic] joining AP: ssid=%s", ssid);

    /* Hand the request to the join worker: the vendor connect call blocks
     * until the state machine is done, so it must not run here.  The result
     * is reported from aic_sta_status_notify(); the middleware starts DHCP
     * when it receives CONNECT_SUCCESS. */
    os_mutex_lock(&s_join_lock);
    (void)memset(s_join_ssid, 0, sizeof(s_join_ssid));
    (void)memset(s_join_pwd, 0, sizeof(s_join_pwd));
    (void)memcpy(s_join_ssid, ssid, ssid_len);
    if ((pwd != NULL) && (password_len > 0)) {
        (void)memcpy(s_join_pwd, pwd, password_len);
    }
    s_join_seq++;
    os_mutex_unlock(&s_join_lock);

    s_sta_connect_pending = 1;
    os_semaphore_post(&s_join_sema);

    if (aicwf_rtos_timer_start(s_sta_connect_timer,
                               AIC_WIFI_STA_CONNECT_BACKSTOP_MS, 0,
                               aic_sta_connect_timeout, NULL) == 0) {
        s_sta_timer_armed = 1;
    }
    return IM_OK;
}

/* --------------------------------------------------------------------------
 *  Ops: disconnect
 * -------------------------------------------------------------------------- */

static error_code_t aic_disconnect(void)
{
    int ret;

    if (!g_wifi_init_done) {
        return IM_ERR_NOT_READY;
    }

    /* Resolve a pending join as an explicit disconnect, not a connect
     * failure: the status callback fired by the vendor teardown below must
     * not be mistaken for a connect result. */
    s_sta_connect_pending = 0;
    aic_sta_connect_timer_stop();
    s_sta_stop_needed = 0;

    ret = app_wlan_sta_stop();
    if (ret < 0) {
        IM_LOGE("[aic] STA stop failed: %d", ret);
        return IM_ERR_HARDWARE;
    }

    aic_driver_event_notify(IM_WIRELESS_DRV_EVENT_DISCONNECTED);
    IM_LOGI("[aic] disconnected");
    return IM_OK;
}

/* --------------------------------------------------------------------------
 *  Ops: start_ap
 * -------------------------------------------------------------------------- */

/**
 * @brief Convert lwIP-style IPv4 byte array to integer.
 */
#ifndef lwipx_ipv4_addr
#define lwipx_ipv4_addr(addr) \
    ((addr)[0] | ((addr)[1] << 8) | ((addr)[2] << 16) | ((addr)[3] << 24))
#endif

static error_code_t aic_start_ap(const im_wireless_ap_config_t *config)
{
    const char *ssid;
    const char *pwd;
    int channel;
    uint8_t  addr_server[4]  = { 192, 168, 13, 1 };
    uint8_t  addr_netmask[4] = { 255, 255, 255, 0 };
    uint32_t server;
    uint32_t mask;
    size_t ssid_len;
    size_t password_len;
    net_if_t aic_netif;

    if (config == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    if ((config->vendor_elements_len > 0U) ||
        (config->assocresp_elements_len > 0U)) {
        IM_LOGE("[aic] AP custom IE is not supported");
        return IM_ERR_UNSUPPORTED;
    }
    ssid = config->ssid;
    pwd = config->pwd;
    channel = config->channel;
    if ((ssid == NULL) || (channel < 0) || (channel > UINT8_MAX)) {
        return IM_ERR_INVALID_PARAM;
    }
    if (!g_wifi_init_done) {
        return IM_ERR_NOT_READY;
    }

    ssid_len = strlen(ssid);
    password_len = (pwd == NULL) ? 0 : strlen(pwd);
    if ((ssid_len == 0) || (ssid_len > AIC_MAX_SSID_LEN) ||
        (password_len > AIC_MAX_PASSWD_LEN) ||
        ((password_len > 0) && (password_len < AIC_MIN_KEY_LEN))) {
        return IM_ERR_INVALID_PARAM;
    }

    /* Configure lwIP address for AP interface. */
    server = lwipx_ipv4_addr(addr_server);
    mask   = lwipx_ipv4_addr(addr_netmask);
    aicwf_net_if_set_tousedip(server);
    aicwf_net_if_set_netmask(mask);

    /* Populate the vendor AP config struct (declared in wifi_port_priv.h). */
    memset(&wifi_ap_cfg, 0, sizeof(wifi_ap_cfg));
    wifi_ap_cfg.aic_ap_ssid.length = (unsigned char)ssid_len;
    memcpy(wifi_ap_cfg.aic_ap_ssid.array, ssid, ssid_len);

    wifi_ap_cfg.aic_ap_passwd.length = (unsigned char)password_len;
    if (password_len > 0) {
        memcpy(wifi_ap_cfg.aic_ap_passwd.array, pwd, password_len);
    }

    wifi_ap_cfg.band           = (channel > 14) ? 1 : 0;
    wifi_ap_cfg.type           = 1;
    wifi_ap_cfg.channel        = (channel > 14) ? (unsigned char)channel
                                                 : AIC_WIFI_AP_DEFAULT_CHANNEL;
    wifi_ap_cfg.hidden_ssid    = 0;
    wifi_ap_cfg.max_inactivity = AIC_WIFI_AP_MAX_INACTIVITY_S;
    wifi_ap_cfg.enable_he      = 1;
    wifi_ap_cfg.enable_acs     = 0;
    wifi_ap_cfg.bcn_interval   = AIC_WIFI_AP_BEACON_INTERVAL;
    wifi_ap_cfg.sercurity_type = password_len == 0 ? KEY_NONE : KEY_WPA2_WPA3;
    wifi_ap_cfg.sta_num        = AIC_MAX_STA_COUNT;

    if (app_wlan_bss_config(1) < 0) {
        IM_LOGE("[aic] AP start failed");
        return IM_ERR_HARDWARE;
    }

    aic_netif = aic_get_vif_net_if();
    if (aic_netif == NULL) {
        IM_LOGE("[aic] netif is not available");
        return IM_ERR_NOT_READY;
    }
    aicwf_net_if_set_ip(aic_netif, server, mask, 0);
    aicwf_net_if_up(aic_netif);
    aicwf_net_if_set_default(aic_netif);

    IM_LOGI("[aic] AP started: ssid=%s channel=%d", ssid,
            wifi_ap_cfg.channel);
    return IM_OK;
}

/* --------------------------------------------------------------------------
 *  Ops: stop_ap
 * -------------------------------------------------------------------------- */

static error_code_t aic_stop_ap(void)
{
    if (!g_wifi_init_done) {
        return IM_ERR_NOT_READY;
    }

    if (app_wlan_bss_config(0) < 0) {
        IM_LOGE("[aic] AP stop failed");
        return IM_ERR_HARDWARE;
    }

    IM_LOGI("[aic] AP stopped");
    return IM_OK;
}

/* --------------------------------------------------------------------------
 *  drv_deinit
 * -------------------------------------------------------------------------- */

/**
 * @brief Deinitialize the AIC8800 driver.
 *
 * Stops the vendor WiFi driver, releases SDIO transport, powers off the chip,
 * and resets all driver-internal state.
 *
 * @return IM_OK on success, otherwise an error code.
 */
static error_code_t im_wifi_aic8800_drv_deinit(void)
{
    if (!g_wifi_init_done) {
        return IM_OK;
    }

    /* Drop the async connect plumbing before the vendor driver goes away:
     * aic_wifi_deinit() releases every aicwf_rtos_* object. */
    s_sta_connect_pending = 0;
    aic_sta_connect_timer_stop();
    s_sta_stop_needed = 0;
    app_wlan_sta_status_notify_set(NULL);

    if (s_join_thread != NULL) {
        os_mutex_lock(&s_join_lock);
        s_join_stop = 1;
        os_mutex_unlock(&s_join_lock);
        os_semaphore_post(&s_join_sema);
        (void)os_thread_join(s_join_thread, NULL);
        s_join_thread = NULL;
        os_semaphore_uninit(&s_join_sema);
        os_mutex_uninit(&s_join_lock);
    }

#if defined(CONFIG_WIRELESS_AIC8800_BLE)
    /* Stop the BLE host first: aic_wifi_deinit() releases every object
     * registered through aicwf_rtos_*, including the NimBLE NPL queues. */
    (void)im_ble_deinit();
#endif

    /* Stop vendor WiFi driver (mode 0 = STA+AP). */
    aic_wifi_deinit(0);

    /* Vendor SDIO pre-deinit. */
    aic_sdio_host_predeinit();

    /* Release SDIO transport. */
    im_msc_device_sdio_deinit(&s_sdio);

    /* Power off and release GPIOs. */
    im_wireless_power_off();
    im_wireless_power_deinit();

    /* Reset driver state. */
    s_driver_cb = NULL;
    g_wifi_init_done = 0;
    g_scan_results_valid = 0;

    IM_LOGI("[aic] AIC8800 driver deinit complete");
    return IM_OK;
}

/* --------------------------------------------------------------------------
 *  Forward declaration for drv_init (defined after ops table)
 * -------------------------------------------------------------------------- */

extern error_code_t im_wifi_aic8800_drv_init(void);

/* --------------------------------------------------------------------------
 *  Ops: netif_get
 * -------------------------------------------------------------------------- */

/**
 * @brief Return the vendor-owned lwIP netif once it has been registered.
 *
 * AIC's closed source STA path registers its netif during join.  The adapter
 * adopts slot 0 after driver initialization, so that same slot must be reused
 * when wlan_start_sta() calls aicwf_net_if_add().
 */
static struct netif *aic_netif_get(void)
{
    struct netif *nif = (struct netif *)aicwf_net_if_get(0U);

    if ((nif != NULL) && (nif->num >= 1)) {
        return nif;
    }
    return NULL;
}

/* --------------------------------------------------------------------------
 *  Ops table and factory function
 * -------------------------------------------------------------------------- */

static struct im_wireless_ops aic_wireless_ops = {
    .get_init_status    = aic_get_init_status,
    .get_rssi           = aic_get_rssi,
    .get_link_info      = aic_get_link_info,
    .mode_set           = aic_mode_set,
    .scan               = aic_scan,
    .scan_result_report = aic_scan_results_report,
    .get_scan_info      = aic_get_scan_info,
    .join_ap            = aic_join_ap,
    .disconnect         = aic_disconnect,
    .start_ap           = aic_start_ap,
    .stop_ap            = aic_stop_ap,
    .register_callback  = driver_register_callback,
    .drv_init           = im_wifi_aic8800_drv_init,
    .drv_deinit         = im_wifi_aic8800_drv_deinit,
    .netif_get          = aic_netif_get,
};

/**
 * @brief Return the AIC8800 implementation of the wireless operations table.
 *
 * @return Pointer to a statically allocated ops table (always valid).
 */
const struct im_wireless_ops *im_wireless_ops_get(void)
{
    return &aic_wireless_ops;
}

/* --------------------------------------------------------------------------
 *  Internal: poll for WiFi init completion
 * -------------------------------------------------------------------------- */

/**
 * @brief Poll GetWiFiInitStat() until the driver is ready.
 *
 * Blocks for up to @ref AIC_WIFI_INIT_TIMEOUT_MS.  Once the init
 * status is set, MAC address initialization is performed.
 *
 * @return IM_OK on success, otherwise an error code.
 */
static error_code_t aic_wait_for_init(void)
{
    int elapsed_ms;

    for (elapsed_ms = 0; elapsed_ms < AIC_WIFI_INIT_TIMEOUT_MS;
         elapsed_ms += AIC_WIFI_INIT_POLL_MS) {
        if (GetWiFiInitStat()) {
            if (aic_wifi_init_mac() < 0) {
                IM_LOGE("[aic] MAC init failed");
                return IM_ERR_HARDWARE;
            }
            return IM_OK;
        }
        os_msleep(AIC_WIFI_INIT_POLL_MS);
    }

    IM_LOGE("[aic] WiFi init timed out after %d ms",
            AIC_WIFI_INIT_TIMEOUT_MS);
    return IM_ERR_TIMEOUT;
}

/* --------------------------------------------------------------------------
 *  Init / deinit
 * -------------------------------------------------------------------------- */

/**
 * @brief SDIO device registration and probe.
 *
 * Handles power-on, SDIO driver registration, card enumeration,
 * bus probe, and vendor WiFi driver initialization.
 *
 * @return IM_OK on success, otherwise an error code.
 */
static error_code_t aic_sdio_device_register_init(void)
{
    int ret;

    /* 1. Power on the device. */
    ret = (int)im_wireless_power_on();
    if (ret != IM_OK) {
        IM_LOGE("[aic] power on failed: %d", ret);
        return IM_ERR_HARDWARE;
    }

    /* 2. Register AIC's SDIO driver callbacks. */
    ret = aicwf_sdio_drv_register();
    if (ret < 0) {
        IM_LOGE("[aic] SDIO driver register failed: %d", ret);
        goto power_off;
    }

    /* 3. Bind to the started MSC0 SDIO device and probe the AIC bus. */
    s_sdio.bus_number = CONFIG_WIRELESS_AIC8800_BUSNUM;
    ret = (int)im_msc_device_sdio_init(&s_sdio);
    if (ret != 0) {
        IM_LOGE("[aic] SDIO transport init failed: %d", ret);
        goto power_off;
    }

    ret = sdio_bus_probe(s_sdio.card);
    if (ret < 0) {
        IM_LOGE("[aic] SDIO bus probe failed: %d", ret);
        goto sdio_deinit;
    }

    /* 4. Start the vendor WiFi driver task. */
    wifi_driver_init();

    /* 5. Wait for the driver to complete its init sequence. */
    ret = (int)aic_wait_for_init();
    if (ret != 0) {
        IM_LOGE("[aic] WiFi driver init failed: %d", ret);
        return (error_code_t)ret;
    }

    /* 6. Reserve and register STA netif slot 0.  wlan_start_sta() in the
     * vendor library calls aicwf_net_if_add() again; the platform netif
     * layer reuses this slot by matching the vendor VIF. */
    {
        net_if_t sta_netif = aicwf_net_if_get(0U);

        if (sta_netif != NULL) {
            ret = aicwf_net_if_add(&sta_netif, NULL, NULL, NULL,
                                   aic_get_fhost_default_vif());
            if (ret != 0) {
                IM_LOGW("[aic] STA netif add failed: %d", ret);
            }
        }
    }

    g_aic_wifi_event_cb = aic_event_notify;
    app_wlan_sta_status_notify_set(aic_sta_status_notify);
    (void)aicwf_rtos_timer_create(&s_sta_connect_timer, "sta_conn");

    os_mutex_init(&s_join_lock);
    (void)os_semaphore_init(&s_join_sema, 0);
    s_join_seq = 0;
    s_join_done_seq = 0;
    s_join_stop = 0;
    s_join_thread = os_thread_create("aic_join", AIC_WIFI_JOIN_THREAD_STACK,
                                     aic_join_worker, NULL);
    if (s_join_thread == NULL) {
        IM_LOGE("[aic] join worker create failed");
        os_mutex_uninit(&s_join_lock);
        os_semaphore_uninit(&s_join_sema);
        app_wlan_sta_status_notify_set(NULL);
        ret = (int)IM_ERR_BUSY;
        goto sdio_deinit;
    }

    g_wifi_init_done = 1;
    IM_LOGI("[aic] AIC8800 WiFi driver ready");
    return IM_OK;

sdio_deinit:
    (void)im_msc_device_sdio_deinit(&s_sdio);
power_off:
    im_wireless_power_off();
    return ret;
}

/* --------------------------------------------------------------------------
 *  Main init entry point (called from external device init context)
 * -------------------------------------------------------------------------- */

/**
 * @brief Initialize the AIC8800 power, SDIO transport, and WiFi driver.
 *
 * This function blocks for up to 10 seconds while the AIC initialization
 * task starts.  It is called from the SDK external-device initialization
 * context.
 *
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_wifi_aic8800_drv_init(void)
{
    int ret;

    /* Optional: vendor platform init (disables host power control). */
    aic_platform_init();

    /* Guard against double-init. */
    if (g_wifi_init_done) {
        return IM_OK;
    }

    /* Register SDIO device and initialize the vendor driver. */
    ret = (int)aic_sdio_device_register_init();
    if (ret != 0) {
        IM_LOGE("[aic] SDIO device init failed: %d", ret);
        im_wireless_power_deinit();
        return (error_code_t)ret;
    }

#if defined(CONFIG_WIRELESS_AIC8800_BLE)
    /* The vendor driver has loaded the BT patch and owns the SDIO mailbox by
     * now, so the BLE backend can publish its ops table. */
    if (im_ble_aic8800_register() != IM_OK) {
        IM_LOGE("[aic] BLE backend registration failed");
    }
#endif

    IM_LOGI("[aic] AIC8800 driver init complete");
    return IM_OK;
}
