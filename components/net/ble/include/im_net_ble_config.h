/**
 * @file im_net_ble_config.h
 * @brief Persisted BLE capability configuration.
 *
 * The configuration is a small JSON document (default /data/ble_config.json)
 * holding the persisted "BLE on" switch. Loading tolerates a missing, empty or
 * damaged file by falling back to the defaults.
 */
#ifndef IM_NET_BLE_CONFIG_H
#define IM_NET_BLE_CONFIG_H

#include <stdbool.h>
#include <stdint.h>

#include "im_error.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief BLE configuration. */
typedef struct {
    bool ble_enable; /**< Persisted switch; true starts advertising. */
} im_net_ble_config_t;

/**
 * @brief Initialise the configuration from a JSON file (idempotent)
 *
 * A missing, empty or unparsable file loads as the defaults, so this only
 * fails when the document cannot be allocated or the path is invalid. A repeat
 * call returns 0 without reading the file again, so the path is only honoured
 * by the first successful call.
 *
 * @param path Configuration file to load; NULL selects the default,
 *             /data/ble_config.json
 * @return IM_OK on success, IM_ERR_INVALID_PARAM for an unusable path,
 *         IM_ERR_IO when the file could not be read
 */
error_code_t im_net_ble_config_init(const char *path);

/**
 * @brief Get a copy of the BLE configuration
 * @param config Receives the copy
 * @return IM_OK on success, IM_ERR_INVALID_PARAM when config is NULL,
 *         IM_ERR_NOT_READY when the module is not initialised
 */
error_code_t im_net_ble_get_config(im_net_ble_config_t *config);

/**
 * @brief Update the in-memory configuration
 *
 * No file I/O: the new value is visible to im_net_ble_get_config() at once, and
 * is lost at the next boot unless im_net_ble_save_config() follows. Several
 * fields can therefore be changed and committed together.
 *
 * Requires a successful im_net_ble_config_init() first.
 *
 * @param config The configuration to apply
 * @return IM_OK on success, IM_ERR_INVALID_PARAM when config is NULL,
 *         IM_ERR_NOT_READY when the module is not initialised
 */
error_code_t im_net_ble_update_config(const im_net_ble_config_t *config);

/**
 * @brief Persist the in-memory configuration
 *
 * Writes the current value to the configured file. The file is re-read first
 * so keys this module does not know about are preserved, and the read-modify-
 * write plus the write happen under the module's lock, so concurrent callers
 * cannot interleave it.
 *
 * Requires a successful im_net_ble_config_init() first.
 *
 * @return IM_OK when the value is on disk, IM_ERR_NOT_READY when the module is
 *         not initialised, IM_ERR_IO when the file could not be read or
 *         written
 */
error_code_t im_net_ble_save_config(void);

#ifdef __cplusplus
}
#endif

#endif /* IM_NET_BLE_CONFIG_H */
