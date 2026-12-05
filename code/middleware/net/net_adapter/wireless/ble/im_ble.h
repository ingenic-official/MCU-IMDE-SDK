/**
 * @file im_ble.h
 * @brief BLE driver abstraction layer.
 *
 * A BLE controller driver (the vendor stack adapter) implements im_ble_ops_t
 * and publishes it with im_ble_register_ops(). Everything above the radio uses
 * only the im_ble_* calls declared here, so the rest of the system is
 * independent of the BLE chip.
 *
 * This layer does not own a GATT database of its own: the driver registers the
 * provisioning service/characteristic and forwards writes by calling
 * im_ble_prov_write_received(). Notifications sent with im_ble_prov_notify()
 * go out on the provisioning characteristic.
 */
#ifndef IM_BLE_H
#define IM_BLE_H

#include <stdint.h>

#include "im_error.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Advertising name of the provisioning peripheral. */
#define IM_BLE_DEVICE_NAME "IM-BLE"

/** UUID of the provisioning GATT service. */
#define IM_BLE_PROV_SERVICE_UUID "4A5A0001-B5A3-F393-E0A9-E50E24DCCA9E"

/** @brief BLE radio state. */
typedef enum {
    IM_BLE_STATE_DISABLED = 0, /**< BLE is stopped. */
    IM_BLE_STATE_ENABLED,      /**< BLE is started. */
} im_ble_state_t;

/**
 * @brief Provisioning data write callback.
 *
 * @param data Bytes written by the phone
 * @param len  Number of bytes
 */
typedef void (*im_ble_prov_write_cb_t)(const uint8_t *data, uint16_t len);

/**
 * @brief BLE controller driver operations.
 *
 * Implemented by the BLE chip driver and registered with
 * im_ble_register_ops(). The table must stay valid for the lifetime of the
 * program.
 */
typedef struct {
    /** @brief Bring up the controller and its host stack. */
    error_code_t (*init)(void);
    /** @brief Release the BLE resources. */
    error_code_t (*deinit)(void);
    /** @brief Return the radio state. */
    im_ble_state_t (*state_get)(void);
    /** @brief Start the peripheral and its provisioning advertising. */
    error_code_t (*peripheral_start)(void);
    /** @brief Stop the peripheral and its advertising. */
    error_code_t (*peripheral_stop)(void);
    /** @brief Notify data on the provisioning characteristic. */
    error_code_t (*prov_notify)(const uint8_t *data, uint16_t len);
} im_ble_ops_t;

/**
 * @brief Register the BLE controller driver operations
 *
 * @param ops Driver operations, must stay valid for the lifetime of the
 *            program
 * @return IM_OK on success, IM_ERR_INVALID_PARAM when ops is NULL
 */
error_code_t im_ble_register_ops(const im_ble_ops_t *ops);

/**
 * @brief Initialise the BLE layer through the registered driver
 *
 * @return IM_OK on success, the driver's error code on failure, or
 *         IM_ERR_NOT_READY when no driver is registered
 */
error_code_t im_ble_init(void);

/**
 * @brief Release the BLE layer through the registered driver
 *
 * @return IM_OK on success, the driver's error code on failure, or
 *         IM_ERR_NOT_READY when no driver is registered
 */
error_code_t im_ble_deinit(void);

/**
 * @brief Get the current BLE radio state
 *
 * @return The radio state; IM_BLE_STATE_DISABLED when no driver is registered
 *         or it reports no state
 */
im_ble_state_t im_ble_state_get(void);

/**
 * @brief Start the BLE peripheral and its provisioning advertising
 *
 * Initialises the layer first when the driver has not been initialised yet.
 *
 * @return IM_OK on success, the driver's error code on failure, or
 *         IM_ERR_NOT_READY when no driver is registered
 */
error_code_t im_ble_peripheral_start(void);

/**
 * @brief Stop the BLE peripheral and its advertising
 *
 * @return IM_OK on success, the driver's error code on failure, or
 *         IM_ERR_NOT_READY when no driver is registered
 */
error_code_t im_ble_peripheral_stop(void);

/**
 * @brief Register the provisioning data callback
 *
 * @param cb Callback invoked when the phone writes provisioning data; NULL
 *           clears the registration
 * @return IM_OK on success
 */
error_code_t im_ble_prov_register_write_cb(im_ble_prov_write_cb_t cb);

/**
 * @brief Dispatch provisioning data received by the driver
 *
 * @param data Received bytes
 * @param len  Number of bytes
 */
void im_ble_prov_write_received(const uint8_t *data, uint16_t len);

/**
 * @brief Send provisioning data as a notification
 *
 * @param data Data to send
 * @param len  Data length
 * @return IM_OK on success, the driver's error code on failure, or
 *         IM_ERR_NOT_READY when no driver is registered
 */
error_code_t im_ble_prov_notify(const uint8_t *data, uint16_t len);

#ifdef __cplusplus
}
#endif

#endif /* IM_BLE_H */
