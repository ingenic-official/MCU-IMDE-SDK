/**
 * @file lv_port_touch.h
 * @brief LVGL touch bring-up shared by the 8.x and 9.x ports.
 */
#ifndef LV_PORT_TOUCH_H
#define LV_PORT_TOUCH_H

#include "im_input.h"
#include "im_touch.h"

/**
 * @brief Start the touch controller and open its input device.
 *
 * The board registers the I2C bus/device and fills @p config; this call only
 * starts the panel driver and opens the input device named by
 * config->input_name.
 *
 * @param panel  Touch controller descriptor exported by the driver.
 * @param config Board wiring and attributes for @p panel.
 * @return Input handle on success; NULL on failure.
 */
im_input_handle_t *lv_port_touch_init(const touch_panel_t *panel,
                                      const touch_panel_config_t *config);

#endif /* LV_PORT_TOUCH_H */
