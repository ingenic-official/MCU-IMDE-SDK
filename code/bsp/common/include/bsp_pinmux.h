/**
 * @file bsp_pinmux.h
 * @brief Generic board pinmux initialization interface.
 */
#ifndef BSP_PINMUX_H
#define BSP_PINMUX_H

#include "im_error.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Reserve and configure the selected board's generated pinmux table.
 * @return IM_OK on success, otherwise the first GPIO request or init error.
 */
error_code_t bsp_pinmux_init(void);

#ifdef __cplusplus
}
#endif

#endif /* BSP_PINMUX_H */
