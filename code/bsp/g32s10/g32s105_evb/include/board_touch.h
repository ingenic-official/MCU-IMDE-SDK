/**
 * @file board_touch.h
 * @brief G32S105 EVB touch panel board setup.
 *
 * The panel FPC carries a touch controller wired to:
 *
 *   - I2C2 on PA14/PA15;
 *   - reset PA13 (active low);
 *   - interrupt PA12 (active low).
 *
 * GT9xx uses 7-bit address 0x5D, selected by INT during reset.
 *
 * The controller has no separate supply enable: its VDD is the LCD_3V3 rail,
 * which the panel driver turns on during fb_enable(). Call
 * board_touch_init() after fb_enable() and board_touch_deinit() before
 * fb_disable().
 */
#ifndef BOARD_G32S105_EVB_TOUCH_H
#define BOARD_G32S105_EVB_TOUCH_H

#include "im_error.h"
#include "im_touch.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Input device name registered by GT9xx. */
#define BOARD_TOUCH_INPUT_NAME "gt9xx"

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
 * @brief Touch controller descriptor exported by GT9xx.
 * @return Descriptor, or NULL before registration or after teardown.
 */
const touch_panel_t *board_touch_get_panel(void);

/**
 * @brief Board wiring and attributes for the touch controller.
 * @return Board-owned configuration; valid after board_touch_register().
 * @note Coordinates use the FW070 panel dimensions without scaling or rotation.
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
 * @return IM_OK when every resource was released, or IM_ERR_BUSY when the
 *         device or bus unregister failed and the I2C resources stay owned.
 *         IM_ERR_BUSY is retryable: call again before restarting the touch.
 * @note Idempotent. Safe to call when init failed or was never called.
 * @note Call from task context, before fb_disable(), never from the scan task.
 */
error_code_t board_touch_deinit(void);

#ifdef __cplusplus
}
#endif

#endif /* BOARD_G32S105_EVB_TOUCH_H */
