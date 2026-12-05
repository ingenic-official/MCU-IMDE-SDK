/**
 * @file board_power.h
 * @brief G32S103 smart_track gimbal soft power latch and battery sense.
 *
 * The board is powered from a single-cell battery through a Q1 PMOS. The gate
 * is held high by R18, so the PMOS only conducts while Q2 is on, which
 * VSYS_CTL_PB21 drives. Firmware must therefore assert PB21 to keep the board
 * alive after the user releases the power button.
 *
 * The battery voltage reaches ADC1 channel 7 (pad ADC_BAT_PC15) through the
 * R16/R19 1:2 divider, and the power switch state is readable on
 * SW_CHECK_PB22 (active low).
 */
#ifndef BOARD_G32S103_SMART_TRACK_POWER_H
#define BOARD_G32S103_SMART_TRACK_POWER_H

#include <stdbool.h>

#include "im_error.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Assert the soft power latch (VSYS_CTL_PB21).
 * @return IM_OK on success; otherwise the GPIO error.
 * @note board_pinmux_init() already asserts the latch at boot. This call only
 *       re-asserts it, for example after a low-power entry.
 * @note Call from task context. The call is not safe for concurrent use.
 */
error_code_t board_power_hold_enable(void);

/**
 * @brief Release the soft power latch (VSYS_CTL_PB21 low).
 * @return IM_OK on success; otherwise the GPIO error.
 * @note The board stays powered while the user still holds the power button
 *       (D5 keeps the Q1 gate low). After release, VSYS drops in roughly the
 *       10-20 ms set by (R18+R32)*C47, unless the firmware asserts the latch
 *       again.
 * @note Call from task context. The call is not safe for concurrent use.
 */
error_code_t board_power_hold_disable(void);

/**
 * @brief Read the power-button state.
 * @param pressed_out Non-NULL output receiving true while the button is held.
 * @return IM_OK on success; IM_ERR_INVALID_PARAM for a NULL output; otherwise
 *         the GPIO error.
 * @note Call after board_pinmux_init().
 */
error_code_t board_power_switch_pressed(bool *pressed_out);

#ifdef __cplusplus
}
#endif

#endif /* BOARD_G32S103_SMART_TRACK_POWER_H */
