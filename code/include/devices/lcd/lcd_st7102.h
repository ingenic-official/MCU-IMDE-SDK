/**
 * @file lcd_st7102.h
 * @brief ST7102 480x854 MIPI DSI panel public interface.
 */
#ifndef LCD_ST7102_H
#define LCD_ST7102_H

#include "im_gpio.h"
#include "lcd_panel.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief ST7102 BSP-provided runtime signal mapping. */
typedef struct {
    im_gpio_signal_t rst; /**< Hardware reset. */
    im_gpio_signal_t pwr; /**< Optional panel power enable. */
} lcd_st7102_pin_config_t;

/**
 * @brief Bind the BSP-provided GPIO signals used by the ST7102 panel driver.
 *
 * Must be called before using the panel descriptor's init/power_on operations
 * (for example before fb_enable()). GPIO ownership, function and electrical
 * attributes must already be applied by the BSP pinmux initialization.
 * @param cfg Pin configuration. The driver copies the structure.
 * @return IM_OK on success, IM_ERR_ALREADY_EXISTS if already configured,
 *         IM_ERR_INVALID_PARAM for an invalid reset or power signal.
 */
error_code_t lcd_st7102_set_pins(const lcd_st7102_pin_config_t *cfg);

/** @brief Get the ST7102 panel descriptor. */
const lcd_panel_t *lcd_st7102_get_panel(void);

#ifdef __cplusplus
}
#endif

#endif /* LCD_ST7102_H */
