/**
 * @file im_ble_aic8800_bluedroid.c
 * @brief AIC8800 BLE backend on the vendor Bluedroid host stack.
 *
 * The AIC8800D80 module on this board runs an LE-only controller firmware
 * (BR/EDR not supported, HCI 0x1004/0x1005 rejected), so the Bluedroid stack
 * is built with classic disabled.  This file publishes the im_ble_ops_t table
 * on top of the vendor application glue:
 *
 *  - aic_bt_host.c      host bring-up/teardown (esp_bluedroid_init/enable)
 *  - aic_bt_gap.c       advertising (JZ provisioning service UUID)
 *  - aic_bt_gatt.c      provisioning GATT service, writes -> im_ble_prov_*
 *
 * The BT patch is loaded by the vendor WiFi driver; the backend is registered
 * at the end of im_wifi_aic8800_drv_init().
 */

#include "im_ble.h"
#include "im_ble_aic8800.h"

#include "im_log.h"

#include "aic_bt_host.h"
#include "aic_bt_gap.h"
#include "aic_bt_gatt.h"

static volatile int s_enabled;

static error_code_t aic8800_ble_init(void)
{
	if (aic_bt_host_start() != 0) {
		return IM_ERR_NOT_READY;
	}
	return IM_OK;
}

static error_code_t aic8800_ble_deinit(void)
{
	s_enabled = 0;
	aic_bt_host_set_desired(0);
	if (aic_bt_host_stop() != 0) {
		return IM_ERR_IO;
	}
	return IM_OK;
}

static im_ble_state_t aic8800_ble_state_get(void)
{
	return s_enabled ? IM_BLE_STATE_ENABLED : IM_BLE_STATE_DISABLED;
}

static error_code_t aic8800_ble_peripheral_start(void)
{
	s_enabled = 1;
	aic_bt_host_set_desired(1);

	if (aic_bt_host_start() != 0) {
		return IM_ERR_NOT_READY;
	}
	if (aic_bt_gap_adv_start() != 0) {
		return IM_ERR_IO;
	}
	if (aic_bt_gatt_start() != 0) {
		return IM_ERR_IO;
	}
	return IM_OK;
}

static error_code_t aic8800_ble_peripheral_stop(void)
{
	s_enabled = 0;
	aic_bt_host_set_desired(0);

	if (aic_bt_gap_adv_stop() != 0) {
		return IM_ERR_IO;
	}
	return IM_OK;
}

static error_code_t aic8800_ble_prov_notify(const uint8_t *data, uint16_t len)
{
	if (aic_bt_gatt_prov_notify(data, len) != 0) {
		return IM_ERR_NOT_READY;
	}
	return IM_OK;
}

static const im_ble_ops_t s_aic8800_ble_ops = {
	.init             = aic8800_ble_init,
	.deinit           = aic8800_ble_deinit,
	.state_get        = aic8800_ble_state_get,
	.peripheral_start = aic8800_ble_peripheral_start,
	.peripheral_stop  = aic8800_ble_peripheral_stop,
	.prov_notify      = aic8800_ble_prov_notify,
};

error_code_t im_ble_aic8800_register(void)
{
	return im_ble_register_ops(&s_aic8800_ble_ops);
}
