/**
 * @file im_setting_ui_upgrade.h
 * @brief Upgrade status page shown while the upgrade service streams a package.
 */

#ifndef IM_SETTING_UI_UPGRADE_H
#define IM_SETTING_UI_UPGRADE_H

#include "upgrade_local.h"

/**
 * @brief Show the upgrade status page
 *
 * Creates the page on first use and leaves an existing one untouched.
 *
 * @return 0 on success, -1 when the page could not be created
 */
int im_setting_ui_upgrade_open_page(void);

/**
 * @brief Close the upgrade status page
 *
 * Takes the LVGL mutex internally; safe to call from the HMI thread.
 */
void im_setting_ui_upgrade_close_page(void);

/**
 * @brief Update the upgrade status page
 * @param percent Upgrade progress in percent, 0-100
 * @param status Upgrade status, see the enum definition
 * @return 0 on success, -1 for an out-of-range percent or status
 */
int im_setting_ui_upgrade_update_page(int percent, upgrade_status_enum_t status);

/**
 * @brief Register the upgrade UI handler with HMI
 *
 * Called by the upgrade service init before the upgrade thread is created; the
 * HMI registry must already exist, i.e. this has to happen after
 * im_hmi_service_init().
 *
 * @return 0 on success, -1 on failure
 */
int im_setting_ui_upgrade_register(void);

#endif /* IM_SETTING_UI_UPGRADE_H */
