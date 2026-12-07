/**
 * @file board_lcd.h
 * @brief G32S105 EVB MIPI DSI panel board setup.
 *
 * CON4 carries the FW070TFT-V40M12 1024x600 two-lane MIPI DSI panel:
 *
 *   - LCD_3V3 switch: PA03 (PMOS gate, active low);
 *   - panel reset: PA02 (active low);
 *   - backlight boost enable: PA04 (active high);
 *   - MIPI DSI data/clock: dedicated D-PHY pads, no GPIO pinmux needed.
 *
 * The panel driver owns the 3V3 rail through its pin config and toggles it in
 * power_on(); this board layer only binds the pins, registers the DPU
 * framebuffer and drives the backlight.
 */
#ifndef BOARD_G32S105_EVB_LCD_H
#define BOARD_G32S105_EVB_LCD_H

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
 * @note Call from task context, after bsp_pinmux_init().
 */
error_code_t board_lcd_init(void);

/**
 * @brief Turn the panel backlight boost on or off.
 * @param on true to enable PA04, false to disable it.
 * @return IM_OK on success, or the GPIO error.
 * @note Enable it only after the panel has been powered and the first frame
 *       has been presented, otherwise the panel shows undefined content.
 * @note Blocking: busy-waits BOARD_LCD_BACKLIGHT_SETTLE_MS (5 ms) after the
 *       boost rail settles. Call from task context only, never from an ISR.
 */
error_code_t board_lcd_backlight_set(bool on);

#ifdef __cplusplus
}
#endif

#endif /* BOARD_G32S105_EVB_LCD_H */
