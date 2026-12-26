#ifndef ESP_BT_H
#define ESP_BT_H

#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
	ESP_BT_CONTROLLER_STATUS_IDLE = 0,
	ESP_BT_CONTROLLER_STATUS_INITED,
	ESP_BT_CONTROLLER_STATUS_ENABLED
} esp_bt_controller_status_t;

typedef enum {
	ESP_BLE_PWR_TYPE_CONN_HDL0 = 0,
	ESP_BLE_PWR_TYPE_CONN_HDL1,
	ESP_BLE_PWR_TYPE_CONN_HDL2,
	ESP_BLE_PWR_TYPE_CONN_HDL3,
	ESP_BLE_PWR_TYPE_CONN_HDL4,
	ESP_BLE_PWR_TYPE_CONN_HDL5,
	ESP_BLE_PWR_TYPE_CONN_HDL6,
	ESP_BLE_PWR_TYPE_CONN_HDL7,
	ESP_BLE_PWR_TYPE_CONN_HDL8,
	ESP_BLE_PWR_TYPE_ADV,
	ESP_BLE_PWR_TYPE_SCAN,
	ESP_BLE_PWR_TYPE_DEFAULT
} esp_ble_power_type_t;

typedef enum {
	ESP_PWR_LVL_N24 = -24,
	ESP_PWR_LVL_N21 = -21,
	ESP_PWR_LVL_N18 = -18,
	ESP_PWR_LVL_N15 = -15,
	ESP_PWR_LVL_N12 = -12,
	ESP_PWR_LVL_N9  = -9,
	ESP_PWR_LVL_N6  = -6,
	ESP_PWR_LVL_N3  = -3,
	ESP_PWR_LVL_N0  = 0,
	ESP_PWR_LVL_P3  = 3,
	ESP_PWR_LVL_P6  = 6,
	ESP_PWR_LVL_P9  = 9,
	ESP_PWR_LVL_P12 = 12,
	ESP_PWR_LVL_P15 = 15,
	ESP_PWR_LVL_P18 = 18,
	ESP_PWR_LVL_P20 = 20,
	ESP_PWR_LVL_INVALID = 0x7F
} esp_power_level_t;

typedef struct esp_vhci_host_callback {
	void (*notify_host_send_available)(void);
	int (*notify_host_recv)(uint8_t *data, uint16_t len);
} esp_vhci_host_callback_t;

bool esp_vhci_host_check_send_available(void);
void esp_vhci_host_send_packet(uint8_t *data, uint16_t len);
esp_err_t esp_vhci_host_register_callback(const esp_vhci_host_callback_t *callback);
esp_bt_controller_status_t esp_bt_controller_get_status(void);
esp_err_t esp_ble_tx_power_set(esp_ble_power_type_t power_type, esp_power_level_t power_level);
esp_power_level_t esp_ble_tx_power_get(esp_ble_power_type_t power_type);

#ifdef __cplusplus
}
#endif

#endif
