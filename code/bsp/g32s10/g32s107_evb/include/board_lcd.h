/**
 * @file board_lcd.h
 * @brief G32S107 EVB MIPI DSI panel board setup.
 *
 * The 30-pin MIPI connector (CON5) connects the selected MIPI DSI panel:
 *
 *   - LCD_3V3 switch: PB06 (Q4 PMOS gate, active low, also the BOOT_SEL0
 *     strap, deasserted at boot);
 *   - panel reset: PD01 (active low);
 *   - backlight boost (U17) enable: PD00 (active high, through R18);
 *   - MIPI DSI data/clock: dedicated D-PHY pads, no GPIO pinmux needed.
 *
 * The panel driver owns the 3V3 rail through its pin config and toggles it in
 * power_on(); this board layer only binds the pins, registers the DPU
 * framebuffer and drives the backlight.
 */
#ifndef BOARD_G32S107_EVB_LCD_H
#define BOARD_G32S107_EVB_LCD_H

#include <stdbool.h>

#include "im_error.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Bind the panel pins and register the DPU framebuffer device.
 * @return IM_OK on success, or the first panel/framebuffer registration error.
 * @note Idempotent. Call before fb_open(); the actual panel power-on happens
 *       in fb_enable(), and the backlight is off until
 *       board_lcd_backlight_set(true).
 * @note Call from task context, after board_pinmux_init().
 */
error_code_t board_lcd_init(void);

/**
 * @brief Turn the panel backlight boost (U17) on or off.
 * @param on true to enable PD00, false to disable it.
 * @return IM_OK on success, or the GPIO error.
 * @note Enable it only after the panel has been powered and the first frame
 *       has been presented, otherwise the panel shows undefined content.
 * @note The boost also feeds the MIPI D-PHY rail, so turning it off while the
 *       DPU/DSI are running will blank the display.
 */
error_code_t board_lcd_backlight_set(bool on);

#ifdef __cplusplus
}
#endif

#endif /* BOARD_G32S107_EVB_LCD_H */
