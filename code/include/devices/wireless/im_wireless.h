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
     * @param ssid    AP SSID.
     * @param pwd     AP password (NULL or empty for open).
     * @param channel Operating channel.
     * @param hidden  Non-zero to hide the SSID.
     * @return IM_OK on success, otherwise an error code.
     */
    error_code_t (*start_ap)(const char *ssid, const char *pwd,
                             int channel, int hidden);

    /**
     * @brief Stop Access Point mode.
     * @return IM_OK on success, otherwise an error code.
     */
    error_code_t (*stop_ap)(void);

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
