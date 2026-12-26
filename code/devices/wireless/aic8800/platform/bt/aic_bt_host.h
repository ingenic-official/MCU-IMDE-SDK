#ifndef AIC_BT_HOST_H
#define AIC_BT_HOST_H

#ifdef __cplusplus
extern "C" {
#endif

int aic_bt_host_start(void);
int aic_bt_host_stop(void);

/* User intent for the Bluedroid host: when set, a host restart (for example
 * after a WiFi reset) also re-applies the BLE advertising/GATT setup. */
void aic_bt_host_set_desired(int on);
int aic_bt_host_desired(void);

#ifdef __cplusplus
}
#endif

#endif
