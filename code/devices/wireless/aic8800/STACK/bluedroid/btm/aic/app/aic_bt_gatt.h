#ifndef AIC_BT_GATT_H
#define AIC_BT_GATT_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

int aic_bt_gatt_start(void);

/* Clear the registration/handle state after esp_bluedroid_deinit(). */
void aic_bt_gatt_reset(void);

/* Notify the provisioning TX characteristic and remember the value for reads. */
int aic_bt_gatt_prov_notify(const uint8_t *data, uint16_t len);

#ifdef __cplusplus
}
#endif

#endif
