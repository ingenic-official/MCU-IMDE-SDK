/**
 * @file im_setting_ui_bluetooth.h
 * @brief BLE provisioning settings page.
 *
 * Classic Bluetooth has its own application; this page only carries the BLE
 * provisioning switch.
 */

#ifndef IM_SETTING_UI_BLUETOOTH_H
#define IM_SETTING_UI_BLUETOOTH_H

#include "lvgl.h"

#define UI_SETTING_BLUETOOTH_ICON "setting/pic/ble_on_20x20.png"

/**
 * @brief Register the Bluetooth UI and service message handlers
 *
 * Registers the UI-side handlers with the HMI and calls im_setting_ble_init(),
 * which registers the service-side handler and arms the status-bar refresh
 * timer. The call is idempotent, so a settings page rebuild never registers
 * twice.
 */
void im_setting_ui_bluetooth_init(void);

/**
 * @brief Create the Bluetooth settings page
 * @param parent Parent object
 * @return The Bluetooth settings page object, or NULL when the page cannot be
 *         built
 */
lv_obj_t *im_setting_ui_create_bluetooth(lv_obj_t *parent);

#endif /* IM_SETTING_UI_BLUETOOTH_H */
