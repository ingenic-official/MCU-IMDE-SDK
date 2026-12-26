#include "aic_bt_gatt.h"

#if defined(AIC_FEATURE_BT) && defined(AIC_BT_HOST_BLUEDROID)

#include <string.h>
#include "esp_err.h"
#include "esp_gatts_api.h"
#include "esp_gatt_defs.h"
#include "im_ble.h"
#include "aic_bt_gap.h"

#include "aic_log.h" /* 平台日志接口: BT 模块 DBG_BT_ERR/DBG_BT_INF */

#define PROV_APP_ID      0x55
#define PROV_NUM_HANDLE  8
#define PROV_BUF_MAX     512

/* 4A5A0001-B5A3-F393-E0A9-E50E24DCCA9E, little-endian */
static const uint8_t s_uuid_svc[ESP_UUID_LEN_128] = {
	0x9e, 0xca, 0xdc, 0x24, 0x0e, 0xe5, 0xa9, 0xe0,
	0x93, 0xf3, 0xa3, 0xb5, 0x01, 0x00, 0x5a, 0x4a
};
/* 4A5A0002-... : phone writes provisioning commands. */
static const uint8_t s_uuid_rx[ESP_UUID_LEN_128] = {
	0x9e, 0xca, 0xdc, 0x24, 0x0e, 0xe5, 0xa9, 0xe0,
	0x93, 0xf3, 0xa3, 0xb5, 0x02, 0x00, 0x5a, 0x4a
};
/* 4A5A0003-... : device notifies results; readable for the last value. */
static const uint8_t s_uuid_tx[ESP_UUID_LEN_128] = {
	0x9e, 0xca, 0xdc, 0x24, 0x0e, 0xe5, 0xa9, 0xe0,
	0x93, 0xf3, 0xa3, 0xb5, 0x03, 0x00, 0x5a, 0x4a
};

static esp_gatt_if_t s_gatts_if = ESP_GATT_IF_NONE;
static uint16_t s_svc_handle;
static uint16_t s_tx_handle;
static uint16_t s_rx_handle;
static uint16_t s_cccd_handle;
static uint16_t s_conn_id;
static int s_have_conn;
static int s_notify_en;
static int s_gatt_started;
static uint8_t s_cccd_val[2];
static esp_attr_value_t s_cccd_attr;
static esp_attr_control_t s_ctrl_app;
static esp_attr_control_t s_ctrl_auto;

/* Last payload notified on TX; replayed on read. */
static uint8_t s_last_notify[PROV_BUF_MAX];

static void uuid128_set(esp_bt_uuid_t *u, const uint8_t *b)
{
	u->len = ESP_UUID_LEN_128;
	memcpy(u->uuid.uuid128, b, ESP_UUID_LEN_128);
}

static int uuid128_is(const esp_bt_uuid_t *u, const uint8_t *b)
{
	if (u->len != ESP_UUID_LEN_128) {
		return 0;
	}
	return memcmp(u->uuid.uuid128, b, ESP_UUID_LEN_128) == 0;
}

static void write_rsp_if_needed(esp_gatt_if_t gatts_if,
                    const struct gatts_write_evt_param *w)
{
	esp_err_t err;

	if (!w->need_rsp) {
		return;
	}
	err = esp_ble_gatts_send_response(gatts_if, w->conn_id, w->trans_id,
	                                  ESP_GATT_OK, NULL);
	(void)err;
}

static void on_write(esp_gatt_if_t gatts_if, esp_ble_gatts_cb_param_t *param)
{
	uint16_t cccd;

	if (param->write.handle == s_cccd_handle) {
		cccd = 0;
		if (param->write.len >= 2 && param->write.value != NULL) {
			cccd = (uint16_t)param->write.value[0] |
			       ((uint16_t)param->write.value[1] << 8);
		}
		s_notify_en = (cccd & 0x0001) ? 1 : 0;
		DBG_BT_INF("[PROV] cccd=0x%04x notify=%d\n", (unsigned)cccd,
		        s_notify_en);
		write_rsp_if_needed(gatts_if, &param->write);
		return;
	}

	if (param->write.handle == s_rx_handle) {
		write_rsp_if_needed(gatts_if, &param->write);
		if (!param->write.is_prep && param->write.value != NULL) {
			im_ble_prov_write_received(param->write.value,
			                           param->write.len);
		}
		return;
	}

	write_rsp_if_needed(gatts_if, &param->write);
}

static void add_tx_char(uint16_t svc)
{
	esp_bt_uuid_t uuid;

	uuid128_set(&uuid, s_uuid_tx);
	(void)esp_ble_gatts_add_char(svc, &uuid, ESP_GATT_PERM_READ,
	                             (ESP_GATT_CHAR_PROP_BIT_READ |
	                              ESP_GATT_CHAR_PROP_BIT_NOTIFY),
	                             NULL, &s_ctrl_app);
}

static void add_rx_char(uint16_t svc)
{
	esp_bt_uuid_t uuid;

	uuid128_set(&uuid, s_uuid_rx);
	(void)esp_ble_gatts_add_char(svc, &uuid,
	                             ESP_GATT_PERM_WRITE,
	                             (ESP_GATT_CHAR_PROP_BIT_WRITE |
	                              ESP_GATT_CHAR_PROP_BIT_WRITE_NR),
	                             NULL, &s_ctrl_app);
}

static void add_cccd(uint16_t svc)
{
	esp_bt_uuid_t uuid;

	memset(&uuid, 0, sizeof(uuid));
	uuid.len = ESP_UUID_LEN_16;
	uuid.uuid.uuid16 = ESP_GATT_UUID_CHAR_CLIENT_CONFIG;
	s_cccd_val[0] = 0;
	s_cccd_val[1] = 0;
	s_cccd_attr.attr_max_len = 2;
	s_cccd_attr.attr_len = 2;
	s_cccd_attr.attr_value = s_cccd_val;
	(void)esp_ble_gatts_add_char_descr(svc, &uuid,
	                                   ESP_GATT_PERM_READ | ESP_GATT_PERM_WRITE,
	                                   &s_cccd_attr, &s_ctrl_auto);
}

static void create_prov(esp_gatt_if_t gatts_if)
{
	esp_gatt_srvc_id_t sid;

	memset(&sid, 0, sizeof(sid));
	sid.is_primary = true;
	sid.id.inst_id = 0;
	uuid128_set(&sid.id.uuid, s_uuid_svc);
	(void)esp_ble_gatts_create_service(gatts_if, &sid, PROV_NUM_HANDLE);
}

static void gatts_cb(esp_gatts_cb_event_t event, esp_gatt_if_t gatts_if,
         esp_ble_gatts_cb_param_t *param)
{
	esp_err_t err;

	if (param == NULL) {
		return;
	}

	switch (event) {
	case ESP_GATTS_REG_EVT:
		if (param->reg.status != ESP_GATT_OK ||
		    gatts_if == ESP_GATT_IF_NONE) {
			DBG_BT_INF("[PROV] reg st=%d\n", (int)param->reg.status);
			return;
		}
		s_gatts_if = gatts_if;
		create_prov(gatts_if);
		break;
	case ESP_GATTS_CREATE_EVT:
		if (param->create.status != ESP_GATT_OK) {
			return;
		}
		s_svc_handle = param->create.service_handle;
		add_tx_char(s_svc_handle);
		break;
	case ESP_GATTS_ADD_CHAR_EVT:
		if (param->add_char.status != ESP_GATT_OK) {
			return;
		}
		if (uuid128_is(&param->add_char.char_uuid, s_uuid_tx)) {
			s_tx_handle = param->add_char.attr_handle;
			add_cccd(s_svc_handle);
		} else if (uuid128_is(&param->add_char.char_uuid, s_uuid_rx)) {
			s_rx_handle = param->add_char.attr_handle;
			err = esp_ble_gatts_start_service(s_svc_handle);
			if (err != ESP_OK) {
				DBG_BT_ERR("[PROV] start svc req err=%d\n", (int)err);
			}
		}
		break;
	case ESP_GATTS_ADD_CHAR_DESCR_EVT:
		if (param->add_char_descr.status != ESP_GATT_OK) {
			return;
		}
		s_cccd_handle = param->add_char_descr.attr_handle;
		add_rx_char(s_svc_handle);
		break;
	case ESP_GATTS_START_EVT:
		DBG_BT_INF("[PROV] start st=%d\n", (int)param->start.status);
		if (param->start.status == ESP_GATT_OK) {
			(void)aic_bt_gap_adv_go();
		}
		break;
	case ESP_GATTS_CONNECT_EVT:
		s_have_conn = 1;
		s_conn_id = param->connect.conn_id;
		s_notify_en = 0;
		DBG_BT_INF("[PROV] connect id=%u\n", (unsigned)s_conn_id);
		break;
	case ESP_GATTS_DISCONNECT_EVT:
		DBG_BT_INF("[PROV] disconnect id=%u reason=%d\n",
		        (unsigned)param->disconnect.conn_id,
		        (int)param->disconnect.reason);
		s_have_conn = 0;
		s_notify_en = 0;
		(void)aic_bt_gap_adv_go();
		break;
	case ESP_GATTS_WRITE_EVT:
		on_write(gatts_if, param);
		break;
	case ESP_GATTS_READ_EVT:
		if (param->read.need_rsp) {
			esp_gatt_rsp_t rsp;

			memset(&rsp, 0, sizeof(rsp));
			rsp.attr_value.handle = param->read.handle;
			if (param->read.handle == s_cccd_handle) {
				rsp.attr_value.len = 2;
				rsp.attr_value.value[0] = s_notify_en ? 0x01 : 0x00;
				rsp.attr_value.value[1] = 0;
			} else if (param->read.handle == s_tx_handle) {
				rsp.attr_value.len = PROV_BUF_MAX;
				memcpy(rsp.attr_value.value, s_last_notify,
				       PROV_BUF_MAX);
			}
			(void)esp_ble_gatts_send_response(gatts_if,
			                                  param->read.conn_id,
			                                  param->read.trans_id,
			                                  ESP_GATT_OK, &rsp);
		}
		break;
	default:
		break;
	}
}

int aic_bt_gatt_start(void)
{
	esp_err_t err;

	if (s_gatt_started) {
		return 0;
	}

	s_gatts_if = ESP_GATT_IF_NONE;
	s_svc_handle = 0;
	s_tx_handle = 0;
	s_rx_handle = 0;
	s_cccd_handle = 0;
	s_have_conn = 0;
	s_notify_en = 0;
	s_ctrl_app.auto_rsp = ESP_GATT_RSP_BY_APP;
	s_ctrl_auto.auto_rsp = ESP_GATT_AUTO_RSP;

	err = esp_ble_gatts_register_callback(gatts_cb);
	if (err != ESP_OK) {
		DBG_BT_ERR("[PROV] gatts register err=%d\n", (int)err);
		return -1;
	}

	err = esp_ble_gatts_app_register(PROV_APP_ID);
	if (err != ESP_OK) {
		DBG_BT_ERR("[PROV] app register err=%d\n", (int)err);
		return -1;
	}
	s_gatt_started = 1;
	return 0;
}

void aic_bt_gatt_reset(void)
{
	s_gatts_if = ESP_GATT_IF_NONE;
	s_svc_handle = 0;
	s_tx_handle = 0;
	s_rx_handle = 0;
	s_cccd_handle = 0;
	s_conn_id = 0;
	s_have_conn = 0;
	s_notify_en = 0;
	s_gatt_started = 0;
}

int aic_bt_gatt_prov_notify(const uint8_t *data, uint16_t len)
{
	esp_err_t err;

	if (data == NULL || len == 0U || len > PROV_BUF_MAX) {
		return -1;
	}

	memcpy(s_last_notify, data, len);

	if (!s_notify_en || !s_have_conn || s_tx_handle == 0) {
		return 0;
	}

	err = esp_ble_gatts_send_indicate(s_gatts_if, s_conn_id, s_tx_handle,
	                                  len, (uint8_t *)data, false);
	if (err != ESP_OK) {
		DBG_BT_ERR("[PROV] notify err=%d\n", (int)err);
		return -1;
	}
	return 0;
}

#else

int aic_bt_gatt_start(void)
{
	return 0;
}

int aic_bt_gatt_prov_notify(const uint8_t *data, uint16_t len)
{
	(void)data;
	(void)len;
	return -1;
}

void aic_bt_gatt_reset(void)
{
}

#endif
