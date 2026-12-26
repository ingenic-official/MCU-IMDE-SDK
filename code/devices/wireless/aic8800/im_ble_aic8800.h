/**
 * @file im_ble_aic8800.h
 * @brief AIC8800 BLE backend registration.
 *
 * The AIC8800 shares its SDIO transport with WiFi and loads the BT patch from
 * the vendor driver, so the BLE host can only be brought up after the WiFi
 * driver init has completed.  im_wifi_aic8800_drv_init() calls
 * im_ble_aic8800_register() at the end of its init sequence: from that point
 * on the generic im_ble_* layer in
 * code/middleware/net/net_adapter/wireless/ble can drive the radio.
 */
#ifndef IM_BLE_AIC8800_H
#define IM_BLE_AIC8800_H

#include "im_error.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Publish the AIC8800 Bluedroid BLE backend as the system BLE driver.
 *
 * Idempotent.  Must be called after the AIC8800 WiFi driver has loaded the BT
 * patch and initialised the SDIO transport.
 *
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_ble_aic8800_register(void);

#ifdef __cplusplus
}
#endif

#endif /* IM_BLE_AIC8800_H */
