/**
 * @file im_setting_ui_custom.h
 * @brief Custom settings page entry point.
 */

#ifndef IM_SETTING_UI_CUSTOM_H
#define IM_SETTING_UI_CUSTOM_H

#include "lvgl.h"

/**
 * @brief Create the application-defined custom settings sub-page
 * @param parent Parent object of the sub-page
 * @return The created page, or NULL when the page could not be built
 */
lv_obj_t *im_setting_ui_create_custom(lv_obj_t *parent);

#endif /* IM_SETTING_UI_CUSTOM_H */
