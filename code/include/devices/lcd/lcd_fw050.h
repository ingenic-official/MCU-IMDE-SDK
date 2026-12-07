/**
 * @file lcd_fw050.h
 * @brief FW050 720x1280 MIPI DSI panel public interface.
 */
#ifndef LCD_FW050_H
#define LCD_FW050_H

#include "im_gpio.h"
#include "lcd_panel.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief FW050 BSP-provided runtime signal mapping. */
typedef struct {
    im_gpio_signal_t rst; /**< Hardware reset. */
    im_gpio_signal_t pwr; /**< Optional panel power enable. */
} lcd_fw050_pin_config_t;

/**
 * @brief Bind the BSP-provided GPIO signals used by the FW050 driver.
 *
 * Must be called before lcd_fw050_get_panel(). May be called at most once.
 * GPIO ownership, function and electrical attributes must already be applied
 * by the BSP pinmux initialization.
 * @param cfg Pin configuration.  The driver copies the structure.
 * @return IM_OK on success, IM_ERR_ALREADY_EXISTS if already configured.
 */
error_code_t lcd_fw050_set_pins(const lcd_fw050_pin_config_t *cfg);

/** @brief Get the FW050 panel descriptor. */
const lcd_panel_t *lcd_fw050_get_panel(void);

#ifdef __cplusplus
}
#endif

#endif /* LCD_FW050_H */
