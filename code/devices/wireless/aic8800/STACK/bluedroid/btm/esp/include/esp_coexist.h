/* STUB: coexist API; impl is software bitfield. drop when AIC PTA is wired. */
#ifndef ESP_COEXIST_H
#define ESP_COEXIST_H

#include <stdint.h>
#include "esp_err.h"

typedef enum {
	ESP_COEX_ST_TYPE_WIFI = 0,
	ESP_COEX_ST_TYPE_BLE,
	ESP_COEX_ST_TYPE_BT,
} esp_coex_status_type_t;

#define ESP_COEX_BT_ST_A2DP_STREAMING  0x10
#define ESP_COEX_BT_ST_A2DP_PAUSED     0x20

esp_err_t esp_coex_status_bit_set(esp_coex_status_type_t type, uint32_t status);
esp_err_t esp_coex_status_bit_clear(esp_coex_status_type_t type, uint32_t status);

#endif
