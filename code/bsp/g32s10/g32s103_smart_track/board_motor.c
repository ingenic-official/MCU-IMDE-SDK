/**
 * @file board_motor.c
 * @brief G32S103 smart_track shared step-motor PWM/GPIO resource description.
 */
#include "board_motor.h"

#include <stddef.h>

error_code_t board_motor_get_port_config(im_step_motor_port_config_t *config_out)
{
    if (config_out == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    *config_out = (im_step_motor_port_config_t){
        /* Orange, legacy PC08 -> PB19 (ULN2802 1B, group 1 N). */
        .phase_a = {
            .pwm_group = 1U,
            .pwm_side = IM_STEP_MOTOR_PWM_SIDE_N,
        },
        /* B: old PC09 -> PB18 (ULN2802 2B, group 1 P). */
        .phase_b = {
            .pwm_group = 1U,
            .pwm_side = IM_STEP_MOTOR_PWM_SIDE_P,
        },
        /* C: old PC10 -> PB17 (ULN2802 3B, group 0 N). */
        .phase_c = {
            .pwm_group = 0U,
            .pwm_side = IM_STEP_MOTOR_PWM_SIDE_N,
        },
        /* Green, legacy PC11 -> PB16 (ULN2802 4B, group 0 P). */
        .phase_d = {
            .pwm_group = 0U,
            .pwm_side = IM_STEP_MOTOR_PWM_SIDE_P,
        },
        .pwm_frequency_hz = BOARD_MOTOR_PWM_FREQUENCY_HZ,
        .tcu_channel = BOARD_MOTOR_TCU_CHANNEL,
        .tcu_tick_hz = BOARD_MOTOR_TCU_TICK_HZ,
        .gpio_phase_a = IM_GPIO_SIGNAL(IM_GPIO_PORT_B, 19U, true),
        .gpio_phase_b = IM_GPIO_SIGNAL(IM_GPIO_PORT_B, 18U, true),
        .gpio_phase_c = IM_GPIO_SIGNAL(IM_GPIO_PORT_B, 17U, true),
        .gpio_phase_d = IM_GPIO_SIGNAL(IM_GPIO_PORT_B, 16U, true),
        .manage_phase_pins = false, /* BSP pinmux owns the four motor pads. */
        .pwm_pin_function = IM_GPIO_FUNCTION_2,
        .phase_drive_strength = IM_GPIO_DRIVE_STRENGTH_30MA,
    };
    return IM_OK;
}
