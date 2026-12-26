#include "aic_bt_gap.h"

#if defined(AIC_FEATURE_BT) && defined(AIC_BT_HOST_BLUEDROID)

#include <string.h>
#include "sdkconfig.h"

#ifndef BLE_42_FEATURE_SUPPORT
#define BLE_42_FEATURE_SUPPORT TRUE
#endif

#include "esp_err.h"
#include "esp_gap_ble_api.h"
#include "im_ble.h"

#include "aic_log.h" /* 平台日志接口: BT 模块 DBG_BT_ERR/DBG_BT_INF */

static const char s_dev_name[] = IM_BLE_DEVICE_NAME;

/* 4A5A0001-B5A3-F393-E0A9-E50E24DCCA9E, little-endian */
static const uint8_t s_prov_svc_uuid[ESP_UUID_LEN_128] = {
	0x9e, 0xca, 0xdc, 0x24, 0x0e, 0xe5, 0xa9, 0xe0,
	0x93, 0xf3, 0xa3, 0xb5, 0x01, 0x00, 0x5a, 0x4a
};

static esp_ble_adv_data_t s_adv_data;
static esp_ble_adv_params_t s_adv_params;
static int s_adv_data_ok;
static int s_adv_allow;
static int s_gap_cb_reg;
static unsigned int s_scan_dur;

/* 从 EIR/广播数据里取设备名 (AD type 0x08 short / 0x09 complete).
 * 返回名首址, *out_len 为长度 (不含结尾符), 找不到返回 NULL */
static const char * adv_find_name(const unsigned char *adv, unsigned char len, unsigned char *out_len)
{
	unsigned char i = 0;

	while ((unsigned char)(i + 1) < len) {
		unsigned char l = adv[i];
		unsigned char t;

		if (l == 0) {
			break;
		}
		/* 长度字段越过缓冲区 (畸形广播数据) 时停止解析,
		 * 避免后续 &adv[i+2] 越界读与 unsigned char 索引回绕 */
		if ((unsigned int)l > (unsigned int)len - (unsigned int)i - 1u) {
			break;
		}
		t = adv[i + 1];
		if ((t == 0x08 || t == 0x09) && l >= 1) {
			const unsigned char *n = &adv[i + 2];
			unsigned char nl = l - 1;
			unsigned char k;

			for (k = 0; k < nl; k++) {
				if (n[k] == '\0') {
					break;
				}
			}
			*out_len = k;
			return (const char *)n;
		}
		i = (unsigned char)(i + 1 + l);
	}
	return NULL;
}

static void try_adv_start(void)
{
	esp_err_t err;

	if (!s_adv_data_ok || !s_adv_allow) {
		return;
	}
	err = esp_ble_gap_start_advertising(&s_adv_params);
	if (err != ESP_OK) {
		DBG_BT_ERR("adv start req err=%d\n", (int)err);
	}
}

static void gap_cb(esp_gap_ble_cb_event_t event, esp_ble_gap_cb_param_t *param)
{
	esp_bt_status_t st;
	esp_err_t err;

	if (param == NULL) {
		return;
	}

	switch (event) {
	case ESP_GAP_BLE_ADV_DATA_SET_COMPLETE_EVT:
		st = param->adv_data_cmpl.status;
		if (st == ESP_BT_STATUS_SUCCESS) {
			s_adv_data_ok = 1;
			try_adv_start();
		}
		break;
	case ESP_GAP_BLE_ADV_START_COMPLETE_EVT:
		DBG_BT_INF("adv start st=%d\n",
		        (int)param->adv_start_cmpl.status);
		break;
	case ESP_GAP_BLE_ADV_STOP_COMPLETE_EVT:
		break;
	case ESP_GAP_BLE_SCAN_PARAM_SET_COMPLETE_EVT:
		err = esp_ble_gap_start_scanning((uint32_t)s_scan_dur);
		if (err != ESP_OK) {
			DBG_BT_ERR("ble scan start req err=%d\n", (int)err);
		}
		break;
	case ESP_GAP_BLE_SCAN_START_COMPLETE_EVT:
		DBG_BT_INF("ble scan start st=%d\n",
		        (int)param->scan_start_cmpl.status);
		break;
	case ESP_GAP_BLE_SCAN_STOP_COMPLETE_EVT:
		DBG_BT_INF("ble scan stopped\n");
		break;
	case ESP_GAP_BLE_SCAN_RESULT_EVT: {
		const struct ble_scan_result_evt_param *r = &param->scan_rst;

		if (r->search_evt == ESP_GAP_SEARCH_INQ_CMPL_EVT) {
			DBG_BT_INF("ble scan done\n");
			break;
		}
		if (r->search_evt == ESP_GAP_SEARCH_INQ_RES_EVT) {
			const char *name;
			unsigned char nl = 0;

			name = adv_find_name(r->ble_adv,
			                     (unsigned char)(r->adv_data_len +
			                                     r->scan_rsp_len),
			                     &nl);
			DBG_BT_INF("ble dev %02x:%02x:%02x:%02x:%02x:%02x rssi=%d type=%u%s%.*s\n",
			        r->bda[0], r->bda[1], r->bda[2],
			        r->bda[3], r->bda[4], r->bda[5],
			        r->rssi, (unsigned)r->ble_addr_type,
			        name ? " name=" : " name=(unknown)",
			        nl, name ? name : "");
		}
		break;
	}
	default:
		break;
	}
}

static void adv_params_init(void)
{
	memset(&s_adv_data, 0, sizeof(s_adv_data));
	s_adv_data.set_scan_rsp = false;
	s_adv_data.include_name = true;
	s_adv_data.include_txpower = false;
	s_adv_data.min_interval = 0x0006;
	s_adv_data.max_interval = 0x0010;
	/* Advertise the provisioning service so the phone can filter on it. */
	s_adv_data.service_uuid_len = ESP_UUID_LEN_128;
	s_adv_data.p_service_uuid = (uint8_t *)s_prov_svc_uuid;
	s_adv_data.flag = (ESP_BLE_ADV_FLAG_GEN_DISC |
	                   ESP_BLE_ADV_FLAG_BREDR_NOT_SPT);

	memset(&s_adv_params, 0, sizeof(s_adv_params));
	s_adv_params.adv_int_min = 0x20;
	s_adv_params.adv_int_max = 0x40;
	s_adv_params.adv_type = ADV_TYPE_IND;
	s_adv_params.own_addr_type = BLE_ADDR_TYPE_PUBLIC;
	s_adv_params.channel_map = ADV_CHNL_ALL;
	s_adv_params.adv_filter_policy = ADV_FILTER_ALLOW_SCAN_ANY_CON_ANY;
}

int aic_bt_gap_adv_go(void)
{
	s_adv_allow = 1;
	try_adv_start();
	return 0;
}

int aic_bt_gap_adv_start(void)
{
	esp_err_t err;

	s_adv_data_ok = 0;
	s_adv_allow = 0;
	adv_params_init();

	err = esp_ble_gap_register_callback(gap_cb);
	if (err != ESP_OK) {
		DBG_BT_ERR("gap register err=%d\n", (int)err);
		return -1;
	}
	s_gap_cb_reg = 1;

	err = esp_ble_gap_set_device_name(s_dev_name);
	if (err != ESP_OK) {
		DBG_BT_ERR("set name err=%d\n", (int)err);
		return -1;
	}

	err = esp_ble_gap_config_adv_data(&s_adv_data);
	if (err != ESP_OK) {
		DBG_BT_ERR("config adv err=%d\n", (int)err);
		return -1;
	}
	return 0;
}

int aic_bt_gap_adv_stop(void)
{
	esp_err_t err;

	err = esp_ble_gap_stop_advertising();
	if (err != ESP_OK) {
		DBG_BT_ERR("adv stop req err=%d\n", (int)err);
		return -1;
	}
	return 0;
}

int aic_bt_gap_scan_start(unsigned int duration_s)
{
	esp_err_t err;
	esp_ble_scan_params_t p;

	if (!s_gap_cb_reg) {
		err = esp_ble_gap_register_callback(gap_cb);
		if (err != ESP_OK) {
			DBG_BT_ERR("gap register err=%d\n", (int)err);
			return -1;
		}
		s_gap_cb_reg = 1;
	}

	s_scan_dur = (duration_s != 0) ? duration_s : 10;

	memset(&p, 0, sizeof(p));
	p.scan_type = BLE_SCAN_TYPE_ACTIVE;
	p.own_addr_type = BLE_ADDR_TYPE_PUBLIC;
	p.scan_filter_policy = BLE_SCAN_FILTER_ALLOW_ALL;
	p.scan_interval = 0x50;  /* 50ms */
	p.scan_window = 0x30;    /* 30ms */
	p.scan_duplicate = BLE_SCAN_DUPLICATE_ENABLE;

	err = esp_ble_gap_set_scan_params(&p);
	if (err != ESP_OK) {
		DBG_BT_ERR("ble scan param err=%d\n", (int)err);
		return -1;
	}
	/* 实际 start_scanning 在 SCAN_PARAM_SET_COMPLETE_EVT 里发起 */
	return 0;
}

int aic_bt_gap_scan_stop(void)
{
	esp_err_t err;

	err = esp_ble_gap_stop_scanning();
	if (err != ESP_OK) {
		DBG_BT_ERR("ble scan stop err=%d\n", (int)err);
		return -1;
	}
	return 0;
}

#else

int aic_bt_gap_adv_start(void)
{
	return 0;
}

int aic_bt_gap_adv_go(void)
{
	return 0;
}

int aic_bt_gap_adv_stop(void)
{
	return 0;
}

int aic_bt_gap_scan_start(unsigned int duration_s)
{
	(void)duration_s;
	return 0;
}

int aic_bt_gap_scan_stop(void)
{
	return 0;
}

#endif
