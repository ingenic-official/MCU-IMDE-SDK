/**
 * @file im_net_ble_service.h
 * @brief BLE capability layer: configuration, routing table and radio start.
 */
#ifndef IM_NET_BLE_SERVICE_H
#define IM_NET_BLE_SERVICE_H

#include <stdbool.h>

#include "im_error.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Initialise the BLE capability layer
 *
 * Reads the persisted configuration, registers the provisioning command when
 * it is built in, starts the protocol worker, installs the driver's single
 * write callback and then decides from the configuration whether to start
 * advertising by itself. The write callback only queues; the worker parses and
 * runs the command handlers, so handlers may block on file I/O or Wi-Fi.
 *
 * The Wi-Fi service is needed only by that provisioning command, which is
 * gated on CONFIG_NET_BLE_WIFI_PROV. When it is built in, this must be
 * called after im_net_wifi_service_init(), because the command subscribes to the
 * Wi-Fi service's connect-result notification; without it the BLE layer has no
 * Wi-Fi dependency at all.
 *
 * Configuration: this call initialises the module from the default JSON file
 * (im_net_ble_config_init(NULL)); a missing file loads as the defaults.
 *
 * Idempotent: a second call, and a call while the layer is already
 * initialised, returns IM_OK without doing anything.
 *
 * A failed call may be retried: the steps are re-entrant (the protocol worker
 * and the result subscription are created once, the write callback is
 * overwritten), so an init that
 * failed because the radio was not up yet can be repeated once it is.
 *
 * @return IM_OK on success. IM_ERR_IO when the configuration could not be read,
 *         IM_ERR_NO_MEMORY when the protocol worker could not be started, the
 *         code returned by the provisioning subscription (IM_ERR_NO_MEMORY
 *         when its table is full) or by the write callback registration, and
 *         the driver's error code when ble_enable asked for the peripheral to
 *         start and the radio refused
 */
error_code_t im_net_ble_service_init(void);

/**
 * @brief Start or stop the BLE peripheral and persist the choice
 *
 * Starts/stops the radio and then stores the same value as `ble_enable`, so
 * the next boot starts in that state. The configuration is updated only after
 * the radio accepted the change, and only when the stored value differs, so a
 * boot-time enable does not rewrite the file.
 *
 * Saving performs file I/O; call this from a task that may block (for example
 * the HMI thread), not from an interrupt or the BLE host callback.
 *
 * Must be called after im_net_ble_service_init(), which initialises the
 * configuration and installs the write callback.
 *
 * Idempotent from the persisted configuration's point of view: enabling an
 * already enabled peripheral does not rewrite the file. Whether the radio call
 * itself tolerates a repeat is the driver's decision and its error is passed
 * through.
 *
 * @param enable true to start, false to stop
 * @return IM_OK when both the radio action and the configuration update
 *         succeeded; IM_ERR_NOT_READY when im_net_ble_service_init() has not
 *         completed. Otherwise the radio's error code (the radio has not
 *         changed state then), or IM_ERR_IO when the configuration could not
 *         be read or saved (the radio has already changed state then)
 */
error_code_t im_net_ble_set_enabled(bool enable);

#ifdef __cplusplus
}
#endif

#endif /* IM_NET_BLE_SERVICE_H */
