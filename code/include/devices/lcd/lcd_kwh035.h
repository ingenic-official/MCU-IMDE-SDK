/**
 * @file lcd_kwh035.h
 * @brief KWH035 3.5" 320x480 Smart LCD panel public interface.
 */
#ifndef LCD_KWH035_H
#define LCD_KWH035_H

#include "lcd_panel.h"
#include "im_gpio.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief KWH035 BSP-provided runtime signal mapping. */
typedef struct {
    im_gpio_signal_t cs;   /**< Chip-select. */
    im_gpio_signal_t rst;  /**< Hardware reset. */
    im_gpio_signal_t pwr;  /**< Panel power enable. */
} lcd_kwh035_pin_config_t;

/**
 * @brief Bind the BSP-provided GPIO signals used by the KWH035 driver.
 *
 * Must be called before lcd_kwh035_get_panel().  May be called at most once.
 * GPIO ownership, function and electrical attributes must already be applied
 * by the BSP pinmux initialization.
 *
 * @param cfg Pin configuration.  The driver copies the structure.
 * @return IM_OK on success, IM_ERR_ALREADY_EXISTS if already configured.
 */
error_code_t lcd_kwh035_set_pins(const lcd_kwh035_pin_config_t *cfg);

/** @brief Get the KWH035 panel descriptor. */
const lcd_panel_t *lcd_kwh035_get_panel(void);

#ifdef __cplusplus
}
#endif

#endif /* LCD_KWH035_H */
