/**
 * @file touch_cst816d.h
 * @brief CST816D capacitive touch controller public interface.
 */
#ifndef TOUCH_CST816D_H
#define TOUCH_CST816D_H

#include "im_touch.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Get the CST816D touch panel descriptor. */
const touch_panel_t *cst816d_touch_get_panel(void);

#ifdef __cplusplus
}
#endif

#endif /* TOUCH_CST816D_H */
