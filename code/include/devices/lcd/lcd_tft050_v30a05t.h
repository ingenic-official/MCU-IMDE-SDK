/**
 * @file lcd_tft050_v30a05t.h
 * @brief TFT050_V30A05T 480x854 MIPI DSI panel public interface.
 */
#ifndef LCD_TFT050_V30A05T_H
#define LCD_TFT050_V30A05T_H

#include "im_gpio.h"
#include "lcd_panel.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief TFT050_V30A05T BSP-provided runtime signal mapping. */
typedef struct {
    im_gpio_signal_t rst; /**< Hardware reset (active level as configured). */
    im_gpio_signal_t pwr; /**< Optional panel power enable. */
} lcd_tft050_v30a05t_pin_config_t;

/**
 * @brief Bind the BSP-provided GPIO signals used by the panel driver.
 *
 * Must be called before using the panel descriptor's init/power_on operations
 * (for example before fb_enable()). May be called at most once. GPIO
 * ownership, function and electrical attributes must already be applied by the
 * BSP pinmux initialization.
 * @param cfg Pin configuration. The driver copies the structure.
 * @return IM_OK on success, IM_ERR_ALREADY_EXISTS if already configured.
 */
error_code_t lcd_tft050_v30a05t_set_pins(const lcd_tft050_v30a05t_pin_config_t *cfg);

/**
 * @brief Get the TFT050_V30A05T panel descriptor.
 *
 * The descriptor binds the driver's panel operations to its static timing and
 * initialization tables. The returned pointer refers to driver-owned static
 * storage, stays valid for the lifetime of the program, and must not be freed
 * or modified by the caller.
 *
 * This function has no side effects; it does not access GPIOs or the DSI bus
 * and may be called from any context. It does not require
 * lcd_tft050_v30a05t_set_pins() first, but the panel operations in the
 * descriptor do: until the pins are configured, operations that drive them
 * return IM_ERR_NOT_READY.
 *
 * @return Pointer to the static panel descriptor; never NULL.
 * @note Thread-safe; the descriptor is read-only.
 */
const lcd_panel_t *lcd_tft050_v30a05t_get_panel(void);

#ifdef __cplusplus
}
#endif

#endif /* LCD_TFT050_V30A05T_H */
