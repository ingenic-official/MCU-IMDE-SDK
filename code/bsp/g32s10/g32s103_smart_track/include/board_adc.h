/**
 * @file board_adc.h
 * @brief G32S103 smart_track battery ADC module clock.
 *
 * The battery voltage is sampled on ADC1 channel 7 (pad ADC_BAT_PC15) through
 * the R16/R19 1:2 divider. The ADC HAL and MID do not program CPM, and the
 * SPL leaves the SADC1 gate closed, so ADC1 accepts register writes but never
 * completes a conversion until the board opens its gate and module clock.
 */
#ifndef BOARD_G32S103_SMART_TRACK_ADC_H
#define BOARD_G32S103_SMART_TRACK_ADC_H

#include "im_error.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Open the SADC1 gate and module clock used by ADC1.
 *
 * Idempotent: the first successful call programs CPM and later calls return
 * IM_OK without touching the clock tree again.
 *
 * @return IM_OK on success; IM_ERR_UNSUPPORTED when the CPM driver is not
 *         built; otherwise the CPM error.
 * @note Call from task context before im_adc_init() for IM_ADC_INSTANCE_1.
 *       bsp_pinmux_init() already calls this during boot.
 */
error_code_t board_adc_clock_enable(void);

#ifdef __cplusplus
}
#endif

#endif /* BOARD_G32S103_SMART_TRACK_ADC_H */
