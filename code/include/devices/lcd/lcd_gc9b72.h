/**
 * @file lcd_gc9b72.h
 * @brief GC9B72 320x386 MIPI DSI panel interface.
 */
#ifndef LCD_GC9B72_H
#define LCD_GC9B72_H

#include "im_error.h"
#include "im_gpio.h"
#include "lcd_panel.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief BSP-provided GPIO signals. The BSP retains backlight control. */
typedef struct {
    im_gpio_signal_t rst; /**< Hardware reset; bind with active-low polarity. */
    im_gpio_signal_t pwr; /**< Panel power enable, or IM_GPIO_PORT_INVALID. */
} lcd_gc9b72_pin_config_t;

/**
 * @brief Bind the panel GPIO signals after BSP pinmux initialization.
 * @param cfg Pin configuration, copied by the driver.
 * @return IM_OK, IM_ERR_ALREADY_EXISTS, or IM_ERR_INVALID_PARAM.
 * @note Call once from the board initialization thread after pinmux setup.
 *       Complete pin binding before enabling the framebuffer.
 */
error_code_t lcd_gc9b72_set_pins(const lcd_gc9b72_pin_config_t *cfg);

/**
 * @brief Get the GC9B72 panel descriptor.
 * @return Pointer to a read-only, static descriptor owned by the driver.
 * @note This getter does not configure hardware. Bind the GPIOs before use.
 */
const lcd_panel_t *lcd_gc9b72_get_panel(void);

#ifdef __cplusplus
}
#endif

#endif /* LCD_GC9B72_H */
