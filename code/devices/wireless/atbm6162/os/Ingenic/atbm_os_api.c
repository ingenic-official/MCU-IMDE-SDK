/**
 * @file atbm_os_api.c
 * @brief ATBM OS-level helpers — Phase 6 event callback integration.
 *
 * Provides atbm_priv_get_netif() for the skbuf netif chain and
 * atbmwifi_event_OsCallback() to forward WiFi events to the proj
 * middleware via im_wireless_driver_callback_t.
 *
 * Ported from fpga_test/.../atbm6162/os/Ingenic/atbm_os_api.c.
 * Adaptations for proj:
 *  - wireless_ops_get()     → im_wireless_ops_get()
 *  - wireless_driver_cb      → im_wireless_driver_callback_t
 *  - DRV_EVENT_*             → IM_WIRELESS_DRV_EVENT_*
 *  - wireless.h              → devices/wireless/im_wireless.h
 *  - cmd_atbm_api/cmd_atbm_api_init → removed (replaced by im_shell_cmd_wifi.c)
 */
#include <stdlib.h>
#include "atbm_hal.h"
#include "atbm_sysops.h"
#include "devices/wireless/im_wireless.h"

extern struct atbmwifi_common g_hw_prv;

/**
 * @brief Return the lwIP netif stored in the ATBM net device.
 *
 * Used by the skbuf netif integration (atbm_os_skbuf.c) to access
 * the netif for TX/RX operations.
 */
struct netif *atbm_priv_get_netif(struct atbm_net_device *dev)
{
	return dev->nif;
}

/**
 * @brief Forward ATBM WiFi events to the proj middleware.
 *
 * Called by atbmwifi_event_uplayer() (atbm_api.c:102) after the
 * vendor's internal event dispatch.  Translates ATBM event IDs into
 * im_wireless_driver_event_t callbacks.
 *
 * STA-mode SCANDONE is the most important path — it triggers
 * scan-result reporting and the middleware's scan-complete callback.
 */
int atbmwifi_event_OsCallback(atbm_void *prv, int eventid, atbm_void *param)
{
	struct atbmwifi_vif *priv = (struct atbmwifi_vif *)prv;
	const struct im_wireless_ops *wireless_ops = im_wireless_ops_get();

	(void)param;

		if (atbmwifi_is_ap_mode(priv->iftype)) {
		switch (eventid) {
		case ATBM_WIFI_DEAUTH_EVENT:
			wifi_printk(WIFI_ALWAYS, "event_OsCallback DEAUTH\n");
			break;
		case ATBM_WIFI_AUTH_EVENT:
			break;
		case ATBM_WIFI_ASSOC_EVENT:
			break;
		case ATBM_WIFI_ASSOCRSP_TXOK_EVENT:
			break;
		case ATBM_WIFI_DEASSOC_EVENT:
			break;
		case ATBM_WIFI_JOIN_EVENT:
			wifi_printk(WIFI_ALWAYS, "ATBM_WIFI_JOIN_EVENT\n");
			break;
		default:
			break;
		}
	} else {
		switch (eventid) {
		case ATBM_WIFI_SCANSTART_EVENT:
			break;
		case ATBM_WIFI_SCANDONE_EVENT:
			if (priv->scan_no_connect == 1) {
				if (wireless_ops && wireless_ops->scan_result_report) {
					wireless_ops->scan_result_report();
				}
				{
					im_wireless_driver_callback_t driver_cb =
						driver_get_callback();
					if (driver_cb != NULL) {
						driver_cb(
							IM_WIRELESS_DRV_EVENT_SCAN_COMPLETE,
							NULL);
					}
				}
			}
			break;
		case ATBM_WIFI_DEAUTH_EVENT:
			break;
		case ATBM_WIFI_AUTH_EVENT:
			break;
		case ATBM_WIFI_ASSOC_EVENT:
			break;
		case ATBM_WIFI_DEASSOC_EVENT:
			break;
		case ATBM_WIFI_JOIN_EVENT:
			wifi_printk(WIFI_ALWAYS, "ATBM_WIFI_JOIN_EVENT\n");
			break;
		case ATBM_WIFI_SMARTCONFIG_SUCCESS:
			break;
#if CONFIG_WPS
		case ATBM_WIFI_WPS_SUCCESS:
			{
				struct atbm_wpa_ssid *ssid =
					(struct atbm_wpa_ssid *)param;
				atbm_wifi_sta_join_ap(ssid->ssid, NULL, 0, 0,
				                      ssid->passphrase);
			}
			break;
#endif
		default:
			break;
		}
	}

	return 0;
}

atbm_uint32 atbm_os_random(void)
{
	atbm_uint32 data = (atbm_uint32)(rand() / 3);
	return data >> 1;
}
