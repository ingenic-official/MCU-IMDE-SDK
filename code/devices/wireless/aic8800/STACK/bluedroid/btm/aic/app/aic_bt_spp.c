#include "aic_bt_spp.h"

#if defined(AIC_FEATURE_BT) && defined(AIC_BT_HOST_BLUEDROID)

#include <stdbool.h>

#include "esp_err.h"
#include "esp_spp_api.h"

#include "aic_log.h" /* 平台日志接口: BT 模块 DBG_BT_ERR/DBG_BT_INF */

#define AIC_SPP_NAME "AIC-SPP"

static int s_inited;
static uint32_t s_handle;

static void spp_cb(esp_spp_cb_event_t event, esp_spp_cb_param_t *param)
{
	esp_err_t err;

	if (event == ESP_SPP_INIT_EVT) {
		if (param && param->init.status == ESP_SPP_SUCCESS) {
			err = esp_spp_start_srv(ESP_SPP_SEC_AUTHENTICATE | ESP_SPP_SEC_ENCRYPT,
			                        ESP_SPP_ROLE_SLAVE, 0, AIC_SPP_NAME);
			if (err != ESP_OK) {
				DBG_BT_ERR("[SPP] start_srv err=%d\n", (int)err);
			}
		}
		return;
	}
	if (event == ESP_SPP_START_EVT) {
		DBG_BT_INF("[SPP] srv start st=%d scn=%u\n",
		        param ? (int)param->start.status : -1,
		        param ? (unsigned)param->start.scn : 0);
		return;
	}
	if (event == ESP_SPP_SRV_OPEN_EVT) {
		s_handle = param ? param->srv_open.handle : 0;
		DBG_BT_INF("[SPP] open st=%d h=%u\n",
		        param ? (int)param->srv_open.status : -1,
		        (unsigned)s_handle);
		return;
	}
	if (event == ESP_SPP_CLOSE_EVT) {
		DBG_BT_INF("[SPP] close st=%d\n",
		        param ? (int)param->close.status : -1);
		s_handle = 0;
		return;
	}
	if (event == ESP_SPP_DATA_IND_EVT && param) {
		uint16_t n = param->data_ind.len;
		unsigned b0 = 0;
		unsigned b1 = 0;

		if (n > 0 && param->data_ind.data) {
			b0 = param->data_ind.data[0];
		}
		if (n > 1 && param->data_ind.data) {
			b1 = param->data_ind.data[1];
		}
		DBG_BT_INF("[SPP] RX n=%u %02x %02x\n", (unsigned)n, b0, b1);
		if (s_handle && n > 0 && param->data_ind.data) {
			err = esp_spp_write(s_handle, (int)n, param->data_ind.data);
			if (err != ESP_OK) {
				DBG_BT_ERR("[SPP] TX err=%d\n", (int)err);
			}
		}
		return;
	}
}

int aic_bt_spp_start(void)
{
	esp_err_t err;
	esp_spp_cfg_t cfg;

	if (s_inited) {
		return 0;
	}

	err = esp_spp_register_callback(spp_cb);
	if (err != ESP_OK) {
		DBG_BT_ERR("[SPP] cb err=%d\n", (int)err);
		return -1;
	}

	cfg.mode = ESP_SPP_MODE_CB;
	cfg.enable_l2cap_ertm = false;
	cfg.tx_buffer_size = ESP_SPP_MIN_TX_BUFFER_SIZE;
	err = esp_spp_enhanced_init(&cfg);
	if (err != ESP_OK) {
		DBG_BT_ERR("[SPP] init err=%d\n", (int)err);
		return -1;
	}
	s_inited = 1;
	return 0;
}

int aic_bt_spp_stop(void)
{
	if (!s_inited) {
		return 0;
	}
	(void)esp_spp_stop_srv();
	s_handle = 0;
	s_inited = 0;
	return 0;
}

#else

int aic_bt_spp_start(void)
{
	return 0;
}

int aic_bt_spp_stop(void)
{
	return 0;
}

#endif
