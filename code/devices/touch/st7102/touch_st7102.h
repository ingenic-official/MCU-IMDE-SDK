/**
 * @file touch_st7102.h
 * @brief ST7102 TDDI capacitive touch controller public interface.
 */
#ifndef TOUCH_ST7102_H
#define TOUCH_ST7102_H

#include "im_touch.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Get the ST7102 touch panel descriptor.
 * @return Pointer to the static, read-only descriptor, valid for the lifetime
 *         of the firmware.
 * @note This accessor does not initialize the controller. Do not free the
 *       returned descriptor.
 */
const touch_panel_t *st7102_touch_get_panel(void);

/**
 * @brief Stop the ST7102 scan thread and release driver resources.
 * @return IM_OK if stopped or not initialized, IM_ERR_BUSY if interrupt
 *         cleanup or waiting for the scan thread to exit failed.
 * @note Call from a thread other than the scan thread. Serialize with init.
 *       Release board-owned I2C resources only after IM_OK; if busy, keep
 *       them registered and retry deinitialization.
 */
error_code_t st7102_touch_deinit(void);

#ifdef __cplusplus
}
#endif

#endif /* TOUCH_ST7102_H */
