#include "esp_bt.h"
#include "aic_hci.h"

#include "aic_log.h" /* 平台日志接口: BT 模块 DBG_BT_ERR/DBG_BT_INF */

static const esp_vhci_host_callback_t *s_vhci_cb;

static void h4_from_controller(uint8_t *h4, uint16_t len)
{
	if (s_vhci_cb != NULL && s_vhci_cb->notify_host_recv != NULL) {
		(void)s_vhci_cb->notify_host_recv(h4, len);
	}
}

bool esp_vhci_host_check_send_available(void)
{
	return true;
}

void esp_vhci_host_send_packet(uint8_t *data, uint16_t len)
{
	(void)aic_hci_send_h4(data, len);
}

esp_err_t esp_vhci_host_register_callback(const esp_vhci_host_callback_t *callback)
{
	s_vhci_cb = callback;
	aic_hci_set_rx_h4_cb(h4_from_controller);
	/* aic_hci_init() 幂等 (已初始化直接返回 0), 不做"只初始化一次"缓存:
	 * 外部 (NimBLE/Zephyr/平台) 调用过 aic_hci_deinit() 后, Bluedroid 再次
	 * start 必须重新拉起传输层, 否则 H4 收发不可用。 */
	if (aic_hci_init() != 0) {
		DBG_BT_ERR("vhci aic_hci_init fail\n");
		return ESP_FAIL;
	}
	if (s_vhci_cb != NULL && s_vhci_cb->notify_host_send_available != NULL) {
		s_vhci_cb->notify_host_send_available();
	}
	return ESP_OK;
}

esp_bt_controller_status_t esp_bt_controller_get_status(void)
{
	return ESP_BT_CONTROLLER_STATUS_ENABLED;
}

/* STUB: software dBm, not AIC RF; drop when HCI/RF TX power is wired. */
#define BLE_PWR_TYPE_COUNT ((int)ESP_BLE_PWR_TYPE_DEFAULT + 1)

static esp_power_level_t s_ble_tx_pwr[BLE_PWR_TYPE_COUNT];
static int s_ble_tx_pwr_inited;

static void ble_tx_pwr_init(void)
{
	int i;

	if (s_ble_tx_pwr_inited) {
		return;
	}
	for (i = 0; i < BLE_PWR_TYPE_COUNT; i++) {
		s_ble_tx_pwr[i] = ESP_PWR_LVL_N0;
	}
	s_ble_tx_pwr_inited = 1;
}

esp_err_t esp_ble_tx_power_set(esp_ble_power_type_t power_type, esp_power_level_t power_level)
{
	ble_tx_pwr_init();
	if ((int)power_type < 0 || (int)power_type >= BLE_PWR_TYPE_COUNT) {
		return ESP_ERR_INVALID_ARG;
	}
	s_ble_tx_pwr[power_type] = power_level;
	return ESP_OK;
}

esp_power_level_t esp_ble_tx_power_get(esp_ble_power_type_t power_type)
{
	ble_tx_pwr_init();
	if ((int)power_type < 0 || (int)power_type >= BLE_PWR_TYPE_COUNT) {
		return ESP_PWR_LVL_INVALID;
	}
	return s_ble_tx_pwr[power_type];
}
