/**
 * @file im_ble_skw6621.h
 * @brief SKW6621 BLE backend on the dual-mode BTstack host.
 *
 * The SKW6621 shares its SDIO transport with WiFi, so the BLE backend can only
 * be brought up once the vendor WiFi driver (and therefore the SDIO card
 * probe) has completed.  im_wifi_skw6621_drv_init() calls
 * im_ble_skw6621_register() at the end of its init sequence: from that point
 * on the generic im_ble_* layer in code/middleware/net/net_adapter/wireless/ble
 * can drive the radio.
 *
 * The LE host itself lives in the dual-mode BTstack archive shared with
 * classic Bluetooth; the only host-side setup hook is
 * im_ble_skw6621_stack_init().
 */
#ifndef IM_BLE_SKW6621_H
#define IM_BLE_SKW6621_H

#include "im_error.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Install the provisioning ATT database and advertising data.
 *
 * Host task only, called from swtbt_stack_demos_init() before HCI power-on.
 * Idempotent.
 */
void im_ble_skw6621_stack_init(void);

/**
 * @brief Publish the SKW6621 BLE backend as the system BLE driver.
 *
 * Idempotent.  Must be called after the SKW6621 WiFi driver has initialised
 * the SDIO transport.
 *
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_ble_skw6621_register(void);

#ifdef __cplusplus
}
#endif

#endif /* IM_BLE_SKW6621_H */
