/**
 * @file touch_ft6236.h
 * @brief FT6236 capacitive touch controller public interface.
 */
#ifndef TOUCH_FT6236_H
#define TOUCH_FT6236_H

#include "im_touch.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Get the FT6236 touch panel descriptor. */
const touch_panel_t *ft6236_touch_get_panel(void);

#ifdef __cplusplus
}
#endif

#endif /* TOUCH_FT6236_H */
