/**
 * @file im_setting_ui_net.h
 * @brief Network settings page: Ethernet info, Wi-Fi switch, scan and join.
 *
 * The page only renders snapshots taken through im_setting_wifi.h; every radio
 * operation runs in the Wi-Fi service on the HMI thread.
 */
#ifndef IM_SETTING_UI_NET_H
#define IM_SETTING_UI_NET_H

#include "hmi_service.h"
#include "lvgl.h"
#include "ui_theme_style.h"

/**
 * @brief Register the network settings page's message handling (UI-side entry)
 *
 * Called by the settings page creation flow (im_setting_ui.c -> im_setting_ui_create_net()).
 * It does two things:
 *   1. registers the UI-side handler im_setting_ui_net_msg_handler() with the HMI;
 *   2. calls im_setting_wifi_init(), through which the network module
 *      subscribes to Wi-Fi events and registers the service-side HMI handler.
 * Both calls are idempotent, so rebuilding the page never registers twice.
 */
void im_setting_ui_net_init(void);

/**
 * @brief Called when the "Network" settings page is entered
 *
 * Triggered by a click on the "Network" row of the settings menu and called from
 * app_setting/ui/im_setting_ui.c. Its only job is to refresh the AP list
 * once when the page is opened. The panel layout allows a scan even when
 * connected, so users can switch networks. A disabled Wi-Fi never scans.
 * The scan command itself is an HMI message handled by im_setting_wifi.
 */
void im_setting_ui_net_page_enter(void);

#if UI_LANDSCAPE_PANEL_UI
/* Bind the panel's current-network label, never the nearby AP scan results. */
void im_setting_ui_net_bind_summary(lv_obj_t *label);
#endif

/**
 * @brief Wi-Fi UI-side message handler (IM_HMI_TYPE_WIFI)
 *
 * Registered with the HMI by im_setting_ui_net_init(); the payload semantics are
 * described in app_setting/net/wifi/im_setting_wifi.h.
 */
void im_setting_ui_net_msg_handler(const im_hmi_msg_t *msg);

#endif /* IM_SETTING_UI_NET_H */
