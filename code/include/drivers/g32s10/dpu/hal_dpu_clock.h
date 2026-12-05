/**
 * @file hal_dpu_clock.h
 * @brief DPU (LCD) module clock control for G32S10.
 *
 * The DPU pixel clock comes from the CPM LCD CGU divider (CGU_LCD) and the LCD
 * bus/register gate (GATE_LCD).  Both must be open before any DPU register is
 * touched; the FPGA bitstream kept them open, so the FPGA tests never did.
 */
#ifndef HAL_DPU_CLOCK_H
#define HAL_DPU_CLOCK_H

#include <stdbool.h>

#include "im_config.h"
#include "im_error.h"
#include "im_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Open the DPU module clock parent, divider, and gate.
 * @param pixel_clock_hz Pixel clock selected before the gate opens.
 * @note hal_dpu_clock_set_rate_hz() sets the panel pixel clock before scan-out.
 * @note Call before any DPU register access.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_dpu_clock_enable(uint32_t pixel_clock_hz);

/**
 * @brief Close the DPU module clock.
 * @note Call only after the last DPU register access.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_dpu_clock_disable(void);

/**
 * @brief Reprogram the DPU pixel clock.
 * @param rate_hz Requested DPU/LCD clock in Hz. Must not be 0.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_dpu_clock_set_rate_hz(uint32_t rate_hz);

/**
 * @brief Read back the DPU pixel clock actually programmed.
 * @param rate_hz_out Output clock rate in Hz. Must not be NULL.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_dpu_clock_get_rate_hz(uint32_t *rate_hz_out);

/**
 * @brief Report whether both the DPU CGU clock and the LCD gate are open.
 * @return true only when the CGU clock and the gate are both enabled.
 */
bool hal_dpu_clock_is_enabled(void);

#ifdef __cplusplus
}
#endif

#endif /* HAL_DPU_CLOCK_H */
