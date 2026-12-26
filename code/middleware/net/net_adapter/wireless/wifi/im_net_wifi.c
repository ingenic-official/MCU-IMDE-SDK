/**
 * @file im_net_wifi.c
 * @brief lwIP WiFi netif adapter — bridges im_wireless_ops_t to an lwIP netif.
 *
 * This adapter:
 *  - Adopts the vendor-owned lwIP netif (type IM_NETIF_TYPE_WIFI)
 *  - Delegates scan / connect / disconnect / AP to im_wireless_ops_get()
 *  - Translates im_wireless_driver_event_t → im_net_event_t + im_net_wifi_event_t
 *  - Post-processes scan results (RSSI filter, SSID dedup, alpha sort)
 *  - Manages the link-state machine: RESET → READY → STARTED → LINK_UP → GOT_IP
 *  - Supports static IPv4 and DHCP via the net_adapter Kconfig
 */

#include "im_net_wifi.h"

#include <stdlib.h>
#include <string.h>

#include "im_check.h"
#include "im_config.h"
#include "im_log.h"
#include "im_net_common.h"
#include "irqflags.h"
#include "lwip/dhcp.h"
#include "lwip/etharp.h"
#include "lwip/netifapi.h"
#include "lwip/pbuf.h"
#if LWIP_IPV6
#include "lwip/ethip6.h"
#endif
#include "devices/wireless/im_wireless.h"
#include "metric/im_netif_metric.h"
#include "netif/ethernet.h"
#include "os/thread.h"
#include "os/thread_waiter.h"
#include "im_msc_device.h"

/* --------------------------------------------------------------------------
 *  Constants
 * -------------------------------------------------------------------------- */

#define IM_NET_WIFI_MAC_ADDR_SIZE           6U
#define IM_NET_WIFI_HOSTNAME                "wifi"
#define IM_NET_WIFI_MAX_SCAN_RESULTS        64
#define IM_NET_WIFI_RSSI_DROP_THRESHOLD     (-85)
#define IM_NET_WIFI_WORK_THREAD_STACK       4096U
#define IM_NET_WIFI_WORK_TIMEOUT_MS         1000U
#define IM_NET_WIFI_NETIF_WAIT_TIMEOUT_MS   5000U
#define IM_NET_WIFI_NETIF_POLL_INTERVAL_MS  10U

/** Events that wake the work thread. */
#define IM_NET_WIFI_SERVICE_WAKE_EVENTS                   \
    (IM_NET_EVENT_LINK_UP | IM_NET_EVENT_LINK_DOWN |       \
     IM_NET_EVENT_GOT_IPV4 | IM_NET_EVENT_LOST_IPV4 |      \
     IM_NET_WIFI_EVENT_SCAN_DONE |                          \
     IM_NET_WIFI_EVENT_CONNECT_SUCCESS |                    \
     IM_NET_WIFI_EVENT_CONNECT_FAILED |                     \
     IM_NET_WIFI_EVENT_DISCONNECTED |                       \
     IM_NET_WIFI_EVENT_AP_STARTED |                         \
     IM_NET_WIFI_EVENT_AP_STOPPED)

/* --------------------------------------------------------------------------
 *  Kconfig defaults
 * -------------------------------------------------------------------------- */

#ifndef CONFIG_MIDDLEWARE_NET_ADAPTER_WIFI_IPADDR
#define CONFIG_MIDDLEWARE_NET_ADAPTER_WIFI_IPADDR "192.168.0.2"
#endif
#ifndef CONFIG_MIDDLEWARE_NET_ADAPTER_WIFI_GWADDR
#define CONFIG_MIDDLEWARE_NET_ADAPTER_WIFI_GWADDR "192.168.0.1"
#endif
#ifndef CONFIG_MIDDLEWARE_NET_ADAPTER_WIFI_NETMASK
#define CONFIG_MIDDLEWARE_NET_ADAPTER_WIFI_NETMASK "255.255.255.0"
#endif
#ifndef CONFIG_MIDDLEWARE_NET_ADAPTER_WIFI_DNS1
#define CONFIG_MIDDLEWARE_NET_ADAPTER_WIFI_DNS1 "0.0.0.0"
#endif
#ifndef CONFIG_MIDDLEWARE_NET_ADAPTER_WIFI_DNS2
#define CONFIG_MIDDLEWARE_NET_ADAPTER_WIFI_DNS2 "0.0.0.0"
#endif

/* --------------------------------------------------------------------------
 *  Work-thread state
 * -------------------------------------------------------------------------- */

typedef enum {
    IM_NET_WIFI_THREAD_STOPPED = 0,
    IM_NET_WIFI_THREAD_RUNNING,
    IM_NET_WIFI_THREAD_EXIT_REQUESTED,
} im_net_wifi_thread_state_t;

/* --------------------------------------------------------------------------
 *  Init state tracking
 * -------------------------------------------------------------------------- */

typedef struct {
    bool all_initialized;
    bool driver_initialized;
    bool netif_added;
    bool dhcp_started;
    bool has_ipv4_addr;
    bool has_ipv6_addr;
} im_net_wifi_init_state_t;

/* --------------------------------------------------------------------------
 *  Adapter context
 * -------------------------------------------------------------------------- */

struct im_net_wifi {
    /** lwIP netif owned by the vendor driver, adopted by this adapter. */
    struct netif *netif;
    /** Adapter configuration (type, metric, IP, hostname). */
    im_net_config_t config;
    /** Current link state. */
    im_net_link_state_t link_state;

    /** Cached scan results (post-processed). */
    im_net_wifi_scan_result_t scan_results[IM_NET_WIFI_MAX_SCAN_RESULTS];
    /** Number of valid entries in scan_results. */
    int scan_result_count;

    /** Cached link information. */
    im_net_wifi_link_info_t link_info;

    /** Current WiFi operating mode. */
    im_wireless_mode_t mode;

    /** MAC address. */
    uint8_t mac_addr[IM_NET_WIFI_MAC_ADDR_SIZE];

    /** Work thread handle. */
    thread_ptr_t work_thread;
    /** Work thread waiter. */
    thread_waiter_t waiter;

    /** Application event callback. */
    im_net_wifi_event_callback_t event_callback;
    /** User data for event_callback. */
    void *event_user_data;

    /** Pending events (posted from driver callback, dispatched by work thread). */
    uint32_t pending_events;

    /** Connected state (tracked from driver events). */
    bool connected;

    /** Number of completed scans, bumped from the driver event context. */
    uint32_t scan_done_count;
};

/* --------------------------------------------------------------------------
 *  Singleton
 * -------------------------------------------------------------------------- */

static im_net_wifi_t s_wifi;
static im_net_wifi_init_state_t s_init_state;
static im_net_wifi_thread_state_t s_thread_state;

/* --------------------------------------------------------------------------
 *  Forward declarations
 * -------------------------------------------------------------------------- */

static void im_net_wifi_init_state_reset(void);
static void im_net_wifi_driver_callback(im_wireless_driver_event_t event,
                                        void *data);
static error_code_t im_net_wifi_ip_start(im_net_wifi_t *wifi);
static void im_net_wifi_ip_stop(im_net_wifi_t *wifi);

/* --------------------------------------------------------------------------
 *  Init state helpers
 * -------------------------------------------------------------------------- */

static void im_net_wifi_init_state_reset(void)
{
    (void)memset(&s_init_state, 0, sizeof(s_init_state));
}

/* --------------------------------------------------------------------------
 *  Event helpers
 * -------------------------------------------------------------------------- */

static void im_net_wifi_event_dispatch(im_net_wifi_t *wifi, uint32_t events)
{
    if ((wifi != NULL) && (events != IM_NET_EVENT_NONE) &&
        (wifi->event_callback != NULL)) {
        wifi->event_callback(wifi, events, wifi->event_user_data);
    }
}

static void im_net_wifi_event_pending_set(im_net_wifi_t *wifi, uint32_t events)
{
    irq_flags_t flags;

    if ((wifi == NULL) || (events == IM_NET_EVENT_NONE)) {
        return;
    }

    local_irq_save(flags);
    wifi->pending_events |= events;
    local_irq_restore(flags);
}

static uint32_t im_net_wifi_event_pending_get(im_net_wifi_t *wifi)
{
    irq_flags_t flags;
    uint32_t events;

    if (wifi == NULL) {
        return IM_NET_EVENT_NONE;
    }

    local_irq_save(flags);
    events = wifi->pending_events;
    wifi->pending_events = IM_NET_EVENT_NONE;
    local_irq_restore(flags);

    return events;
}

/* --------------------------------------------------------------------------
 *  Link state machine
 * -------------------------------------------------------------------------- */

static void im_net_wifi_state_update(im_net_wifi_t *wifi)
{
    if (wifi == NULL) {
        return;
    }

    if (!s_init_state.netif_added) {
        wifi->link_state = IM_NET_LINK_STATE_RESET;
    } else if (!netif_is_up(wifi->netif)) {
        wifi->link_state = IM_NET_LINK_STATE_READY;
    } else if (!wifi->connected) {
        wifi->link_state = IM_NET_LINK_STATE_LINK_DOWN;
    } else if (im_net_has_ip4_addr(wifi->netif)) {
        wifi->link_state = IM_NET_LINK_STATE_GOT_IP;
    } else {
        wifi->link_state = IM_NET_LINK_STATE_LINK_UP;
    }
}

/* --------------------------------------------------------------------------
 *  Driver event callback (called from wireless driver context)
 * -------------------------------------------------------------------------- */

static void im_net_wifi_driver_callback(im_wireless_driver_event_t event,
                                        void *data)
{
    im_net_wifi_t *wifi = &s_wifi;
    uint32_t events = IM_NET_EVENT_NONE;
    irq_flags_t flags;

    (void)data;

    /* AP and STA share the SKW6621 VIF 0.  During AP startup the vendor stack
     * reports the hostapd BSS transition through the STA event channel;
     * exposing it would mark the AP netif associated and start a DHCP client.
     *
     * This is the only barrier against that -- the vendor driver forwards
     * every event unconditionally -- so do not remove or narrow it.
     *
     * SCAN_COMPLETE is deliberately not filtered: a scan can be issued while
     * in AP mode (im_net_wifi_scan() is not mode-gated) and must still
     * complete. */
    if (wifi->mode == IM_WIRELESS_MODE_AP) {
        if ((event == IM_WIRELESS_DRV_EVENT_CONNECT_SUCCESS) ||
            (event == IM_WIRELESS_DRV_EVENT_CONNECT_FAILED) ||
            (event == IM_WIRELESS_DRV_EVENT_DISCONNECTED)) {
            return;
        }
    }

    switch (event) {
    case IM_WIRELESS_DRV_EVENT_SCAN_COMPLETE:
        local_irq_save(flags);
        wifi->scan_done_count++;
        local_irq_restore(flags);
        events = IM_NET_WIFI_EVENT_SCAN_DONE;
        break;
    case IM_WIRELESS_DRV_EVENT_CONNECT_SUCCESS:
        if (!wifi->connected) {
            wifi->connected = true;
            wifi->link_info.associated = true;
            (void)netifapi_netif_set_link_up(wifi->netif);
            events = IM_NET_WIFI_EVENT_CONNECT_SUCCESS | IM_NET_EVENT_LINK_UP;
            im_netif_metric_update_default();
        }
        break;
    case IM_WIRELESS_DRV_EVENT_CONNECT_FAILED:
        events = IM_NET_WIFI_EVENT_CONNECT_FAILED;
        break;
    case IM_WIRELESS_DRV_EVENT_DISCONNECTED:
        if (wifi->connected) {
            wifi->connected = false;
            wifi->link_info.associated = false;
            (void)netifapi_netif_set_link_down(wifi->netif);
            events = IM_NET_WIFI_EVENT_DISCONNECTED | IM_NET_EVENT_LINK_DOWN;
            im_netif_metric_update_default();
        }
        break;
    default:
        break;
    }

    im_net_wifi_event_pending_set(wifi, events);
    if ((events & IM_NET_WIFI_SERVICE_WAKE_EVENTS) != 0U) {
        os_thread_waiter_wakeup(&wifi->waiter);
    }
}

/**
 * @brief Forward the middleware event callback to the vendor driver.
 *
 * The vendor driver invokes this callback from its event context when
 * asynchronous events occur.  NULL unregisters the callback.
 */
static void im_net_wifi_driver_callback_set(im_wireless_driver_callback_t cb)
{
    const struct im_wireless_ops *ops = im_wireless_ops_get();

    if ((ops != NULL) && (ops->register_callback != NULL)) {
        ops->register_callback(cb);
    }
}

/* --------------------------------------------------------------------------
 *  Scan post-processing
 * -------------------------------------------------------------------------- */

/**
 * @brief Compare two scan results by SSID (for qsort).
 */
static int im_net_wifi_scan_ssid_compare(const void *a, const void *b)
{
    const im_net_wifi_scan_result_t *ra = (const im_net_wifi_scan_result_t *)a;
    const im_net_wifi_scan_result_t *rb = (const im_net_wifi_scan_result_t *)b;

    return strncmp(ra->ssid, rb->ssid, sizeof(ra->ssid));
}

/**
 * @brief Post-process raw scan results: RSSI filter, SSID dedup, alpha sort.
 *
 * Modifies @p results in place and updates @p count.
 */
static void im_net_wifi_scan_post_process(im_net_wifi_scan_result_t *results,
                                          int *count)
{
    int read_idx;
    int write_idx;
    bool dropped[IM_NET_WIFI_MAX_SCAN_RESULTS];

    if ((results == NULL) || (count == NULL) || (*count <= 0)) {
        return;
    }

    (void)memset(dropped, 0, sizeof(dropped));

    /* Pass 1: Drop entries with RSSI below threshold, empty SSID, or all-zero BSSID. */
    for (read_idx = 0; read_idx < *count; read_idx++) {
        im_net_wifi_scan_result_t *entry = &results[read_idx];
        bool all_zero_bssid = true;
        int b;

        if (entry->rssi <= IM_NET_WIFI_RSSI_DROP_THRESHOLD) {
            dropped[read_idx] = true;
            continue;
        }
        if (entry->ssid[0] == '\0') {
            dropped[read_idx] = true;
            continue;
        }
        for (b = 0; b < 6; b++) {
            if (entry->bssid[b] != 0U) {
                all_zero_bssid = false;
                break;
            }
        }
        if (all_zero_bssid) {
            dropped[read_idx] = true;
        }
    }

    /* Compact: remove dropped entries. */
    write_idx = 0;
    for (read_idx = 0; read_idx < *count; read_idx++) {
        if (!dropped[read_idx]) {
            if (write_idx != read_idx) {
                results[write_idx] = results[read_idx];
            }
            write_idx++;
        }
    }
    *count = write_idx;

    /* Pass 2: SSID dedup — keep strongest RSSI.  Reuse dropped[] as a
     * fresh dedup flag indexed by the compacted result positions. */
    (void)memset(dropped, 0, sizeof(dropped));
    for (read_idx = 0; read_idx < *count; read_idx++) {
        int cmp_idx;

        if (dropped[read_idx]) {
            continue;
        }
        for (cmp_idx = read_idx + 1; cmp_idx < *count; cmp_idx++) {
            if (dropped[cmp_idx]) {
                continue;
            }
            if (strncmp(results[read_idx].ssid, results[cmp_idx].ssid,
                        sizeof(results[read_idx].ssid)) == 0) {
                if (results[cmp_idx].rssi > results[read_idx].rssi) {
                    dropped[read_idx] = true;
                    break;
                } else {
                    dropped[cmp_idx] = true;
                }
            }
        }
    }

    write_idx = 0;
    for (read_idx = 0; read_idx < *count; read_idx++) {
        if (!dropped[read_idx]) {
            if (write_idx != read_idx) {
                results[write_idx] = results[read_idx];
            }
            write_idx++;
        }
    }
    *count = write_idx;

    /* Pass 3: Alphabetical sort by SSID. */
    if (*count > 1) {
        qsort(results, (size_t)(*count), sizeof(results[0]),
              im_net_wifi_scan_ssid_compare);
    }
}

/* --------------------------------------------------------------------------
 *  Work thread
 * -------------------------------------------------------------------------- */

static error_code_t im_net_wifi_process(im_net_wifi_t *wifi)
{
    uint32_t events;

    IM_PARAM_CHECK(wifi != NULL);
    IM_PARAM_CHECK(s_init_state.netif_added);

    events = im_net_wifi_event_pending_get(wifi);

    /* Sample the netif even on an otherwise idle tick: a DHCP lease produces
     * no driver event, so sampling only alongside a pending event would miss
     * GOT_IPV4 until something else woke this thread. The work thread times
     * out every IM_NET_WIFI_WORK_TIMEOUT_MS, which is what drives this. */
    im_net_ip_event_update(wifi->netif,
                           &s_init_state.has_ipv4_addr,
                           &s_init_state.has_ipv6_addr,
                           &events);

    if (events == IM_NET_EVENT_NONE) {
        return IM_OK;
    }

    if ((events & IM_NET_WIFI_EVENT_CONNECT_SUCCESS) != 0U) {
        (void)im_net_wifi_ip_start(wifi);
    }
    if ((events & (IM_NET_WIFI_EVENT_DISCONNECTED |
                   IM_NET_WIFI_EVENT_CONNECT_FAILED)) != 0U) {
        im_net_wifi_ip_stop(wifi);
    }

    if ((events & (IM_NET_EVENT_GOT_IPV4 | IM_NET_EVENT_GOT_IPV6)) != 0U) {
        IM_LOGI("wifi got ip");
    }
    im_net_wifi_state_update(wifi);
    im_net_wifi_event_dispatch(wifi, events);

    return IM_OK;
}

static void im_net_wifi_work_thread(void *data)
{
    im_net_wifi_t *wifi = (im_net_wifi_t *)data;

    while ((wifi != NULL) &&
           (s_thread_state == IM_NET_WIFI_THREAD_RUNNING)) {
        (void)im_net_wifi_process(wifi);
        (void)os_thread_waiter_wait_timeout(&wifi->waiter,
                                         IM_NET_WIFI_WORK_TIMEOUT_MS);
    }

    s_thread_state = IM_NET_WIFI_THREAD_STOPPED;
}

static void im_net_wifi_thread_stop(im_net_wifi_t *wifi)
{
    if (wifi == NULL) {
        return;
    }

    if (wifi->work_thread == NULL) {
        s_thread_state = IM_NET_WIFI_THREAD_STOPPED;
        return;
    }

    s_thread_state = IM_NET_WIFI_THREAD_EXIT_REQUESTED;
    os_thread_waiter_wakeup(&wifi->waiter);
    (void)os_thread_join(wifi->work_thread, NULL);
    wifi->work_thread = NULL;
    s_thread_state = IM_NET_WIFI_THREAD_STOPPED;
}

static error_code_t im_net_wifi_work_thread_start(im_net_wifi_t *wifi)
{
    IM_PARAM_CHECK(wifi != NULL);

    if (wifi->work_thread != NULL) {
        return IM_OK;
    }

    os_thread_waiter_init(&wifi->waiter);
    s_thread_state = IM_NET_WIFI_THREAD_RUNNING;
    wifi->work_thread = os_thread_create("wifi",
                                      IM_NET_WIFI_WORK_THREAD_STACK,
                                      im_net_wifi_work_thread, wifi);
    if (wifi->work_thread == NULL) {
        s_thread_state = IM_NET_WIFI_THREAD_STOPPED;
        return IM_ERR_BUSY;
    }

    return IM_OK;
}

/* --------------------------------------------------------------------------
 *  DHCP helpers
 * -------------------------------------------------------------------------- */

static error_code_t im_net_wifi_ip_start(im_net_wifi_t *wifi)
{
    err_t err;

    if ((wifi == NULL) || (wifi->netif == NULL)) {
        return IM_ERR_NOT_READY;
    }
    if (s_init_state.dhcp_started) {
        return IM_OK;
    }

    /* AP startup can generate a vendor "connected" event on the same VIF.
     * That event belongs to hostapd and must not start the STA DHCP client. */
    if (wifi->mode != IM_WIRELESS_MODE_STA) {
        return IM_OK;
    }

    if (wifi->config.ipv4.ip_mode == IM_NETIF_IP_MODE_DHCP) {
        err = netifapi_dhcp_start(wifi->netif);
        if (err != ERR_OK) {
            return IM_ERR_NOT_READY;
        }
        s_init_state.dhcp_started = true;
        IM_LOGI("wifi dhcp started");
    }

    return IM_OK;
}

static void im_net_wifi_ip_stop(im_net_wifi_t *wifi)
{
    if ((wifi != NULL) && s_init_state.dhcp_started) {
        (void)netifapi_dhcp_release_and_stop(wifi->netif);
        s_init_state.dhcp_started = false;
    }
}

static void im_net_wifi_ip_clear(im_net_wifi_t *wifi)
{
    ip4_addr_t any;

    if ((wifi == NULL) || (wifi->netif == NULL)) {
        return;
    }

    ip4_addr_set_zero(&any);
    (void)netifapi_netif_set_addr(wifi->netif, &any, &any, &any);
    s_init_state.has_ipv4_addr = false;
}

static void im_net_wifi_ip_static_apply(im_net_wifi_t *wifi)
{
    ip4_addr_t ipaddr;
    ip4_addr_t netmask;
    ip4_addr_t gateway;

    if ((wifi == NULL) || (wifi->netif == NULL) ||
        (wifi->config.ipv4.ip_mode != IM_NETIF_IP_MODE_STATIC)) {
        return;
    }

    im_net_ip_config_set(&wifi->config, &ipaddr, &netmask, &gateway);
    (void)netifapi_netif_set_addr(wifi->netif, &ipaddr, &netmask, &gateway);
    s_init_state.has_ipv4_addr = im_net_has_ip4_addr(wifi->netif);
}

/* --------------------------------------------------------------------------
 *  MAC address
 * -------------------------------------------------------------------------- */

static void im_net_wifi_mac_addr_generate(im_net_wifi_t *wifi)
{
    /* Use a locally-administered unicast MAC: 02:00:00:00:00:01 */
    (void)memset(wifi->mac_addr, 0, sizeof(wifi->mac_addr));
    wifi->mac_addr[0] = 0x02U;
    wifi->mac_addr[5] = 0x01U;
}

/* --------------------------------------------------------------------------
 *  Configuration
 * -------------------------------------------------------------------------- */

static void im_net_wifi_config_set(im_net_wifi_t *wifi)
{
    if (wifi == NULL) {
        return;
    }

    (void)memset(&wifi->config, 0, sizeof(wifi->config));
    wifi->config.type = IM_NETIF_TYPE_WIFI;
    wifi->config.metric = IM_NETIF_METRIC_WIFI;
    wifi->config.set_default = true;
    wifi->config.hostname = IM_NET_WIFI_HOSTNAME;

#if defined(CONFIG_MIDDLEWARE_NET_ADAPTER_WIFI_STATIC_IP)
    wifi->config.ipv4.ip_mode = IM_NETIF_IP_MODE_STATIC;
    (void)im_net_ipv4_parse(CONFIG_MIDDLEWARE_NET_ADAPTER_WIFI_IPADDR,
                            &wifi->config.ipv4.addr);
    (void)im_net_ipv4_parse(CONFIG_MIDDLEWARE_NET_ADAPTER_WIFI_GWADDR,
                            &wifi->config.ipv4.gateway);
    (void)im_net_ipv4_parse(CONFIG_MIDDLEWARE_NET_ADAPTER_WIFI_NETMASK,
                            &wifi->config.ipv4.netmask);
#elif defined(CONFIG_MIDDLEWARE_NET_ADAPTER_WIFI_DHCP)
    wifi->config.ipv4.ip_mode = IM_NETIF_IP_MODE_DHCP;
#else
    wifi->config.ipv4.ip_mode = IM_NETIF_IP_MODE_STATIC;
    (void)im_net_ipv4_parse(CONFIG_MIDDLEWARE_NET_ADAPTER_WIFI_IPADDR,
                            &wifi->config.ipv4.addr);
    (void)im_net_ipv4_parse(CONFIG_MIDDLEWARE_NET_ADAPTER_WIFI_GWADDR,
                            &wifi->config.ipv4.gateway);
    (void)im_net_ipv4_parse(CONFIG_MIDDLEWARE_NET_ADAPTER_WIFI_NETMASK,
                            &wifi->config.ipv4.netmask);
#endif

    (void)im_net_ipv4_parse(CONFIG_MIDDLEWARE_NET_ADAPTER_WIFI_DNS1,
                            &wifi->config.ipv4.dns1);
    (void)im_net_ipv4_parse(CONFIG_MIDDLEWARE_NET_ADAPTER_WIFI_DNS2,
                            &wifi->config.ipv4.dns2);
}

/* --------------------------------------------------------------------------
 *  lwIP netif lifecycle
 * -------------------------------------------------------------------------- */

static struct netif *im_net_wifi_vendor_netif_wait(const struct im_wireless_ops *ops)
{
    uint32_t elapsed_ms = 0U;

    while (elapsed_ms < IM_NET_WIFI_NETIF_WAIT_TIMEOUT_MS) {
        struct netif *netif = ops->netif_get();

        if (netif != NULL) {
            return netif;
        }
        (void)usleep(IM_NET_WIFI_NETIF_POLL_INTERVAL_MS * 1000U);
        elapsed_ms += IM_NET_WIFI_NETIF_POLL_INTERVAL_MS;
    }

    return NULL;
}

static error_code_t im_net_wifi_lwip_init(im_net_wifi_t *wifi)
{
    const struct im_wireless_ops *ops;
    const im_net_config_t *config;
    ip4_addr_t ipaddr;
    ip4_addr_t netmask;
    ip4_addr_t gateway;
    struct netif *netif;
    error_code_t ret;

    IM_PARAM_CHECK(wifi != NULL);

    config = &wifi->config;

    ret = im_net_lwip_core_init();
    if (ret != IM_OK) {
        return ret;
    }

    /* The vendor driver owns the lwIP netif; adopt it instead of creating a
     * duplicate.  The netif appears asynchronously once the vendor stack
     * brings up its STA interface, so wait for it. */
    ops = im_wireless_ops_get();
    if ((ops == NULL) || (ops->netif_get == NULL)) {
        IM_LOGE("wifi vendor netif getter unavailable");
        return IM_ERR_UNSUPPORTED;
    }
    netif = im_net_wifi_vendor_netif_wait(ops);
    if (netif == NULL) {
        IM_LOGE("wifi vendor netif did not appear");
        return IM_ERR_NOT_READY;
    }

    wifi->netif = netif;
    s_init_state.netif_added = true;

    im_net_dns_config_set(config);

    /* Static IPv4 is applied to the adopted netif; DHCP leaves the address
     * zero and starts the client later in im_net_wifi_ip_start(). */
    im_net_ip_config_set(config, &ipaddr, &netmask, &gateway);
    if (config->ipv4.ip_mode == IM_NETIF_IP_MODE_STATIC) {
        (void)netifapi_netif_set_addr(netif, &ipaddr, &netmask, &gateway);
    }

    s_init_state.has_ipv4_addr = im_net_has_ip4_addr(netif);
#if LWIP_IPV6
    (void)netifapi_netif_common(netif, im_net_ipv6_linklocal_init, NULL);
    s_init_state.has_ipv6_addr = im_net_has_ip6_addr(netif);
#endif

    ret = im_netif_metric_set(netif, config->type, config->metric);
    if (ret != IM_OK) {
        s_init_state.netif_added = false;
        wifi->netif = NULL;
        return ret;
    }

    if (config->set_default) {
        (void)netifapi_netif_set_default(netif);
    }

    return IM_OK;
}

/* --------------------------------------------------------------------------
 *  Public API — callbacks
 * -------------------------------------------------------------------------- */

error_code_t im_net_wifi_register_callback(im_net_wifi_event_callback_t callback,
                                           void *user_data)
{
    if (!s_init_state.all_initialized) {
        return IM_ERR_NOT_READY;
    }

    s_wifi.event_callback = callback;
    s_wifi.event_user_data = user_data;
    return IM_OK;
}

/* --------------------------------------------------------------------------
 *  Public API — status queries
 * -------------------------------------------------------------------------- */

error_code_t im_net_wifi_mac_addr_get(uint8_t *addr_out, uint32_t addr_size)
{
    IM_PARAM_CHECK(addr_out != NULL);
    IM_PARAM_CHECK(addr_size >= IM_NET_WIFI_MAC_ADDR_SIZE);

    if (!s_init_state.all_initialized) {
        return IM_ERR_NOT_READY;
    }

    if (s_wifi.netif != NULL) {
        (void)memcpy(addr_out, s_wifi.netif->hwaddr, IM_NET_WIFI_MAC_ADDR_SIZE);
    } else {
        (void)memcpy(addr_out, s_wifi.mac_addr, IM_NET_WIFI_MAC_ADDR_SIZE);
    }
    return IM_OK;
}

error_code_t im_net_wifi_ip_get(im_net_ipv4_addr_t *info_out)
{
    const im_net_wifi_t *wifi;

    IM_PARAM_CHECK(info_out != NULL);

    if (!s_init_state.all_initialized) {
        return IM_ERR_NOT_READY;
    }

    wifi = &s_wifi;
    info_out->ip_mode = wifi->config.ipv4.ip_mode;
    info_out->addr = im_net_ip4_to_u32(netif_ip4_addr(wifi->netif));
    info_out->netmask = im_net_ip4_to_u32(netif_ip4_netmask(wifi->netif));
    info_out->gateway = im_net_ip4_to_u32(netif_ip4_gw(wifi->netif));
    info_out->dns1 = wifi->config.ipv4.dns1;
    info_out->dns2 = wifi->config.ipv4.dns2;

    return IM_OK;
}

error_code_t im_net_wifi_ipv6_addr_get(im_net_ipv6_addr_t *addr_out,
                                       uint32_t addr_count,
                                       uint32_t *actual_count_out)
{
#if LWIP_IPV6
    const struct netif *netif;
    uint32_t copied = 0U;
    uint32_t i;

    IM_PARAM_CHECK(addr_out != NULL);
    IM_PARAM_CHECK(actual_count_out != NULL);
    IM_PARAM_CHECK(addr_count > 0U);

    if (!s_init_state.all_initialized) {
        return IM_ERR_NOT_READY;
    }

    netif = s_wifi.netif;
    for (i = 0U; (i < LWIP_IPV6_NUM_ADDRESSES) && (copied < addr_count); i++) {
        uint8_t state = netif_ip6_addr_state(netif, i);

        if (ip6_addr_isinvalid(state) || ip6_addr_isany(netif_ip6_addr(netif, i))) {
            continue;
        }

        /* Convert to network-byte-order bytes. */
        {
            const ip6_addr_t *addr6 = netif_ip6_addr(netif, i);
            uint32_t w;

            for (w = 0U; w < 4U; w++) {
                uint32_t value = lwip_htonl(addr6->addr[w]);

                addr_out[copied].addr[(w * 4U)]     = (uint8_t)((value >> 24U) & 0xFFU);
                addr_out[copied].addr[(w * 4U) + 1U] = (uint8_t)((value >> 16U) & 0xFFU);
                addr_out[copied].addr[(w * 4U) + 2U] = (uint8_t)((value >> 8U) & 0xFFU);
                addr_out[copied].addr[(w * 4U) + 3U] = (uint8_t)(value & 0xFFU);
            }
        }
        addr_out[copied].index = (uint8_t)i;
        addr_out[copied].state = IM_NET_IPV6_ADDR_STATE_VALID;
        copied++;
    }

    *actual_count_out = copied;
    return IM_OK;
#else
    (void)addr_out;
    (void)addr_count;
    (void)actual_count_out;
    return IM_ERR_UNSUPPORTED;
#endif
}

error_code_t im_net_wifi_link_state_get(im_net_wifi_link_info_t *info_out)
{
    IM_PARAM_CHECK(info_out != NULL);

    if (!s_init_state.all_initialized) {
        return IM_ERR_NOT_READY;
    }

    *info_out = s_wifi.link_info;
    info_out->state = s_wifi.link_state;
    return IM_OK;
}

int im_net_wifi_rssi_get(void)
{
    const struct im_wireless_ops *ops;

    if (!s_init_state.all_initialized) {
        return 0;
    }

    ops = im_wireless_ops_get();
    if ((ops == NULL) || (ops->get_rssi == NULL)) {
        return 0;
    }

    return ops->get_rssi();
}

int im_net_wifi_init_status_get(void)
{
    return s_init_state.all_initialized ? 1 : 0;
}

/* --------------------------------------------------------------------------
 *  Public API — WiFi operations
 * -------------------------------------------------------------------------- */

error_code_t im_net_wifi_mode_set(im_wireless_mode_t mode)
{
    const struct im_wireless_ops *ops;
    error_code_t ret;

    if (!s_init_state.all_initialized) {
        return IM_ERR_NOT_READY;
    }

    ops = im_wireless_ops_get();
    if ((ops == NULL) || (ops->mode_set == NULL)) {
        return IM_ERR_UNSUPPORTED;
    }

    ret = ops->mode_set(mode);
    if (ret == IM_OK) {
        if (mode != IM_WIRELESS_MODE_STA) {
            /* Drop any STA state before AP operation on the shared VIF. */
            im_net_wifi_ip_stop(&s_wifi);
            im_net_wifi_ip_clear(&s_wifi);
            s_wifi.connected = false;
            s_wifi.link_info.associated = false;
            if (s_wifi.netif != NULL) {
                (void)netifapi_netif_set_link_down(s_wifi.netif);
            }
            (void)im_net_wifi_event_pending_get(&s_wifi);
        } else if (s_wifi.mode != IM_WIRELESS_MODE_STA) {
            /* AP and STA share the SKW6621 netif.  Do not carry the AP
             * address into the next STA DHCP negotiation. */
            im_net_wifi_ip_stop(&s_wifi);
            im_net_wifi_ip_clear(&s_wifi);
            im_net_wifi_ip_static_apply(&s_wifi);
            s_wifi.connected = false;
            s_wifi.link_info.associated = false;
            if (s_wifi.netif != NULL) {
                (void)netifapi_netif_set_link_down(s_wifi.netif);
            }
        }
        s_wifi.mode = mode;
    }
    return ret;
}

error_code_t im_net_wifi_scan(void)
{
    const struct im_wireless_ops *ops;

    if (!s_init_state.all_initialized) {
        return IM_ERR_NOT_READY;
    }

    ops = im_wireless_ops_get();
    if ((ops == NULL) || (ops->scan == NULL)) {
        return IM_ERR_UNSUPPORTED;
    }

    return ops->scan();
}

uint32_t im_net_wifi_scan_done_count_get(void)
{
    irq_flags_t flags;
    uint32_t count;

    local_irq_save(flags);
    count = s_wifi.scan_done_count;
    local_irq_restore(flags);

    return count;
}

error_code_t im_net_wifi_scan_results_get(im_net_wifi_scan_result_t *results_out,
                                          int max_count, int *count_out)
{
    im_wireless_scan_result_t raw[IM_NET_WIFI_MAX_SCAN_RESULTS];
    const struct im_wireless_ops *ops;
    error_code_t status;
    int raw_count;
    int i;

    if (count_out != NULL) {
        *count_out = 0;
    }
    if ((results_out == NULL) || (count_out == NULL) || (max_count <= 0)) {
        return IM_ERR_INVALID_PARAM;
    }
    if (!s_init_state.all_initialized) {
        return IM_ERR_NOT_READY;
    }

    ops = im_wireless_ops_get();
    if ((ops == NULL) || (ops->get_scan_info == NULL)) {
        return IM_ERR_UNSUPPORTED;
    }

    /* Fetch every raw result before filtering and dedup.  Duplicate BSSIDs of
     * the same SSID must not consume the caller's quota, otherwise APs that
     * appear later in the vendor list disappear from the caller's max_count
     * window after the dedup pass. */
    status = ops->get_scan_info(raw, IM_NET_WIFI_MAX_SCAN_RESULTS, &raw_count);
    if (status != IM_OK) {
        s_wifi.scan_result_count = 0;
        return status;
    }
    if (raw_count == 0) {
        s_wifi.scan_result_count = 0;
        return IM_OK;
    }

    /* Convert to public format. */
    for (i = 0; (i < raw_count) && (i < IM_NET_WIFI_MAX_SCAN_RESULTS); i++) {
        im_net_wifi_scan_result_t *dst = &s_wifi.scan_results[i];

        (void)memcpy(dst->ssid, raw[i].ssid, sizeof(dst->ssid));
        dst->ssid[sizeof(dst->ssid) - 1] = '\0';
        (void)memcpy(dst->bssid, raw[i].bssid, sizeof(dst->bssid));
        dst->channel = raw[i].channel;
        dst->rssi = raw[i].rssi;
        dst->security = IM_NET_WIFI_SECURITY_OPEN; /* Raw results don't carry security info. */
    }
    s_wifi.scan_result_count = raw_count > IM_NET_WIFI_MAX_SCAN_RESULTS ? IM_NET_WIFI_MAX_SCAN_RESULTS : raw_count;

    /* Post-process: filter, dedup, sort. */
    im_net_wifi_scan_post_process(s_wifi.scan_results, &s_wifi.scan_result_count);

    /* Copy to caller buffer. */
    if (s_wifi.scan_result_count > max_count) {
        s_wifi.scan_result_count = max_count;
    }
    if (s_wifi.scan_result_count > 0) {
        (void)memcpy(results_out, s_wifi.scan_results,
                     (size_t)s_wifi.scan_result_count * sizeof(results_out[0]));
    }

    *count_out = s_wifi.scan_result_count;
    return IM_OK;
}

error_code_t im_net_wifi_connect(const char *ssid, const char *pwd,
                                 int channel)
{
    const struct im_wireless_ops *ops;
    error_code_t ret;

    IM_PARAM_CHECK(ssid != NULL);
    if (!s_init_state.all_initialized) {
        return IM_ERR_NOT_READY;
    }

    ops = im_wireless_ops_get();
    if ((ops == NULL) || (ops->join_ap == NULL)) {
        return IM_ERR_UNSUPPORTED;
    }

    /* Update cached link info. */
    s_wifi.link_info.ssid[0] = '\0';
    if (ssid != NULL) {
        (void)strncpy(s_wifi.link_info.ssid, ssid,
                      sizeof(s_wifi.link_info.ssid) - 1U);
    }
    (void)memset(s_wifi.link_info.bssid, 0, sizeof(s_wifi.link_info.bssid));
    s_wifi.link_info.channel = (uint8_t)channel;
    s_wifi.link_info.rssi = 0;

    ret = ops->join_ap(ssid, pwd, channel);
    if (ret != IM_OK) {
        im_net_wifi_driver_callback(IM_WIRELESS_DRV_EVENT_CONNECT_FAILED, NULL);
    }

    /* SKW SELECT_NETWORK is asynchronous.  DHCP is started only after the
     * CONNECT_SUCCESS driver event; for secured networks the driver delays it
     * until the EAPOL result makes the link usable. */
    return ret;
}

error_code_t im_net_wifi_disconnect(void)
{
    const struct im_wireless_ops *ops;
    error_code_t ret;

    if (!s_init_state.all_initialized) {
        return IM_ERR_NOT_READY;
    }

    ops = im_wireless_ops_get();
    if ((ops == NULL) || (ops->disconnect == NULL)) {
        return IM_ERR_UNSUPPORTED;
    }

    ret = ops->disconnect();
    im_net_wifi_driver_callback(IM_WIRELESS_DRV_EVENT_DISCONNECTED, NULL);
    return ret;
}

/* --------------------------------------------------------------------------
 *  Public API — lifecycle
 * -------------------------------------------------------------------------- */

error_code_t im_net_wifi_init(void)
{
    im_net_wifi_t *wifi = &s_wifi;
    const struct im_wireless_ops *ops;
    error_code_t ret;

    if (s_init_state.all_initialized) {
        return IM_OK;
    }

    (void)memset(wifi, 0, sizeof(*wifi));
    im_net_wifi_init_state_reset();

    im_net_wifi_config_set(wifi);
    im_net_wifi_mac_addr_generate(wifi);
    wifi->mode = IM_WIRELESS_MODE_STA;
    wifi->link_state = IM_NET_LINK_STATE_RESET;

    /* Get the vendor ops table. */
    ops = im_wireless_ops_get();
    if (ops == NULL) {
        IM_LOGE("wifi no wireless driver");
        return IM_ERR_NOT_READY;
    }

    /* The vendor driver creates its own lwIP netif from an asynchronous task;
     * we adopt it below rather than creating a second one. */
    ret = im_net_lwip_core_init();
    if (ret != IM_OK) {
        IM_LOGE("wifi lwIP core init failed: %d", (int)ret);
        return ret;
    }

    /* Initialize the vendor driver. */
    if (ops->drv_init != NULL) {
        ret = ops->drv_init();
        if (ret != IM_OK) {
            IM_LOGE("wifi driver init failed: %d", (int)ret);
            return ret;
        }
    }
    s_init_state.driver_initialized = true;

    ret = im_msc_device_start_all();
    if (ret != IM_OK) {
        IM_LOGE("board wifi: MSC start all failed ret=%d", (int)ret);
        goto fail;
    }

    /* Adopt the vendor lwIP netif. */
    ret = im_net_wifi_lwip_init(wifi);
    if (ret != IM_OK) {
        goto fail;
    }

    /* Register for driver events only after the netif has been adopted, so
     * an early vendor event cannot dereference a NULL netif or touch an
     * uninitialized waiter. */
    im_net_wifi_driver_callback_set(im_net_wifi_driver_callback);

    wifi->link_state = IM_NET_LINK_STATE_READY;
    s_init_state.all_initialized = true;
    IM_LOGI("wifi netif init ok");
    return IM_OK;

fail:
    im_net_wifi_driver_callback_set(NULL);
    if ((ops->drv_deinit != NULL) && s_init_state.driver_initialized) {
        (void)ops->drv_deinit();
        s_init_state.driver_initialized = false;
    }
    wifi->link_state = IM_NET_LINK_STATE_ERROR;
    return ret;
}

error_code_t im_net_wifi_deinit(void)
{
    im_net_wifi_t *wifi = &s_wifi;
    const struct im_wireless_ops *ops;
    error_code_t ret;

    if (!s_init_state.all_initialized) {
        return IM_OK;
    }

    ret = im_net_wifi_stop();
    if (ret != IM_OK) {
        return ret;
    }

    /* Unregister driver callback. */
    im_net_wifi_driver_callback_set(NULL);

    /* The vendor driver owns the netif; release our adoption of it. */
    if (s_init_state.netif_added) {
        (void)im_netif_metric_clear(wifi->netif);
        s_init_state.netif_added = false;
    }
    wifi->netif = NULL;

    /* Deinitialize the vendor driver. */
    ops = im_wireless_ops_get();
    ret = IM_OK;
    if ((ops != NULL) && (ops->drv_deinit != NULL) &&
        s_init_state.driver_initialized) {
        ret = ops->drv_deinit();
        s_init_state.driver_initialized = false;
    }

    if (ret == IM_OK) {
        wifi->link_state = IM_NET_LINK_STATE_RESET;
        im_net_wifi_init_state_reset();
    } else {
        wifi->link_state = IM_NET_LINK_STATE_ERROR;
        im_net_wifi_event_dispatch(wifi, IM_NET_EVENT_ERROR);
    }

    im_netif_metric_update_default();
    return ret;
}

error_code_t im_net_wifi_start(void)
{
    im_net_wifi_t *wifi = &s_wifi;
    error_code_t ret = IM_OK;
    uint32_t events = IM_NET_EVENT_NONE;

    if (!s_init_state.all_initialized) {
        ret = im_net_wifi_init();
        if (ret != IM_OK) {
            return ret;
        }
    }

    if (im_net_state_is_started(wifi->link_state)) {
        return IM_OK;
    }

    if (wifi->link_state != IM_NET_LINK_STATE_READY) {
        return IM_ERR_NOT_READY;
    }

    IM_PARAM_CHECK(s_init_state.netif_added);

    if (netifapi_netif_set_up(wifi->netif) != ERR_OK) {
        events |= IM_NET_EVENT_ERROR;
        ret = IM_ERR_IO;
        goto fail;
    }

    ret = im_net_wifi_work_thread_start(wifi);
    if (ret != IM_OK) {
        events |= IM_NET_EVENT_ERROR;
        goto fail;
    }

    /* DHCP waits for CONNECT_SUCCESS.  Starting it here sends DISCOVER
     * frames while AIC is still WIFI_MODE_UNKNOWN / "sta is not ready".
     * Static IPv4 was already programmed when the vendor netif was adopted. */

    wifi->link_state = IM_NET_LINK_STATE_STARTED;
    im_net_wifi_state_update(wifi);
    im_net_ip_event_update(wifi->netif,
                           &s_init_state.has_ipv4_addr,
                           &s_init_state.has_ipv6_addr,
                           &events);
    if ((events & (IM_NET_EVENT_GOT_IPV4 | IM_NET_EVENT_GOT_IPV6)) != 0U) {
        IM_LOGI("wifi got ip");
    }
    im_net_wifi_event_dispatch(wifi, events);
    events = IM_NET_EVENT_NONE;

    os_thread_waiter_wakeup(&wifi->waiter);
    return IM_OK;

fail:
    if ((events & IM_NET_EVENT_ERROR) == 0U) {
        events |= IM_NET_EVENT_ERROR;
    }
    im_net_wifi_event_dispatch(wifi, events);
    (void)im_net_wifi_stop();
    return ret;
}

error_code_t im_net_wifi_stop(void)
{
    im_net_wifi_t *wifi = &s_wifi;
    uint32_t events = IM_NET_EVENT_LINK_DOWN |
                      IM_NET_EVENT_LOST_IPV4 |
                      IM_NET_WIFI_EVENT_DISCONNECTED;

    if (!s_init_state.all_initialized) {
        return IM_OK;
    }

    if (wifi->link_state == IM_NET_LINK_STATE_READY) {
        return IM_OK;
    }

    im_net_wifi_thread_stop(wifi);
    im_net_wifi_ip_stop(wifi);
    (void)netifapi_netif_set_link_down(wifi->netif);
    (void)netifapi_netif_set_down(wifi->netif);

    if (s_init_state.has_ipv6_addr) {
        events |= IM_NET_EVENT_LOST_IPV6;
    }

    wifi->connected = false;
    wifi->link_info.associated = false;
    wifi->link_state = IM_NET_LINK_STATE_READY;
    s_init_state.has_ipv4_addr = false;
    s_init_state.has_ipv6_addr = false;
    im_netif_metric_update_default();
    im_net_wifi_event_dispatch(wifi, events);
    return IM_OK;
}

error_code_t im_net_wifi_ap_start(const im_wireless_ap_config_t *config)
{
    const struct im_wireless_ops *ops;
    error_code_t ret;

    IM_PARAM_CHECK(config != NULL);
    IM_PARAM_CHECK(config->ssid != NULL);
    if (!s_init_state.all_initialized) {
        return IM_ERR_NOT_READY;
    }

    if (s_wifi.mode != IM_WIRELESS_MODE_AP) {
        IM_LOGE("wifi ap_start requires AP mode");
        return IM_ERR_NOT_READY;
    }

    ops = im_wireless_ops_get();
    if ((ops == NULL) || (ops->start_ap == NULL)) {
        return IM_ERR_UNSUPPORTED;
    }

    ret = ops->start_ap(config);
    if (ret != IM_OK) {
        return ret;
    }

    /* im_net_wifi_mode_set() drops LINK_UP (and the address) when entering AP
     * mode, and the AP path reports no STA association event, so nothing
     * raises the link flag again.  lwIP's ip4_route() only uses an interface
     * that is both UP and LINK_UP: with LINK_UP clear, inbound traffic still
     * works (ip4_input checks only NETIF_FLAG_UP and the address, and the
     * vendor DHCP server sends via udp_sendto_if with an explicit netif), but
     * every routed egress - ping, DNS, TCP client - fails with ERR_RTE.
     * The driver owns the address and NETIF_FLAG_UP; the link flag is ours. */
    if (s_wifi.netif != NULL) {
        (void)netifapi_netif_set_link_up(s_wifi.netif);
    }
    im_netif_metric_update_default();

    return IM_OK;
}

error_code_t im_net_wifi_ap_stop(void)
{
    const struct im_wireless_ops *ops;
    error_code_t ret;

    if (!s_init_state.all_initialized) {
        return IM_ERR_NOT_READY;
    }

    ops = im_wireless_ops_get();
    if ((ops == NULL) || (ops->stop_ap == NULL)) {
        return IM_ERR_UNSUPPORTED;
    }

    ret = ops->stop_ap();
    if (ret == IM_OK) {
        /* The vendor AP DHCP server is separate from lwIP's STA DHCP client.
         * Clear the shared netif so a later STA operation cannot observe the
         * AP address as an already-acquired lease. */
        im_net_wifi_ip_stop(&s_wifi);
        im_net_wifi_ip_clear(&s_wifi);
        s_wifi.connected = false;
        s_wifi.link_info.associated = false;
        if (s_wifi.netif != NULL) {
            (void)netifapi_netif_set_link_down(s_wifi.netif);
        }
        s_wifi.link_state = IM_NET_LINK_STATE_READY;
        im_netif_metric_update_default();
        im_net_wifi_event_pending_get(&s_wifi);
    }

    return ret;
}

/* --------------------------------------------------------------------------
 *  Public API — WiFi Direct (P2P) operations
 * -------------------------------------------------------------------------- */

error_code_t im_net_wifi_p2p_set_config(const im_wireless_p2p_config_t *config)
{
    const struct im_wireless_ops *ops;

    IM_PARAM_CHECK(config != NULL);
    if (!s_init_state.all_initialized) {
        return IM_ERR_NOT_READY;
    }

    ops = im_wireless_ops_get();
    if ((ops == NULL) || (ops->p2p_set_config == NULL)) {
        return IM_ERR_UNSUPPORTED;
    }

    return ops->p2p_set_config(config);
}

error_code_t im_net_wifi_p2p_find(int timeout_sec, int social_only)
{
    const struct im_wireless_ops *ops;

    if (timeout_sec < 0) {
        return IM_ERR_INVALID_PARAM;
    }
    if (!s_init_state.all_initialized) {
        return IM_ERR_NOT_READY;
    }

    ops = im_wireless_ops_get();
    if ((ops == NULL) || (ops->p2p_find == NULL)) {
        return IM_ERR_UNSUPPORTED;
    }

    return ops->p2p_find(timeout_sec, social_only);
}

error_code_t im_net_wifi_p2p_stop_find(void)
{
    const struct im_wireless_ops *ops;

    if (!s_init_state.all_initialized) {
        return IM_ERR_NOT_READY;
    }

    ops = im_wireless_ops_get();
    if ((ops == NULL) || (ops->p2p_stop_find == NULL)) {
        return IM_ERR_UNSUPPORTED;
    }

    return ops->p2p_stop_find();
}

error_code_t im_net_wifi_p2p_listen(int timeout_sec)
{
    const struct im_wireless_ops *ops;

    if (timeout_sec < 0) {
        return IM_ERR_INVALID_PARAM;
    }
    if (!s_init_state.all_initialized) {
        return IM_ERR_NOT_READY;
    }

    ops = im_wireless_ops_get();
    if ((ops == NULL) || (ops->p2p_listen == NULL)) {
        return IM_ERR_UNSUPPORTED;
    }

    return ops->p2p_listen(timeout_sec);
}

error_code_t im_net_wifi_p2p_connect(
        const im_wireless_p2p_connect_params_t *params)
{
    const struct im_wireless_ops *ops;

    IM_PARAM_CHECK(params != NULL);
    if (!s_init_state.all_initialized) {
        return IM_ERR_NOT_READY;
    }

    ops = im_wireless_ops_get();
    if ((ops == NULL) || (ops->p2p_connect == NULL)) {
        return IM_ERR_UNSUPPORTED;
    }

    return ops->p2p_connect(params);
}

error_code_t im_net_wifi_p2p_group_add(unsigned int freq_mhz)
{
    const struct im_wireless_ops *ops;

    if (!s_init_state.all_initialized) {
        return IM_ERR_NOT_READY;
    }

    ops = im_wireless_ops_get();
    if ((ops == NULL) || (ops->p2p_group_add == NULL)) {
        return IM_ERR_UNSUPPORTED;
    }

    return ops->p2p_group_add(freq_mhz);
}

error_code_t im_net_wifi_p2p_group_remove(const char *group_ifname)
{
    const struct im_wireless_ops *ops;

    IM_PARAM_CHECK(group_ifname != NULL);
    if (!s_init_state.all_initialized) {
        return IM_ERR_NOT_READY;
    }

    ops = im_wireless_ops_get();
    if ((ops == NULL) || (ops->p2p_group_remove == NULL)) {
        return IM_ERR_UNSUPPORTED;
    }

    return ops->p2p_group_remove(group_ifname);
}

error_code_t im_net_wifi_p2p_remove_client(const uint8_t peer_addr[6])
{
    const struct im_wireless_ops *ops;

    IM_PARAM_CHECK(peer_addr != NULL);
    if (!s_init_state.all_initialized) {
        return IM_ERR_NOT_READY;
    }

    ops = im_wireless_ops_get();
    if ((ops == NULL) || (ops->p2p_remove_client == NULL)) {
        return IM_ERR_UNSUPPORTED;
    }

    return ops->p2p_remove_client(peer_addr);
}
