/**
 * @file im_bt_service.h
 * @brief Bluetooth capability layer: persisted switch, start policy, status.
 *
 * This is the layer the shell command and the application HMI use. It owns
 * the persisted "Bluetooth on" switch and decides whether Bluetooth starts
 * during boot, while the driver abstraction (im_bt.h) only talks to the
 * controller.
 */
#ifndef IM_BT_SERVICE_H
#define IM_BT_SERVICE_H

#include <stdbool.h>
#include <stddef.h>

#include "im_bt.h"
#include "im_error.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Number of stable bond slots exposed by im_bt_service_bonded_addr_get(). */
#define IM_BT_SERVICE_BONDED_MAX 8U

/** Prepare configuration and ports without starting the shared Host/radio. */
error_code_t im_bt_service_prepare(void);

/** Blocking task-context switch. Preserves enabled state, persists on success.
 * IM_ERR_IO may mean the new role is active but could not be saved; query status.
 * Concurrent control requests return IM_ERR_BUSY. */
error_code_t im_bt_service_set_role(im_bt_role_t role);

/**
 * @brief Initialise the Bluetooth capability layer.
 *
 * Reads the persisted configuration, then starts Bluetooth when the stored
 * switch says so. The wireless driver registers its im_bt_ops_t table after
 * the shared SDIO transport is up, so this may return IM_ERR_NOT_READY before
 * that; a later call retries and is the documented way to recover.
 *
 * The Wi-Fi driver must be initialised first on combo chips such as SKW6621
 * because Bluetooth shares its SDIO transport.
 *
 * Idempotent: a second successful call returns IM_OK without doing anything.
 *
 * @return IM_OK on success, IM_ERR_NOT_READY when no driver is registered yet,
 *         IM_ERR_IO when the configuration cannot be read, or the driver's
 *         error code when the boot-time start fails
 */
error_code_t im_bt_service_init(void);

/**
 * @brief Start or stop Bluetooth and persist the choice.
 *
 * Starts/stops the radio and only then stores the same value as `bt_enable`,
 * so the next boot starts in that state. The configuration is updated only
 * when the stored value differs, so a boot-time enable does not rewrite the
 * file.
 *
 * Cleanup and saving can block; call this from an application worker, never
 * from the Host, an interrupt or an LVGL callback. On SKW6621, success means
 * the old Classic sessions and Sink stream have been released; shared BLE,
 * Host and transport remain running. The application still owns the Player.
 *
 * @param enable true to start Bluetooth, false to stop advertising/disconnect
 * @return IM_OK when both the radio action and the configuration update
 *         succeeded; IM_ERR_NOT_READY when the service has not been
 *         prepared; other errors may leave the service disabled in ERROR.
 *         IM_ERR_IO can mean the action succeeded but saving failed; query
 *         the actual state before displaying the result
 */
error_code_t im_bt_service_set_enabled(bool enable);

/**
 * @brief Fill a service state snapshot.
 *
 * Forwards the driver snapshot (peer, stream, audio counters) and is safe to
 * call before Bluetooth is enabled.
 *
 * @param status_out Receives the snapshot
 * @return IM_OK on success, IM_ERR_NOT_READY when no driver is registered
 */
error_code_t im_bt_service_get_status(im_bt_status_t *status_out);

/**
 * @brief Apply the absolute volume (0..127) through the service.
 *
 * @param volume_0_127 Volume value, clamped to 127 by the driver layer
 * @return IM_OK on success, IM_ERR_UNSUPPORTED when the driver has no volume
 *         control, or IM_ERR_NOT_READY when no driver is registered
 */
error_code_t im_bt_service_set_volume(uint8_t volume_0_127);

/**
 * @brief Start a Classic inquiry through the service.
 *
 * Results are read with im_bt_service_scan_results_get(). While a scan runs,
 * a connection attempt must wait for it to stop; im_bt_service_connect()
 * stops the scan and lets the worker settle before pairing.
 *
 * @param duration_ms Scan duration, 0 for the backend default
 * @return IM_OK when the request was queued, IM_ERR_NOT_READY before the
 *         radio is enabled, IM_ERR_UNSUPPORTED when the backend cannot scan
 */
error_code_t im_bt_service_scan_start(uint32_t duration_ms);

/** @brief Stop a running inquiry. */
error_code_t im_bt_service_scan_stop(void);

/**
 * @brief Copy the devices found by the current/last inquiry.
 *
 * @param results_out Caller array, may be NULL when max_results is 0
 * @param max_results Capacity of @p results_out
 * @param count_out Receives the total number of devices found
 */
error_code_t im_bt_service_scan_results_get(im_bt_scan_result_t *results_out, uint32_t max_results,
                                            uint32_t *count_out);

/**
 * @brief Connect to a peer selected by the user.
 *
 * The service stops the scan, pairs/connects on the worker thread and, in the
 * Source role, establishes A2DP once the link is encrypted, then waits for
 * a file selection. Non-blocking. Source file
 * controls are declared in im_bt_source_file.h.
 *
 * @param address Peer address
 * @return IM_OK when the request was accepted, IM_ERR_INVALID_PARAM,
 *         IM_ERR_NOT_READY before the radio is enabled
 */
error_code_t im_bt_service_connect(const uint8_t *address);

/**
 * @brief Release the current Classic link.
 *
 * Non-blocking: the backend disconnects on its own task and the status shows
 * the link going away. Needed before dropping a bond, because backends only
 * accept bond changes with no link attached.
 *
 * @return IM_OK when the request was accepted, IM_ERR_BUSY while another
 *         control operation runs, IM_ERR_NOT_READY before the radio is enabled
 */
error_code_t im_bt_service_disconnect(void);

/**
 * @brief Remove the stored bond of a peer.
 *
 * @param address Peer address
 * @return IM_OK on success or the driver error
 */
error_code_t im_bt_service_forget(const uint8_t *address);

/**
 * @brief Read the peer address of a stored bond.
 *
 * Slots are stable within one boot; iterate 0..IM_BT_LINK_KEY_STORE_MAX-1 and
 * skip IM_ERR_NOT_FOUND.
 *
 * @param index Slot index
 * @param addr_out Receives IM_BT_ADDR_LEN bytes
 * @return IM_OK, IM_ERR_NOT_FOUND for an empty slot, IM_ERR_INVALID_PARAM
 */
error_code_t im_bt_service_bonded_addr_get(uint8_t index, uint8_t *addr_out);

/**
 * @brief Read the Classic local (advertised) name.
 *
 * Returns the configured name verbatim. With no configured name, appends the
 * backend's public identity suffix to IM_BT_DEFAULT_NAME when available, or
 * returns the base name until identity is ready. Re-read after Host startup.
 * Use IM_BT_LOCAL_NAME_MAX bytes to avoid truncating the displayed name.
 *
 * @param out Receives the NUL-terminated name
 * @param out_size Capacity of @p out
 * @return IM_OK, IM_ERR_INVALID_PARAM, IM_ERR_NOT_READY, IM_ERR_BUSY
 */
error_code_t im_bt_service_name_get(char *out, size_t out_size);

/**
 * @brief Set and persist the Classic local name.
 *
 * Applied immediately when the radio is running; otherwise stored and applied
 * by the next enable or role switch. An empty string restores the factory
 * name. Printable UTF-8 only, shorter than IM_BT_LOCAL_NAME_MAX bytes.
 *
 * @param name New name; must not be NULL
 * @return IM_OK (saved and applied, or saved for the next enable),
 *         IM_ERR_INVALID_PARAM, IM_ERR_IO when the file write failed,
 *         IM_ERR_BUSY while a role switch is in progress
 */
error_code_t im_bt_service_name_set(const char *name);

#ifdef __cplusplus
}
#endif

#endif /* IM_BT_SERVICE_H */
