/**
 * @file im_wireless.h
 * @brief Common wireless device operations interface.
 *
 * This header defines the vendor-agnostic wireless operations table and types,
 * following the MAC PHY device pattern (mac_phy.h).  Every WiFi vendor driver
 * implements im_wireless_ops_t and registers itself via im_wireless_ops_get().
 */
#ifndef IM_WIRELESS_H
#define IM_WIRELESS_H

#include "im_error.h"
#include "im_types.h"

/* Opaque lwIP netif — returned by the netif_get() op.  Kept opaque here so the
 * wireless device interface does not depend on the lwIP headers directly. */
struct netif;

#ifdef __cplusplus
extern "C" {
#endif

/* --------------------------------------------------------------------------
 *  WiFi mode
 * -------------------------------------------------------------------------- */

/** @brief WiFi operating mode. */
typedef enum {
    IM_WIRELESS_MODE_STA = 0,       /**< Station (client) mode. */
    IM_WIRELESS_MODE_AP,            /**< Access Point mode. */
    IM_WIRELESS_MODE_ADHOC,         /**< Ad-hoc (IBSS) mode. */
    IM_WIRELESS_MODE_MONITOR,       /**< Monitor (sniffer) mode. */
    IM_WIRELESS_MODE_P2P_CLIENT,    /**< Wi-Fi Direct client. */
    IM_WIRELESS_MODE_P2P_GO,        /**< Wi-Fi Direct Group Owner. */
    IM_WIRELESS_MODE_INVALID,       /**< Invalid / uninitialized mode. */
} im_wireless_mode_t;

/* --------------------------------------------------------------------------
 *  Scan results
 * -------------------------------------------------------------------------- */

/** @brief Single WiFi scan result entry. */
typedef struct {
    char ssid[33];                  /**< SSID, null-terminated. */
    uint8_t bssid[6];               /**< BSSID (MAC address of the AP). */
    uint8_t channel;                /**< Operating channel number. */
    int8_t rssi;                    /**< Received signal strength in dBm. */
} im_wireless_scan_result_t;

/* --------------------------------------------------------------------------
 *  Access Point configuration
 * -------------------------------------------------------------------------- */

/** Maximum extra IE bytes for Beacon/Probe Response or Association Response. */
#define IM_WIRELESS_AP_MAX_IE_LEN 256U

/**
 * @brief Access Point start configuration.
 *
 * @p vendor_elements is appended to Beacon and Probe Response frames;
 * @p assocresp_elements is appended to (Re)Association Response frames.
 * Both are optional raw binary IE sequences, each a complete back-to-back
 * TLV list (Element ID + Length + Payload). The buffers only need to stay
 * valid for the duration of start_ap().
 */
typedef struct {
    const char *ssid;                        /**< AP SSID. */
    const char *pwd;                         /**< Passphrase, or NULL for open. */
    int channel;                             /**< Operating channel, 0 for auto. */
    int hidden;                              /**< Non-zero hides SSID in beacons. */
    const uint8_t *vendor_elements;          /**< Extra Beacon/Probe IE bytes. */
    size_t vendor_elements_len;              /**< Valid bytes in vendor_elements. */
    const uint8_t *assocresp_elements;       /**< Extra Assoc Response IE bytes. */
    size_t assocresp_elements_len;           /**< Valid bytes in assocresp_elements. */
} im_wireless_ap_config_t;

/* --------------------------------------------------------------------------
 *  WiFi Direct (P2P) types
 * -------------------------------------------------------------------------- */

/** Maximum P2P device name length (excluding the terminator). */
#define IM_WIRELESS_P2P_DEV_NAME_MAX_LEN        32U
/** Maximum P2P group SSID postfix length (excluding the terminator). */
#define IM_WIRELESS_P2P_SSID_POSTFIX_MAX_LEN    16U
/** Maximum WPS PIN length (excluding the terminator). */
#define IM_WIRELESS_P2P_PIN_MAX_LEN             8U

/** @brief WPS provisioning method used during P2P connection. */
typedef enum {
    IM_WIRELESS_P2P_WPS_NONE = 0,      /**< No WPS method specified. */
    IM_WIRELESS_P2P_WPS_PBC,           /**< Push Button Configuration. */
    IM_WIRELESS_P2P_WPS_PIN_DISPLAY,   /**< Local device displays the PIN. */
    IM_WIRELESS_P2P_WPS_PIN_KEYPAD,    /**< User enters the peer's PIN. */
} im_wireless_p2p_wps_method_t;

/** @brief Parameters for p2p_connect() (group formation). */
typedef struct {
    /** Peer P2P device address. */
    uint8_t peer_addr[6];
    /** GO intent 0..15; -1 selects the implementation default. */
    int go_intent;
    /** Non-zero to allow/reuse a persistent group. */
    int persistent;
    /** Non-zero to join an existing persistent group. */
    int join;
    /** WPS provisioning method. */
    im_wireless_p2p_wps_method_t wps_method;
    /** PIN used when wps_method is IM_WIRELESS_P2P_WPS_PIN_KEYPAD. */
    char pin[IM_WIRELESS_P2P_PIN_MAX_LEN + 1U];
    /** Preferred operating frequency in MHz; 0 means unspecified. */
    unsigned int freq_mhz;
} im_wireless_p2p_connect_params_t;

/** @brief P2P operating configuration. */
typedef struct {
    /** P2P device name, e.g. "DIRECT-xy"; empty leaves it unchanged. */
    char device_name[IM_WIRELESS_P2P_DEV_NAME_MAX_LEN + 1U];
    /** GO intent 0..15; -1 leaves the implementation default unchanged. */
    int go_intent;
    /** Non-zero to allow persistent groups. */
    int persistent;
    /** SSID postfix appended to P2P group SSIDs; empty leaves it unchanged. */
    char ssid_postfix[IM_WIRELESS_P2P_SSID_POSTFIX_MAX_LEN + 1U];
    /** P2P listen channel (e.g. 1); 0 leaves it unchanged. */
    int listen_channel;
    /** P2P operating channel (e.g. 6); 0 leaves it unchanged. */
    int oper_channel;
    /** P2P operating class (e.g. 81); 0 leaves it unchanged. */
    int oper_reg_class;
} im_wireless_p2p_config_t;

/* --------------------------------------------------------------------------
 *  Driver-level events (device → middleware)
 * -------------------------------------------------------------------------- */

/** @brief Events posted by the wireless device driver. */
typedef enum {
    IM_WIRELESS_DRV_EVENT_SCAN_COMPLETE = 0,  /**< Scan completed. */
    IM_WIRELESS_DRV_EVENT_CONNECT_SUCCESS,    /**< Connection succeeded. */
    IM_WIRELESS_DRV_EVENT_CONNECT_FAILED,     /**< Connection failed. */
    IM_WIRELESS_DRV_EVENT_DISCONNECTED,       /**< Disconnected from AP. */
} im_wireless_driver_event_t;

/**
 * @brief Driver-level event callback type.
 *
 * Registered by the middleware layer.  The driver calls this callback
 * when asynchronous events (scan done, connect, disconnect) occur.
 *
 * @param event  The driver event.
 * @param data   Optional event-specific data (driver-defined).
 */
typedef void (*im_wireless_driver_callback_t)(im_wireless_driver_event_t event,
                                              void *data);

/* --------------------------------------------------------------------------
 *  Wireless operations table
 * -------------------------------------------------------------------------- */

/**
 * @brief Vendor-agnostic wireless device operations.
 *
 * Each WiFi vendor driver provides a static const instance of this table.
 * All callbacks return error_code_t (IM_OK on success) unless documented
 * otherwise.  Callers must serialize concurrent access to the same device.
 */
typedef struct im_wireless_ops {
    /**
     * @brief Get WiFi initialization status.
     * @return 1 if initialized, 0 otherwise.
     */
    int (*get_init_status)(void);

    /**
     * @brief Get current RSSI value.
     * @return RSSI in dBm (negative), or 0 if unavailable.
     */
    int (*get_rssi)(void);

    /**
     * @brief Get and log current link information.
     * @return IM_OK on success, otherwise an error code.
     */
    error_code_t (*get_link_info)(void);

    /**
     * @brief Set the WiFi operating mode.
     * @param mode WiFi mode (STA, AP, etc.).
     * @return IM_OK on success, otherwise an error code.
     */
    error_code_t (*mode_set)(im_wireless_mode_t mode);

    /**
     * @brief Start a WiFi scan.
     * @return IM_OK on success, otherwise an error code.
     */
    error_code_t (*scan)(void);

    /**
     * @brief Print scan results to the log.
     */
    void (*scan_result_report)(void);

    /**
     * @brief Get scan results into a caller-provided buffer.
     *
     * The result count is reported through @p count_out so that the return
     * value can carry the full error taxonomy, like the other callbacks in
     * this table.  A scan that completes without finding any AP is a success
     * with @p count_out set to zero, not an error.
     *
     * @param[out] results_out Output array for scan results (required).
     * @param      max_count   Maximum number of entries in @p results_out;
     *                         must be greater than zero.
     * @param[out] count_out   Number of entries written (required); set to
     *                         zero on failure.
     * @return IM_OK on success, including when no access points are found;
     *         IM_ERR_INVALID_PARAM when an argument is invalid,
     *         IM_ERR_NOT_READY when the driver is not initialized,
     *         IM_ERR_UNSUPPORTED when the vendor driver cannot provide scan
     *         results, or IM_ERR_IO when the vendor driver fails to
     *         retrieve them.
     */
    error_code_t (*get_scan_info)(im_wireless_scan_result_t *results_out,
                                  int max_count, int *count_out);

    /**
     * @brief Connect to an AP in station mode.
     *
     * The connection is asynchronous; completion is reported through the
     * callback registered via register_callback().
     *
     * @param ssid    Target SSID.
     * @param pwd     Password (passphrase), or NULL for open networks.
     * @param channel Requested channel, or 0 for auto.  Honouring a specific
     *                channel is optional: a driver whose vendor API cannot
     *                pin the channel must ignore this value and let the
     *                device auto-select, not fail the request.  Pass 0 unless
     *                the driver is known to support a forced channel.
     * @return IM_OK on success, otherwise an error code.
     */
    error_code_t (*join_ap)(const char *ssid, const char *pwd, int channel);

    /**
     * @brief Disconnect from the current AP.
     * @return IM_OK on success, otherwise an error code.
     */
    error_code_t (*disconnect)(void);

    /**
     * @brief Start Access Point mode.
     * @param config AP configuration; must not be NULL.
     * @return IM_OK on success, IM_ERR_UNSUPPORTED when the driver cannot
     *         apply the requested extra IEs, otherwise an error code.
     */
    error_code_t (*start_ap)(const im_wireless_ap_config_t *config);

    /**
     * @brief Stop Access Point mode.
     * @return IM_OK on success, otherwise an error code.
     */
    error_code_t (*stop_ap)(void);

    /**
     * @brief Apply P2P operating configuration.
     *
     * Empty names, a go_intent of -1 and zero channels mean "leave
     * unchanged"; each non-empty field is sent to the vendor control client.
     *
     * @param config P2P configuration (must not be NULL).
     * @return IM_OK on success, otherwise an error code.  Drivers without
     *         P2P support leave this callback NULL.
     */
    error_code_t (*p2p_set_config)(const im_wireless_p2p_config_t *config);

    /**
     * @brief Start P2P device discovery.
     *
     * @param timeout_sec Discovery timeout in seconds; 0 uses the driver
     *                    default.
     * @param social_only Non-zero restricts discovery to social channels.
     * @return IM_OK on success, otherwise an error code.
     */
    error_code_t (*p2p_find)(int timeout_sec, int social_only);

    /**
     * @brief Stop P2P device discovery.
     *
     * @return IM_OK on success, otherwise an error code.
     */
    error_code_t (*p2p_stop_find)(void);

    /**
     * @brief Enter P2P listen-only state.
     *
     * @param timeout_sec Listen duration in seconds; 0 uses the driver
     *                    default.
     * @return IM_OK on success, otherwise an error code.
     */
    error_code_t (*p2p_listen)(int timeout_sec);

    /**
     * @brief Connect to a P2P peer (group formation).
     *
     * @param params Connect parameters (must not be NULL).
     * @return IM_OK on success, otherwise an error code.
     */
    error_code_t (*p2p_connect)(const im_wireless_p2p_connect_params_t *params);

    /**
     * @brief Start a P2P group as Group Owner.
     *
     * @param freq_mhz Preferred operating frequency in MHz; 0 lets the
     *                 driver choose.
     * @return IM_OK on success, otherwise an error code.
     */
    error_code_t (*p2p_group_add)(unsigned int freq_mhz);

    /**
     * @brief Remove a P2P group.
     *
     * @param group_ifname Group interface name, or "*" for all groups.
     * @return IM_OK on success, otherwise an error code.
     */
    error_code_t (*p2p_group_remove)(const char *group_ifname);

    /**
     * @brief Disconnect one P2P client from a local group.
     *
     * @param peer_addr Client MAC address.
     * @return IM_OK on success, otherwise an error code.
     */
    error_code_t (*p2p_remove_client)(const uint8_t peer_addr[6]);

    /**
     * @brief Register the middleware event callback.
     *
     * The driver retains the callback and invokes it from its event context
     * when asynchronous events (scan done, connect, disconnect) occur.  Pass
     * NULL to stop forwarding events.
     *
     * @param cb Callback function, or NULL to unregister.
     */
    void (*register_callback)(im_wireless_driver_callback_t cb);

    /**
     * @brief Initialize the vendor WiFi driver (power, SDIO, firmware).
     *
     * Called by the WiFi netif adapter during im_net_wifi_init().
     * The driver must be ready to accept control-plane commands after
     * this call returns IM_OK.
     *
     * @return IM_OK on success, otherwise an error code.
     */
    error_code_t (*drv_init)(void);

    /**
     * @brief Deinitialize the vendor WiFi driver.
     *
     * Called by the WiFi netif adapter during im_net_wifi_deinit().
     * Powers off the device and releases all hardware resources.
     *
     * @return IM_OK on success, otherwise an error code.
     */
    error_code_t (*drv_deinit)(void);

    /**
     * @brief Get the vendor-owned lwIP netif.
     *
     * The vendor WiFi stack creates and owns its own lwIP netif (with the
     * real linkoutput wired to the chip's data path).  The netif adapter must
     * adopt this netif instead of creating a duplicate one.  The netif is
     * created asynchronously during driver init, so this may return NULL until
     * the vendor stack has brought up its interface; callers should poll.
     *
     * @return Pointer to the vendor netif, or NULL when not yet available.
     */
    struct netif *(*netif_get)(void);
} im_wireless_ops_t;

/* --------------------------------------------------------------------------
 *  Factory function
 * -------------------------------------------------------------------------- */

/**
 * @brief Get the compiled-in wireless operations table.
 *
 * The returned object is a static driver-owned instance and remains valid
 * for the lifetime of the firmware.  The caller does not own the object.
 *
 * This function does not access hardware and may be called from ISR context.
 *
 * @return Pointer to the ops table
 */
const struct im_wireless_ops *im_wireless_ops_get(void);

#ifdef __cplusplus
}
#endif

#endif /* IM_WIRELESS_H */
