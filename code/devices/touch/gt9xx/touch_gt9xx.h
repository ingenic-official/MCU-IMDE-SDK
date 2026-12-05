/**
 * @file touch_gt9xx.h
 * @brief GT9xx (Goodix GT911/GT9271 family) capacitive touch interface.
 */
#ifndef TOUCH_GT9XX_H
#define TOUCH_GT9XX_H

#include "im_touch.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Get the GT9xx touch panel descriptor. */
const touch_panel_t *gt9xx_touch_get_panel(void);

#ifdef __cplusplus
}
#endif

#endif /* TOUCH_GT9XX_H */
