#include "aic_bt_classic.h"

#if defined(AIC_FEATURE_BT) && defined(AIC_BT_HOST_BLUEDROID)

#include <string.h>

#include "esp_bt_device.h"
#include "esp_err.h"
#include "esp_gap_bt_api.h"
#include "aic_bt_spp.h"

#include "aic_log.h" /* 平台日志接口: BT 模块 DBG_BT_ERR/DBG_BT_INF */

#define AIC_BT_DEV_NAME "AIC-BlueDroid-BREDR"

static int s_started;

/* DISC_RES_EVT 单属性打印辅助: 名字/EIR/RSSI */
static void disc_prop_log(const esp_bt_gap_cb_param_t *param)
{
	int i;
	const char *name = NULL;
	int rssi = 0;
	int has_rssi = 0;

	for (i = 0; i < param->disc_res.num_prop; i++) {
		const esp_bt_gap_dev_prop_t *p = &param->disc_res.prop[i];

		if (p->type == ESP_BT_GAP_DEV_PROP_BDNAME) {
			name = (const char *)p->val;
		} else if (p->type == ESP_BT_GAP_DEV_PROP_EIR && p->val) {
			uint8_t len = 0;
			const char *n = (const char *)esp_bt_gap_resolve_eir_data(
			        (uint8_t *)p->val, ESP_BT_EIR_TYPE_CMPL_LOCAL_NAME,
			        &len);
			if (n == NULL) {
				n = (const char *)esp_bt_gap_resolve_eir_data(
				        (uint8_t *)p->val,
				        ESP_BT_EIR_TYPE_SHORT_LOCAL_NAME, &len);
			}
			if (n != NULL) {
				name = n;
			}
		} else if (p->type == ESP_BT_GAP_DEV_PROP_RSSI && p->val) {
			rssi = *(int8_t *)p->val;
			has_rssi = 1;
		}
	}
	DBG_BT_INF("cl dev %02x:%02x:%02x:%02x:%02x:%02x%s%d%s%s\n",
	        param->disc_res.bda[0], param->disc_res.bda[1],
	        param->disc_res.bda[2], param->disc_res.bda[3],
	        param->disc_res.bda[4], param->disc_res.bda[5],
	        has_rssi ? " rssi=" : "", rssi,
	        name ? " name=" : "", name ? name : "");
}

static void gap_bt_cb(esp_bt_gap_cb_event_t event, esp_bt_gap_cb_param_t *param)
{
	if (event == ESP_BT_GAP_DISC_RES_EVT && param) {
		disc_prop_log(param);
		return;
	}
	if (event == ESP_BT_GAP_DISC_STATE_CHANGED_EVT && param) {
		DBG_BT_INF("inquiry state=%d\n",
		        (int)param->disc_st_chg.state);
		return;
	}
	if (event == ESP_BT_GAP_AUTH_CMPL_EVT && param) {
		DBG_BT_INF("auth st=%d\n", (int)param->auth_cmpl.stat);
		return;
	}
	if (event == ESP_BT_GAP_CFM_REQ_EVT && param) {
		DBG_BT_INF("ssp cfm num=%u\n", (unsigned)param->cfm_req.num_val);
		(void)esp_bt_gap_ssp_confirm_reply(param->cfm_req.bda, true);
		return;
	}
	if (event == ESP_BT_GAP_PIN_REQ_EVT) {
		DBG_BT_INF("pin req (no reply)\n");
		return;
	}
	if (event == ESP_BT_GAP_ACL_CONN_CMPL_STAT_EVT && param) {
		DBG_BT_INF("acl up st=%d h=%u\n",
		        (int)param->acl_conn_cmpl_stat.stat,
		        (unsigned)param->acl_conn_cmpl_stat.handle);
		return;
	}
	if (event == ESP_BT_GAP_ACL_DISCONN_CMPL_STAT_EVT && param) {
		DBG_BT_INF("acl down reason=%d hci=0x%02x h=%u\n",
		        (int)param->acl_disconn_cmpl_stat.reason,
		        (unsigned)(param->acl_disconn_cmpl_stat.reason & 0xff),
		        (unsigned)param->acl_disconn_cmpl_stat.handle);
		return;
	}
}

int aic_bt_classic_start(void)
{
	esp_err_t err;
	esp_bt_eir_data_t eir;

	if (s_started) {
		return 0;
	}

	err = esp_bt_gap_register_callback(gap_bt_cb);
	if (err != ESP_OK) {
		DBG_BT_ERR("classic cb err=%d\n", (int)err);
		return -1;
	}

	err = esp_bt_dev_set_device_name(AIC_BT_DEV_NAME);
	if (err != ESP_OK) {
		DBG_BT_ERR("classic name err=%d\n", (int)err);
		return -1;
	}

	{
		esp_bt_io_cap_t iocap = ESP_BT_IO_CAP_NONE;

		err = esp_bt_gap_set_security_param(ESP_BT_SP_IOCAP_MODE,
		                                       &iocap, sizeof(iocap));
		if (err != ESP_OK) {
			DBG_BT_ERR("classic iocap err=%d\n", (int)err);
			return -1;
		}
	}

	memset(&eir, 0, sizeof(eir));
	eir.fec_required = true;
	eir.include_name = true;
	eir.include_uuid = true; /* Serial Port 0x1101 in inquiry EIR */
	err = esp_bt_gap_config_eir_data(&eir);
	if (err != ESP_OK) {
		DBG_BT_ERR("classic eir err=%d\n", (int)err);
		return -1;
	}

	err = esp_bt_gap_set_scan_mode(ESP_BT_CONNECTABLE,
	                               ESP_BT_GENERAL_DISCOVERABLE);
	if (err != ESP_OK) {
		DBG_BT_ERR("classic scan_mode err=%d\n", (int)err);
		return -1;
	}

	s_started = 1;
	if (aic_bt_spp_start() != 0) {
		return -1;
	}
	return 0;
}

int aic_bt_classic_stop(void)
{
	if (!s_started) {
		return 0;
	}
	(void)aic_bt_spp_stop();
	(void)esp_bt_gap_set_scan_mode(ESP_BT_NON_CONNECTABLE,
	                               ESP_BT_NON_DISCOVERABLE);
	s_started = 0;
	return 0;
}

int aic_bt_classic_scan_start(void)
{
	esp_err_t err;

	if (!s_started) {
		DBG_BT_INF("inquiry need classic started (btstart first)\n");
		return -1;
	}
	/* inq_len 单位 1.28s, 10 ~= 12.8s; num_rsps=0 不限结果数 */
	err = esp_bt_gap_start_discovery(ESP_BT_INQ_MODE_GENERAL_INQUIRY, 10, 0);
	if (err != ESP_OK) {
		DBG_BT_ERR("inquiry start err=%d\n", (int)err);
		return -1;
	}
	return 0;
}

int aic_bt_classic_scan_stop(void)
{
	esp_err_t err;

	err = esp_bt_gap_cancel_discovery();
	if (err != ESP_OK) {
		DBG_BT_ERR("inquiry cancel err=%d\n", (int)err);
		return -1;
	}
	return 0;
}

#else

int aic_bt_classic_start(void)
{
	return 0;
}

int aic_bt_classic_stop(void)
{
	return 0;
}

int aic_bt_classic_scan_start(void)
{
	return 0;
}

int aic_bt_classic_scan_stop(void)
{
	return 0;
}

#endif
