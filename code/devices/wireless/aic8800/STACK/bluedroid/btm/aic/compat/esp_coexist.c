/* STUB: software coexist bits, not AIC PTA; drop when rwnx_set_coex_config_req is wired. */
#include "esp_coexist.h"

#define COEX_ST_TYPE_MAX 3

static uint32_t s_coex_st[COEX_ST_TYPE_MAX];

esp_err_t esp_coex_status_bit_set(esp_coex_status_type_t type, uint32_t status)
{
	if ((int)type < 0 || (int)type >= COEX_ST_TYPE_MAX) {
		return ESP_ERR_INVALID_ARG;
	}
	s_coex_st[type] |= status;
	return ESP_OK;
}

esp_err_t esp_coex_status_bit_clear(esp_coex_status_type_t type, uint32_t status)
{
	if ((int)type < 0 || (int)type >= COEX_ST_TYPE_MAX) {
		return ESP_ERR_INVALID_ARG;
	}
	s_coex_st[type] &= ~status;
	return ESP_OK;
}
