/**
 * @file lcd_fl7707n.h
 * @brief FL7707N 600x1920 MIPI DSI panel public interface.
 */
#ifndef LCD_FL7707N_H
#define LCD_FL7707N_H
#include "im_gpio.h"
#include "lcd_panel.h"
#define LCD_FL7707N_HOST_WIDTH 600U
#define LCD_FL7707N_VISIBLE_WIDTH 432U
#define LCD_FL7707N_HEIGHT 1920U
#define LCD_FL7707N_PADDING 84U
/* Supplier-confirmed BA first parameter for two data lanes. */
#define FL7707N_2LANE_BA 0x31U
/** @brief FL7707N BSP-provided runtime signal mapping. */
typedef struct {
    im_gpio_signal_t rst; /**< Hardware reset. */
    im_gpio_signal_t pwr; /**< Panel power enable. */
} lcd_fl7707n_pin_config_t;

/**
 * @brief Bind the BSP-provided GPIO signals used by the FL7707N driver.
 *
 * Must be called before lcd_fl7707n_get_panel() and before any panel power or
 * init operation. May be called at most once. GPIO ownership, function and
 * electrical attributes must already be applied by the BSP pinmux initialization.
 *
 * @param cfg Pin configuration. The driver copies the structure.
 * @return IM_OK on success; IM_ERR_ALREADY_EXISTS if already configured;
 *         IM_ERR_INVALID_PARAM for an invalid reset or power signal.
 */
error_code_t lcd_fl7707n_set_pins(const lcd_fl7707n_pin_config_t *cfg);

/** @brief Get the FL7707N panel descriptor. */
const lcd_panel_t *lcd_fl7707n_get_panel(void);

/**
 * @brief Assert panel reset and cut the panel power supply to avoid back-powering.
 *
 * The panel descriptor's user_ctx must be the pin mapping bound by
 * lcd_fl7707n_set_pins(); pass the descriptor returned by
 * lcd_fl7707n_get_panel().
 *
 * @param panel Panel descriptor obtained from lcd_fl7707n_get_panel().
 * @return IM_OK on success; IM_ERR_INVALID_PARAM if panel or its user_ctx is
 *         NULL; IM_ERR_NOT_READY if pins have not been bound; or another error
 *         code from the GPIO operations.
 */
error_code_t lcd_fl7707n_cut_panel_power(const lcd_panel_t *panel);
#endif
