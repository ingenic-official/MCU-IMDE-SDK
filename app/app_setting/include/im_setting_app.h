/**
 * @file im_setting_app.h
 * @brief Settings application start-up.
 */

#ifndef IM_SETTING_APP_H
#define IM_SETTING_APP_H

/**
 * @brief Start the services the settings pages depend on
 *
 * Brings up the Wi-Fi/BLE/time layers and the settings HMI glue. Subsystems
 * that are configured out are skipped. Call once after im_hmi_service_init()
 * and after the UI has started.
 */
void im_setting_app_init(void);

#endif /* IM_SETTING_APP_H */
