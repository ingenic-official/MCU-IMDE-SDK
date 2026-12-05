/**
 * @file board_touch.h
 * @brief G32S107 EVB touch panel board setup.
 *
 * The panel FPC carries a touch controller wired to:
 *
 *   - I2C0 on TP_SDA/TP_SCK (PD02/PD03, function 3);
 *   - reset PA01 (active low);
 *   - interrupt PA00 (active low).
 *
 * ST7102 uses 7-bit address 0x55. For GT9xx, INT straps the address during
 * reset: low selects 0x5D, high selects 0x14.
 *
 * The controller has no separate supply enable: its VDD is the LCD_3V3 rail,
 * which the panel driver turns on during fb_enable(). Call
 * board_touch_init() after fb_enable() and board_touch_deinit() before
 * fb_disable().
 */
#ifndef BOARD_G32S107_EVB_TOUCH_H
#define BOARD_G32S107_EVB_TOUCH_H

#include "im_config.h"
#include "im_error.h"
#include "im_touch.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Input device name registered by the selected touch driver. */
#if defined(CONFIG_DEVICE_TOUCH_ST7102)
#define BOARD_TOUCH_INPUT_NAME "st7102"
#else
#define BOARD_TOUCH_INPUT_NAME "gt9xx"
#endif

/**
 * @brief Register the touch I2C bus/device and fill the panel configuration.
 *
 * Use this with board_touch_get_panel() and board_touch_get_config() when
 * another layer owns the driver start, for example the LVGL touch port's
 * lv_port_indev_init(). board_touch_init() is the convenience wrapper that
 * also starts the driver.
 *
 * @return IM_OK on success, IM_ERR_BUSY if teardown must be retried, or a
 *         bus/device registration error.
 * @note Idempotent. Requires LCD_3V3 to be on (framebuffer enabled).
 */
error_code_t board_touch_register(void);

/**
 * @brief Touch controller descriptor exported by the selected driver.
 * @return Descriptor, or NULL before board_touch_register() succeeded.
 */
const touch_panel_t *board_touch_get_panel(void);

/**
 * @brief Board wiring and attributes for the touch controller.
 * @return Board-owned configuration; valid after board_touch_register().
 */
const touch_panel_config_t *board_touch_get_config(void);

/**
 * @brief Register the touch resources if needed and start the driver.
 * @return IM_OK on success, or a bus/device registration or driver error.
 * @note Idempotent. Requires LCD_3V3 to be on (framebuffer enabled).
 * @note The registered input device is named @ref BOARD_TOUCH_INPUT_NAME.
 */
error_code_t board_touch_init(void);

/**
 * @brief Stop the touch driver and release the touch I2C bus and device.
 * @note Safe to call when init failed or was never called.
 * @note If ST7102 teardown fails, call this again before restarting touch.
 */
void board_touch_deinit(void);

#ifdef __cplusplus
}
#endif

#endif /* BOARD_G32S107_EVB_TOUCH_H */
