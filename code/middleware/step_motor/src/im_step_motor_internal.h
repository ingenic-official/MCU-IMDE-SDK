/**
 * @file im_step_motor_internal.h
 * @brief Private step motor middleware types and Port contracts.
 *
 * @details
 * This header is shared only by the step motor algorithm and its Port
 * implementation. It defines the normalized four-channel PWM data and the
 * hardware operations required by the motion state machine.
 */
#ifndef IM_STEP_MOTOR_INTERNAL_H
#define IM_STEP_MOTOR_INTERNAL_H

#include "im_step_motor.h"

/**
 * @brief Runtime Port state stored in one motor instance.
 *
 * The middleware owns these fields after initialization. Applications should
 * treat the structure as read-only while the motor is initialized.
 */
typedef struct {
    /** Application-selected routes in logical A/B/C/D order. */
    im_step_motor_pwm_route_t pwm_routes[IM_STEP_MOTOR_PWM_OUTPUT_COUNT];
    uint32_t group_mask;         /**< Combined mask of selected PWM groups. */
    uint32_t tcu_period_tick_hz; /**< Effective TCU tick rate after division. */
    uint16_t pwm_period_count;   /**< PWM carrier period in hardware counts. */
    uint8_t tcu_channel;         /**< TCU channel assigned to this instance. */
    bool timer_running;         /**< TCU keeps counting during normal idle/hold. */
    im_gpio_signal_t phase_pins[IM_STEP_MOTOR_PWM_OUTPUT_COUNT];
    uint8_t requested_phase_pins;
    uint8_t configured_phase_pins;
} im_step_motor_port_context_t;

/** @brief Normalized four-channel PWM values passed to the Port layer. */
typedef struct {
    uint16_t phase_a; /**< Normalized compare value for logical phase A. */
    uint16_t phase_b; /**< Normalized compare value for logical phase B. */
    uint16_t phase_c; /**< Normalized compare value for logical phase C. */
    uint16_t phase_d; /**< Normalized compare value for logical phase D. */
} im_step_motor_pwm_output_t;

/**
 * @brief Process one motor motion tick.
 * @param arg Motor object supplied to im_step_motor_port_init().
 */
typedef void (*im_step_motor_tick_callback_t)(void *arg);

/**
 * @brief Initialize one motor's Port resources.
 * @param port Destination Port context.
 * @param config Application-selected PWM and TCU configuration.
 * @param tick_callback Motion tick callback invoked by the TCU interrupt.
 * @param tick_arg Argument passed to @p tick_callback.
 * @return IM_OK on success, otherwise an SDK error code.
 */
error_code_t im_step_motor_port_init(
    im_step_motor_port_context_t *port,
    const im_step_motor_port_config_t *config,
    im_step_motor_tick_callback_t tick_callback,
    void *tick_arg);

/**
 * @brief Release one motor's Port resources.
 * @param port Initialized Port context.
 * @return IM_OK on success, otherwise an SDK error code.
 */
error_code_t im_step_motor_port_deinit(im_step_motor_port_context_t *port);

/**
 * @brief Apply four normalized PWM values to the configured routes.
 * @param port Initialized Port context.
 * @param output Logical A/B/C/D PWM values.
 * @return IM_OK on success, otherwise an SDK error code.
 */
error_code_t im_step_motor_port_pwm_apply(
    im_step_motor_port_context_t *port,
    const im_step_motor_pwm_output_t *output);

/**
 * @brief Update the TCU period used for the next motion tick.
 * @param port Initialized Port context.
 * @param period_us Requested period in microseconds.
 * @return IM_OK on success, otherwise an SDK error code.
 */
error_code_t im_step_motor_port_period_update(
    im_step_motor_port_context_t *port,
    uint32_t period_us);

/**
 * @brief Start the TCU channel assigned to a motor.
 * @param port Initialized Port context.
 * @return IM_OK on success, otherwise an SDK error code.
 */
error_code_t im_step_motor_port_timer_start(im_step_motor_port_context_t *port);

/**
 * @brief Stop the TCU channel assigned to a motor.
 * @param port Initialized Port context.
 * @return IM_OK on success, otherwise an SDK error code.
 */
error_code_t im_step_motor_port_timer_stop(im_step_motor_port_context_t *port);

/**
 * @brief Enable the PWM groups assigned to a motor.
 * @param port Initialized Port context.
 * @return IM_OK on success, otherwise an SDK error code.
 */
error_code_t im_step_motor_port_output_enable(im_step_motor_port_context_t *port);

/**
 * @brief Disable the PWM groups assigned to a motor.
 * @param port Initialized Port context.
 * @return IM_OK on success, otherwise an SDK error code.
 */
error_code_t im_step_motor_port_output_disable(im_step_motor_port_context_t *port);

/**
 * @brief Enter the critical section shared with the TCU callback.
 * @param port Port context associated with the caller.
 * @return Saved interrupt state required by im_step_motor_port_critical_exit().
 */
uintptr_t im_step_motor_port_critical_enter(const im_step_motor_port_context_t *port);

/**
 * @brief Restore the interrupt state saved by the critical-section entry.
 * @param port Port context associated with the caller.
 * @param critical_state State returned by im_step_motor_port_critical_enter().
 */
void im_step_motor_port_critical_exit(const im_step_motor_port_context_t *port,
                                      uintptr_t critical_state);

#endif /* IM_STEP_MOTOR_INTERNAL_H */
