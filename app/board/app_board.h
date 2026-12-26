/**
 * @file app_board.h
 * @brief Shared board initialization for applications.
 */
#ifndef APP_BOARD_H
#define APP_BOARD_H

#include <stdbool.h>
#include <stdint.h>

#include "im_config.h"
#include "im_error.h"

#if defined(CONFIG_MIDDLEWARE_FB) && \
    (defined(CONFIG_DEVICE_LCD_TFT050_V30A05T) || defined(CONFIG_DEVICE_LCD_FW070TFT_V40M12))
#include "lcd_panel.h"
#endif
#if defined(CONFIG_DEVICE_TOUCH_GT9XX) || defined(CONFIG_DEVICE_TOUCH_ST7102)
#include "im_touch.h"
#endif

/* TF card mount point, named by the DFS block device: mscblk<controller>p<partition>. */
#if defined(CONFIG_BOARD_G32S105_EVB)
#define APP_BOARD_SD_MOUNT_POINT "/mscblk0p0"
#else
#define APP_BOARD_SD_MOUNT_POINT "/mscblk1p0"
#endif

#ifdef __cplusplus
extern "C" {
#endif

#if defined(CONFIG_MIDDLEWARE_CAMERA)
/**
 * @brief Register the GC0308 camera on one board socket.
 * @param camera_index Board camera socket index.
 * @return IM_OK if registered already or on success; otherwise the first error.
 * @note Call from task context after bsp_pinmux_init(). Calls must be serialized.
 *       Board-owned power and I2C resources remain valid for the firmware lifetime.
 */
error_code_t app_board_camera_register(uint32_t camera_index);
#endif

/**
 * @brief Initialize enabled shared TNPU, SD, camera and LCD resources.
 *
 * Starts the shared TNPU service when its middleware is enabled, starts SD
 * storage when MSC and DFS are enabled, registers the default
 * camera when GC0308 capture is enabled, and binds/registers the configured
 * LCD. Touch registration is explicit
 * because its power rail must be enabled by the display owner first.
 *
 * @return IM_OK on success, or the LCD pin binding error.
 * @note TNPU, SD and camera initialization failures are only logged; use
 *       app_board_camera_register() directly to check camera errors.
 * @note Panel power and backlight remain under the display owner's control.
 * @note Call from task context after the scheduler starts and bsp_pinmux_init()
 *       completes, exactly once and before starting application workers.
 */
error_code_t app_board_init(void);

/**
 * @brief Release the board resources that have a stop path.
 *
 * Stops the TNPU service. Registered cameras and the panel have no release
 * path in this SDK and stay up until the next reset.
 *
 * @note Call only after every application that uses inference has stopped;
 *       the algorithms must not run once the core is released.
 * @note Not part of the normal boot path: the firmware runs until reset.
 */
void app_board_deinit(void);

#if defined(CONFIG_MIDDLEWARE_FB) && \
    (defined(CONFIG_DEVICE_LCD_TFT050_V30A05T) || defined(CONFIG_DEVICE_LCD_FW070TFT_V40M12))
/**
 * @brief Get the board's LCD panel descriptor.
 * @return LCD panel descriptor; valid after app_board_init().
 */
const lcd_panel_t *app_board_lcd_panel(void);
#endif

/* True if the configured board and panel support backlight control. */
bool app_board_backlight_supported(void);

/* Set brightness as 0..100. On/off-only hardware accepts 0 (off) and
 * 100 (on) only. Returns IM_ERR_UNSUPPORTED if the request is unsupported. */
error_code_t app_board_backlight_set_brightness(uint32_t brightness);

#if defined(CONFIG_DEVICE_TOUCH_GT9XX) || defined(CONFIG_DEVICE_TOUCH_ST7102)
/**
 * @brief Register board touch I2C resources.
 * @return IM_OK on success, or the I2C registration error.
 * @note Idempotent; does not start the touch controller.
 * @note Touch VDD is LCD_3V3, so call this only after the panel is enabled.
 */
error_code_t app_board_touch_register(void);

/**
 * @brief Get the board's touch panel descriptor.
 * @return Touch panel descriptor; valid after app_board_touch_register().
 */
const touch_panel_t *app_board_touch_panel(void);

/**
 * @brief Get the board's touch configuration.
 * @return Touch configuration; valid after app_board_touch_register().
 */
const touch_panel_config_t *app_board_touch_config(void);
#endif

#ifdef __cplusplus
}
#endif

#endif /* APP_BOARD_H */
