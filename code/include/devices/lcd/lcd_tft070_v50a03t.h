/**
 * @file lcd_tft070_v50a03t.h
 * @brief TFT070-V50A03T (JD9165BA) 7 inch 1024x600 RGB TFT panel interface.
 */
#ifndef LCD_TFT070_V50A03T_H
#define LCD_TFT070_V50A03T_H

#include "im_gpio.h"
#include "lcd_panel.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief TFT070-V50A03T BSP-provided runtime signal mapping. */
typedef struct {
    im_gpio_signal_t rst; /**< Hardware reset, active low. */
    im_gpio_signal_t pwr; /**< Optional panel power enable. */
} lcd_tft070_v50a03t_pin_config_t;

/**
 * @brief Bind the BSP-provided GPIO signals used by the TFT070-V50A03T driver.
 *
 * Must be called before lcd_tft070_v50a03t_get_panel(). May be called at most once.
 * GPIO ownership, function and electrical attributes must already be applied
 * by the BSP pinmux initialization.
 * @param cfg Pin configuration.  The driver copies the structure.
 * @return IM_OK on success, IM_ERR_ALREADY_EXISTS if already configured,
 *         IM_ERR_INVALID_PARAM if cfg is NULL, rst names an invalid port or
 *         pin, or pwr names a pin that does not exist.
 */
error_code_t lcd_tft070_v50a03t_set_pins(const lcd_tft070_v50a03t_pin_config_t *cfg);

/** @brief Get the TFT070-V50A03T panel descriptor. */
const lcd_panel_t *lcd_tft070_v50a03t_get_panel(void);

#ifdef __cplusplus
}
#endif

#endif /* LCD_TFT070_V50A03T_H */
