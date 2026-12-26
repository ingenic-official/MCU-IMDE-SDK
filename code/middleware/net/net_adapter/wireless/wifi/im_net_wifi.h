/**
 * @file im_net_wifi.h
 * @brief lwIP WiFi netif adapter built on the im_wireless_ops_t vendor-agnostic
 *        wireless device interface.
 *
 * This adapter creates an lwIP netif with @ref IM_NETIF_TYPE_WIFI, bridges
 * scan/connect/disconnect/AP operations to the compiled-in wireless vendor
 * driver, and translates @ref im_wireless_driver_event_t events to
 * @ref im_net_event_t events for the application.
 */
#ifndef IM_NET_WIFI_H
#define IM_NET_WIFI_H

#include "devices/wireless/im_wireless.h"
#include "im_net_common_adapter.h"

#ifdef __cplusplus
extern "C" {
#endif

/* --------------------------------------------------------------------------
 *  Forward declarations
 * -------------------------------------------------------------------------- */

/** @brief Opaque WiFi netif adapter handle. */
typedef struct im_net_wifi im_net_wifi_t;

/* --------------------------------------------------------------------------
 *  Callbacks
 * -------------------------------------------------------------------------- */

/**
 * @brief WiFi netif event callback type.
 *
 * Registered by the application via im_net_wifi_register_callback().
 * The adapter posts events for link-state changes, IP acquisition, and
 * scan/connect/disconnect completions.
 *
 * @param wifi       WiFi adapter instance that posted the event.
 * @param events     Bitmask of @ref im_net_event_t values.
 * @param user_data  Opaque pointer passed to im_net_wifi_register_callback().
 */
typedef void (*im_net_wifi_event_callback_t)(im_net_wifi_t *wifi,
                                             uint32_t events,
                                             void *user_data);

/* --------------------------------------------------------------------------
 *  WiFi-specific types
 * -------------------------------------------------------------------------- */

/** @brief WiFi security / key-management protocol. */
typedef enum {
    IM_NET_WIFI_SECURITY_OPEN = 0,          /**< No encryption. */
    IM_NET_WIFI_SECURITY_WPA_PSK,           /**< WPA Personal (TKIP). */
    IM_NET_WIFI_SECURITY_WPA2_PSK,          /**< WPA2 Personal (AES-CCMP). */
    IM_NET_WIFI_SECURITY_WPA_WPA2_PSK,      /**< Mixed WPA/WPA2 Personal. */
    IM_NET_WIFI_SECURITY_WPA3_SAE,          /**< WPA3 Personal (SAE). */
    IM_NET_WIFI_SECURITY_WPA2_ENTERPRISE,   /**< WPA2 Enterprise (802.1X). */
    IM_NET_WIFI_SECURITY_INVALID,           /**< Invalid / uninitialized. */
} im_net_wifi_security_t;

/** @brief Current WiFi link information. */
typedef struct {
    /** Current adapter state. */
    im_net_link_state_t state;
    /** true when associated with an AP. */
    bool associated;
    /** Associated AP SSID, null-terminated. Empty when not associated. */
    char ssid[33];
    /** Associated AP BSSID (MAC address). */
    uint8_t bssid[6];
    /** Operating channel number, 0 when not associated. */
    uint8_t channel;
    /** Received signal strength in dBm. */
    int8_t rssi;
} im_net_wifi_link_info_t;

/** @brief WiFi scan result entry (public form). */
typedef struct {
    /** SSID, null-terminated. */
    char ssid[33];
    /** BSSID (MAC address of the AP). */
    uint8_t bssid[6];
    /** Operating channel number. */
    uint8_t channel;
    /** Received signal strength in dBm. */
    int8_t rssi;
    /** Security protocol reported by the AP. */
    im_net_wifi_security_t security;
} im_net_wifi_scan_result_t;

/* --------------------------------------------------------------------------
 *  Application-level events (adapter → application)
 * -------------------------------------------------------------------------- */

/**
 * @brief WiFi-specific events posted to the application callback.
 *
 * These extend the generic @ref im_net_event_t flags.  The application
 * receives them as part of the @p events bitmask in
 * @ref im_net_wifi_event_callback_t.
 *
 * Bit positions are chosen to avoid collision with @ref im_net_event_t
 * (which uses bits 0–8).
 */
typedef enum {
    /** Scan completed (success or failure). */
    IM_NET_WIFI_EVENT_SCAN_DONE        = (1U << 16U),
    /** Connection succeeded. */
    IM_NET_WIFI_EVENT_CONNECT_SUCCESS  = (1U << 17U),
    /** Connection failed. */
    IM_NET_WIFI_EVENT_CONNECT_FAILED   = (1U << 18U),
    /** Disconnected from AP. */
    IM_NET_WIFI_EVENT_DISCONNECTED     = (1U << 19U),
    /** AP mode started. */
    IM_NET_WIFI_EVENT_AP_STARTED       = (1U << 20U),
    /** AP mode stopped. */
    IM_NET_WIFI_EVENT_AP_STOPPED       = (1U << 21U),
} im_net_wifi_event_t;

/* --------------------------------------------------------------------------
 *  Public API
 * -------------------------------------------------------------------------- */

/**
 * @brief Register an optional WiFi netif event callback.
 *
 * The callback is invoked from the WiFi work thread.  Keep handlers short.
 *
 * @param callback   Callback function, or NULL to unregister.
 * @param user_data  Opaque pointer passed to @p callback on each invocation.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_net_wifi_register_callback(im_net_wifi_event_callback_t callback,
                                           void *user_data);

/**
 * @brief Get the WiFi station MAC address.
 *
 * @param addr_out  Output MAC address buffer in network byte order.
 * @param addr_size Output buffer size in bytes (must be >= 6).
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_net_wifi_mac_addr_get(uint8_t *addr_out, uint32_t addr_size);

/**
 * @brief Get current IPv4 information for the WiFi adapter.
 *
 * @param info_out  Output IPv4 information.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_net_wifi_ip_get(im_net_ipv4_addr_t *info_out);

/**
 * @brief Get current IPv6 addresses for the WiFi adapter.
 *
 * @param addr_out          Output IPv6 address array.
 * @param addr_count        Number of entries available in @p addr_out.
 * @param actual_count_out  Output number of IPv6 addresses copied.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_net_wifi_ipv6_addr_get(im_net_ipv6_addr_t *addr_out,
                                       uint32_t addr_count,
                                       uint32_t *actual_count_out);

/**
 * @brief Get current WiFi link information.
 *
 * @param info_out  Output link information (state, SSID, BSSID, channel, RSSI).
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_net_wifi_link_state_get(im_net_wifi_link_info_t *info_out);

/**
 * @brief Get the current RSSI.
 *
 * @return RSSI in dBm (negative), or 0 if unavailable or not initialized.
 */
int im_net_wifi_rssi_get(void);

/**
 * @brief Get the adapter initialization status.
 *
 * @return 1 if the adapter is initialized, 0 otherwise.
 */
int im_net_wifi_init_status_get(void);

/* --------------------------------------------------------------------------
 *  WiFi operations (delegated to im_wireless_ops_t)
 * -------------------------------------------------------------------------- */

/**
 * @brief Set the WiFi operating mode.
 *
 * Must be called before im_net_wifi_start() when switching from the default
 * STA mode to AP mode.
 *
 * @param mode  WiFi operating mode (STA or AP).
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_net_wifi_mode_set(im_wireless_mode_t mode);

/**
 * @brief Start a WiFi scan.
 *
 * The scan runs asynchronously.  When complete, the adapter posts
 * @ref IM_NET_WIFI_EVENT_SCAN_DONE via the registered callback.
 *
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_net_wifi_scan(void);

/**
 * @brief Get the number of scans that have completed.
 *
 * The count is bumped when the driver reports that a scan finished.  A caller
 * that samples it before im_net_wifi_scan() can tell whether the scan it
 * started has completed (the count changed) without guessing how long a scan
 * takes.  Cheap and non-blocking; safe to call from any thread.
 *
 * @return Monotonically increasing scan completion count.
 */
uint32_t im_net_wifi_scan_done_count_get(void);

/**
 * @brief Get the results of the most recent scan.
 *
 * Results are filtered: entries with RSSI ≤ -85 dBm are dropped, duplicate
 * SSIDs keep only the strongest RSSI, and results are sorted alphabetically
 * by SSID.
 *
 * @param[out] results_out  Output array for scan results.
 * @param      max_count    Maximum number of entries in @p results_out; must
 *                          be greater than zero.
 * @param[out] count_out    Number of scan results copied, set to zero on
 *                          failure when the pointer is valid.
 * @return IM_OK on success, including when no access points are found;
 *         IM_ERR_INVALID_PARAM for invalid arguments, IM_ERR_NOT_READY when
 *         the adapter or the vendor driver is not initialized,
 *         IM_ERR_UNSUPPORTED when the vendor driver does not provide scan
 *         results, or IM_ERR_IO when the vendor driver fails to retrieve
 *         them.
 */
error_code_t im_net_wifi_scan_results_get(im_net_wifi_scan_result_t *results_out,
                                          int max_count, int *count_out);

/**
 * @brief Connect to an AP in station mode.
 *
 * The connection runs asynchronously.  The adapter posts
 * @ref IM_NET_WIFI_EVENT_CONNECT_SUCCESS or
 * @ref IM_NET_WIFI_EVENT_CONNECT_FAILED via the registered callback.
 *
 * @param ssid     Target SSID; must not be NULL.
 * @param pwd      Password (passphrase), or NULL for open networks.
 * @param channel  Requested channel, or 0 for auto.  Support depends on the
 *                 compiled-in vendor driver; the SKW6621 control client
 *                 exposes no per-profile channel setter, so this value is
 *                 ignored and the device always auto-selects.  Pass 0.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM if @p ssid is NULL,
 *         otherwise an error code.
 */
error_code_t im_net_wifi_connect(const char *ssid, const char *pwd,
                                 int channel);

/**
 * @brief Disconnect from the current AP.
 *
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_net_wifi_disconnect(void);

/**
 * @brief Initialize the WiFi netif adapter.
 *
 * Powers on the wireless device, enumerates the SDIO bus, initializes the
 * vendor driver, creates an lwIP netif with @ref IM_NETIF_TYPE_WIFI, and
 * registers the adapter with the netif metric middleware.
 *
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_net_wifi_init(void);

/**
 * @brief Deinitialize the WiFi netif adapter.
 *
 * Stops the adapter if running, removes the lwIP netif, powers off the
 * wireless device, and releases all resources.
 *
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_net_wifi_deinit(void);

/**
 * @brief Start the WiFi netif adapter.
 *
 * Brings the lwIP netif administratively up and begins monitoring link
 * state.  DHCP starts after CONNECT_SUCCESS, not here.  Call
 * im_net_wifi_init() first.
 *
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_net_wifi_start(void);

/**
 * @brief Stop the WiFi netif adapter.
 *
 * Releases DHCP, brings the lwIP netif down, and stops the work thread.
 * The adapter remains initialized and can be restarted.
 *
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_net_wifi_stop(void);

/**
 * @brief Start Access Point mode.
 *
 * The adapter must be in AP mode (im_net_wifi_mode_set() called with
 * @ref IM_WIRELESS_MODE_AP) before calling this function.
 *
 * @param config AP configuration; @p config and @p config->ssid must not be
 *               NULL. The optional IE buffers are only read during this call.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM for an invalid argument,
 *         IM_ERR_NOT_READY when not initialized or not in AP mode,
 *         IM_ERR_UNSUPPORTED when the driver cannot apply the requested IEs,
 *         otherwise an error code.
 */
error_code_t im_net_wifi_ap_start(const im_wireless_ap_config_t *config);

/**
 * @brief Stop Access Point mode.
 *
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_net_wifi_ap_stop(void);

/* --------------------------------------------------------------------------
 *  WiFi Direct (P2P) operations (delegated to im_wireless_ops_t)
 * -------------------------------------------------------------------------- */

/**
 * @brief Apply P2P operating configuration.
 *
 * @param config P2P configuration; must not be NULL.
 * @return IM_OK on success, IM_ERR_UNSUPPORTED when the vendor driver has
 *         no P2P support, otherwise an error code.
 */
error_code_t im_net_wifi_p2p_set_config(const im_wireless_p2p_config_t *config);

/**
 * @brief Start P2P device discovery.
 *
 * @param timeout_sec Discovery timeout in seconds; 0 uses the driver default.
 * @param social_only Non-zero restricts discovery to social channels.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_net_wifi_p2p_find(int timeout_sec, int social_only);

/**
 * @brief Stop P2P device discovery.
 *
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_net_wifi_p2p_stop_find(void);

/**
 * @brief Enter P2P listen-only state.
 *
 * @param timeout_sec Listen duration in seconds; 0 uses the driver default.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_net_wifi_p2p_listen(int timeout_sec);

/**
 * @brief Connect to a P2P peer (group formation).
 *
 * @param params Connect parameters; must not be NULL.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_net_wifi_p2p_connect(
        const im_wireless_p2p_connect_params_t *params);

/**
 * @brief Start a P2P group as Group Owner.
 *
 * @param freq_mhz Preferred operating frequency in MHz; 0 lets the driver
 *                 choose.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_net_wifi_p2p_group_add(unsigned int freq_mhz);

/**
 * @brief Remove a P2P group.
 *
 * @param group_ifname Group interface name; must not be NULL.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_net_wifi_p2p_group_remove(const char *group_ifname);

/**
 * @brief Disconnect one P2P client from a local group.
 *
 * @param peer_addr Client MAC address; must not be NULL.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_net_wifi_p2p_remove_client(const uint8_t peer_addr[6]);

#ifdef __cplusplus
}
#endif

#endif /* IM_NET_WIFI_H */
