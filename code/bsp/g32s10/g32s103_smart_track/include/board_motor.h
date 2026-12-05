/**
 * @file board_motor.h
 * @brief G32S103 smart_track gimbal step-motor shared PWM/GPIO resources.
 *
 * U9 (ULN2802) drives the motor connector from four PWM outputs:
 *
 *   PWM0_PB16 -> 4B, PWM1_PB17 -> 3B, PWM2_PB18 -> 2B, PWM3_PB19 -> 1B.
 *
 * PWM0/PWM1 are the P/N halves of group 0 and PWM2/PWM3 the P/N halves of
 * group 1, so the step motor middleware needs two groups and four sides. The
 * BSP pinmux reserves/configures these pads for the Kconfig-selected backend.
 * The motor Port manages outputs, PWM/TCU and IRQ resources, not pad ownership.
 */
#ifndef BOARD_G32S103_SMART_TRACK_MOTOR_H
#define BOARD_G32S103_SMART_TRACK_MOTOR_H

#include "im_error.h"
#include "im_step_motor_port.h"

#ifdef __cplusplus
extern "C" {
#endif

/** PWM carrier used by the ULN2802 driver. */
#define BOARD_MOTOR_PWM_FREQUENCY_HZ 20000U
/** TCU channel used to pace microsteps; no other board function uses TCU. */
#define BOARD_MOTOR_TCU_CHANNEL 6U
/** Effective TCU tick rate for the motion ramp. */
#define BOARD_MOTOR_TCU_TICK_HZ 1000000U

/**
 * @brief Fill the step-motor port description for this board.
 * @param config_out Non-NULL output; unchanged on failure.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM when config_out is NULL.
 * @note The caller may override pwm_frequency_hz, tcu_channel and tcu_tick_hz
 *       after this call if its motion profile needs a different pacing.
 */
error_code_t board_motor_get_port_config(im_step_motor_port_config_t *config_out);

#ifdef __cplusplus
}
#endif

#endif /* BOARD_G32S103_SMART_TRACK_MOTOR_H */
