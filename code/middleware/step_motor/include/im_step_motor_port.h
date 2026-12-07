/**
 * @file im_step_motor_port.h
 * @brief Application-visible hardware routing configuration for the step motor middleware.
 */
#ifndef IM_STEP_MOTOR_PORT_H
#define IM_STEP_MOTOR_PORT_H

#include <stdbool.h>
#include <stdint.h>
#include "im_gpio.h"

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

/** Number of logical bridge outputs required by one step motor instance. */
#define IM_STEP_MOTOR_PWM_OUTPUT_COUNT 4U
/** Maximum normalized duty value accepted by the middleware. */
#define IM_STEP_MOTOR_DUTY_SCALE_MAX   65535U

/** @brief P/N side of one PWM group output. */
typedef enum {
    IM_STEP_MOTOR_PWM_SIDE_P = 0U, /**< P output of the selected PWM group. */
    IM_STEP_MOTOR_PWM_SIDE_N = 1U, /**< N output of the selected PWM group. */
} im_step_motor_pwm_side_t;

/** @brief Map one logical motor output to a physical PWM group side. */
typedef struct {
    uint8_t pwm_group;                 /**< Zero-based PWM group index. */
    im_step_motor_pwm_side_t pwm_side; /**< P/N output of the selected group. */
} im_step_motor_pwm_route_t;

/**
 * @brief Hardware resources selected for one motor instance.
 *
 * The BSP describes routing. On boards with manage_phase_pins=true the selected
 * motor Port reserves/configures/releases the pads. With manage_phase_pins=false,
 * the BSP must reserve/configure them before motor initialization for the
 * selected backend (PWM mux or inactive GPIO outputs). Both backends then leave
 * pad ownership/configuration unchanged, including failure cleanup and deinit.
 * Each (pwm_group, pwm_side) route must be unique within this structure.
 */
typedef struct {
    im_step_motor_pwm_route_t phase_a; /**< First bridge output route. */
    im_step_motor_pwm_route_t phase_b; /**< Second bridge output route. */
    im_step_motor_pwm_route_t phase_c; /**< Third bridge output route. */
    im_step_motor_pwm_route_t phase_d; /**< Fourth bridge output route. */
    uint32_t pwm_frequency_hz;         /**< Requested PWM carrier frequency. */
    uint8_t tcu_channel;               /**< TCU channel generating motion ticks. */
    uint32_t tcu_tick_hz;              /**< Requested effective TCU tick rate. */
    /** Physical A/B/C/D pads; used by GPIO and by managed PWM pin ownership. */
    im_gpio_signal_t gpio_phase_a;
    im_gpio_signal_t gpio_phase_b;
    im_gpio_signal_t gpio_phase_c;
    im_gpio_signal_t gpio_phase_d;
    /** When true, the motor Port (not the BSP pinmux table) owns these pads. */
    bool manage_phase_pins;
    im_gpio_function_t pwm_pin_function;
    im_gpio_drive_strength_t phase_drive_strength;
} im_step_motor_port_config_t;

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* IM_STEP_MOTOR_PORT_H */
