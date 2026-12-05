/**
 * @file im_ble_atbm6162.h
 * @brief ATBM6162 BLE backend registration.
 *
 * The ATBM6162 shares its SDIO transport with WiFi, so the BLE backend can
 * only be brought up after the vendor WiFi driver (and therefore the SDIO
 * card probe and firmware download) has completed.
 * im_wifi_atbm6162_drv_init() calls im_ble_atbm6162_register() at the end of
 * its init sequence: from that point on the generic im_ble_* layer in
 * code/middleware/net/net_adapter/wireless/ble can drive the radio.
 */
#ifndef IM_BLE_ATBM6162_H
#define IM_BLE_ATBM6162_H

#include "im_error.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Publish the ATBM6162 NimBLE backend as the system BLE driver.
 *
 * Idempotent.  Must be called after the ATBM6162 WiFi driver has initialised
 * the SDIO transport and brought up the combo BLE data path.
 *
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_ble_atbm6162_register(void);

#ifdef __cplusplus
}
#endif

#endif /* IM_BLE_ATBM6162_H */
