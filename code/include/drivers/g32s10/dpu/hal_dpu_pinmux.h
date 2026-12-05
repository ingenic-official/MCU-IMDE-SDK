/**
 * @file hal_dpu_pinmux.h
 * @brief G32S10 DPU pinmux -- GPIOA pin ownership and alternate function for TFT/SLCD.
 *
 * Pins are fixed to GPIO port A, all on FUNC_0 except TE (FUNC_2):
 *   TFT  data D[23:6] on PA[17:0] (D0-D5 share pads with MIPI DSI,
 *        not controlled by GPIO),
 *        PCLK=PA18, VSYNC=PA19, HSYNC=PA20, DE=PA21
 *   SLCD data PA[9:0] (8-bit=PA[1:0], 9-bit=PA[2:0], 16-bit=PA[9:0]),
 *        DC=PA19, WR=PA20, TE=PA21
 */

#ifndef HAL_DPU_PINMUX_H
#define HAL_DPU_PINMUX_H

#include "im_error.h"

struct lcd_panel; /**< Forward declaration -- definition in lcd_panel.h. */

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Configure DPU pinmux for the target LCD panel.
 *
 * DSI panel pins are configured by the BSP; this function does not change them.
 * @param panel Panel description. Must not be NULL.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_dpu_pinmux_init(const struct lcd_panel *panel);

#ifdef __cplusplus
}
#endif

#endif /* HAL_DPU_PINMUX_H */
