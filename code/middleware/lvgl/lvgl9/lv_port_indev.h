/**
 * @file lv_port_indev.h
 * @brief LVGL 9.x touch input port interface.
 */
#ifndef LV_PORT_INDEV_H
#define LV_PORT_INDEV_H

#include "im_error.h"
#include "im_touch.h"

/**
 * @brief Register the touch controller as an LVGL 9.x pointer input.
 *
 * Starts the panel through lv_port_touch_init() and creates a pointer indev
 * that reads the input device named by config->input_name. Call after
 * lv_init() and after lv_port_disp_init().
 *
 * @param panel  Touch controller descriptor exported by the driver.
 * @param config Board wiring and attributes for @p panel.
 * @return IM_OK on success; IM_ERR_NOT_FOUND when the touch device cannot be
 *         opened, IM_ERR_NO_MEMORY when the indev cannot be created.
 */
error_code_t lv_port_indev_init(const touch_panel_t *panel,
                                const touch_panel_config_t *config);

#endif /* LV_PORT_INDEV_H */
