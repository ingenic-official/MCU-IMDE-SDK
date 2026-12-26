#include "aic_bt_host.h"

#include "os/mutex.h"
#include "os/thread.h"

/* The vendor WiFi task and the SDK BLE adapter can both call start/stop.
 * esp_bluedroid_init()/enable() are not re-entrant, so serialise them. */
static DEFINE_MUTEX(s_host_lock);

#if defined(AIC_FEATURE_BT) && defined(AIC_BT_HOST_BLUEDROID)
#include "esp_bt_main.h"
#include "bt_api.h"
#include "aic_hci.h"
#include "aic_bt_gap.h"
#include "aic_bt_gatt.h"

#include "aic_log.h" /* 平台日志接口: BT 模块 DBG_BT_ERR/DBG_BT_INF */

/* Last user intent; survives a host stop/restart so the BLE advertising and
 * GATT setup are re-applied after a WiFi reset. */
static volatile int s_desired;

void aic_bt_host_set_desired(int on)
{
	s_desired = on;
}

int aic_bt_host_desired(void)
{
	return s_desired;
}

/* aic_wifi_init() runs aicwf_rtos_remove_all(), which deletes every tracked
 * OSI task/timer/queue.  Starting Bluedroid while the vendor WiFi task is
 * still opening would have its HCI command timer deleted mid-flight
 * ("invalid timer cmd_rsp").  Wait for the WiFi bring-up to settle; the same
 * delay is what the NimBLE integration used. */
#define AIC_BT_SETTLE_MS 1000U

static int bluedroid_host_start(void)
{
	esp_err_t err;
	esp_bluedroid_status_t st;
	int fw;
	int was_enabled;

	fw = aic_bt_fw_ready();
	if (!fw) {
		DBG_BT_ERR("fw not ready\n");
		return -1;
	}

	st = esp_bluedroid_get_status();
	was_enabled = (st == ESP_BLUEDROID_STATUS_ENABLED);
	if (st != ESP_BLUEDROID_STATUS_ENABLED) {
		os_msleep(AIC_BT_SETTLE_MS);

		fw = aic_bt_fw_ready();
		if (!fw) {
			DBG_BT_ERR("fw not ready after settle\n");
			return -1;
		}

		if (st == ESP_BLUEDROID_STATUS_UNINITIALIZED) {
			err = esp_bluedroid_init();
			if (err != ESP_OK) {
				DBG_BT_ERR("init err=%d\n", (int)err);
				return -1;
			}
		}

		err = esp_bluedroid_enable();
		if (err != ESP_OK) {
			DBG_BT_ERR("enable err=%d\n", (int)err);
			return -1;
		}
		DBG_BT_INF("enabled\n");
	}

	/* Re-apply the BLE setup after a host restart (WiFi reset path).  When the
	 * host was already up, the im_ble backend drives advertising itself. */
	if (!was_enabled && aic_bt_host_desired()) {
		if (aic_bt_gap_adv_start() != 0) {
			return -1;
		}
		if (aic_bt_gatt_start() != 0) {
			return -1;
		}
	}
	return 0;
}

static int bluedroid_host_stop(void)
{
	esp_err_t err;
	esp_bluedroid_status_t st;

	st = esp_bluedroid_get_status();
	if (st == ESP_BLUEDROID_STATUS_UNINITIALIZED) {
		(void)aic_hci_deinit();
		return 0;
	}

	if (st == ESP_BLUEDROID_STATUS_ENABLED) {
		(void)aic_bt_gap_adv_stop();

		err = esp_bluedroid_disable();
		if (err != ESP_OK) {
			DBG_BT_ERR("disable err=%d\n", (int)err);
			return -1;
		}
	}

	err = esp_bluedroid_deinit();
	if (err != ESP_OK) {
		DBG_BT_ERR("deinit err=%d\n", (int)err);
		return -1;
	}

	(void)aic_hci_deinit();
	aic_bt_gatt_reset();
	return 0;
}
#endif

int aic_bt_host_start(void)
{
	int ret;

	os_mutex_lock(&s_host_lock);
#if defined(AIC_FEATURE_BT) && defined(AIC_BT_HOST_BLUEDROID)
	ret = bluedroid_host_start();
#else
	ret = 0;
#endif
	os_mutex_unlock(&s_host_lock);
	return ret;
}

int aic_bt_host_stop(void)
{
	int ret;

	os_mutex_lock(&s_host_lock);
#if defined(AIC_FEATURE_BT) && defined(AIC_BT_HOST_BLUEDROID)
	ret = bluedroid_host_stop();
#else
	ret = 0;
#endif
	os_mutex_unlock(&s_host_lock);
	return ret;
}
