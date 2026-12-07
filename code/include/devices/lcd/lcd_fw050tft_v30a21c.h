/**
 * @file lcd_fw050tft_v30a21c.h
 * @brief FW050TFT-V30A21C (JD9165BA) 5 inch 1024x600 MIPI DSI panel interface.
 */
#ifndef LCD_FW050TFT_V30A21C_H
#define LCD_FW050TFT_V30A21C_H

#include "im_gpio.h"
#include "lcd_panel.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief FW050TFT-V30A21C BSP-provided runtime signal mapping. */
typedef struct {
    im_gpio_signal_t rst; /**< Hardware reset. */
    im_gpio_signal_t pwr; /**< Optional panel power enable. */
} lcd_fw050tft_v30a21c_pin_config_t;

/**
 * @brief Bind the BSP-provided GPIO signals used by the FW050TFT-V30A21C driver.
 *
 * Must be called before lcd_fw050tft_v30a21c_get_panel(). May be called at most once.
 * GPIO ownership, function and electrical attributes must already be applied
 * by the BSP pinmux initialization.
 * @param cfg Pin configuration.  The driver copies the structure.
 * @return IM_OK on success, IM_ERR_ALREADY_EXISTS if already configured,
 *         IM_ERR_INVALID_PARAM if cfg is NULL, rst names an invalid port or
 *         pin, or pwr names a pin that does not exist.
 */
error_code_t lcd_fw050tft_v30a21c_set_pins(const lcd_fw050tft_v30a21c_pin_config_t *cfg);

/** @brief Get the FW050TFT-V30A21C panel descriptor. */
const lcd_panel_t *lcd_fw050tft_v30a21c_get_panel(void);

#ifdef __cplusplus
}
#endif

#endif /* LCD_FW050TFT_V30A21C_H */
