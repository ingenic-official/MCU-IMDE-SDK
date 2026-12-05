#ifndef IM_STEP_MOTOR_PWM_H
#define IM_STEP_MOTOR_PWM_H

#include "im_step_motor.h"
#include "im_step_motor_internal.h"

typedef struct im_step_motor_pwm im_step_motor_pwm_t;
typedef void (*im_step_motor_pwm_event_callback_t)(im_step_motor_pwm_t *motor,
    im_step_motor_event_t event, void *user_data);

struct im_step_motor_pwm {
    bool output_enabled;         /**< True while the PWM groups are enabled. */
    bool stop_requested;         /**< True while a decelerated stop is pending. */
    bool finish_pending;         /**< Hold the last running step until the next tick. */
    bool command_active;         /**< True while a public API updates hardware. */
    uint8_t precharge_ticks;     /**< Remaining fixed-phase startup ticks. */
    uint16_t phase_index;        /**< Next electrical phase index to output. */
    uint16_t last_output_phase_index; /**< Last phase successfully written. */
    uint16_t current_duty_scale; /**< Current run or stop-ramp duty scale. */
    im_step_motor_state_t state; /**< Current middleware motion state. */
    im_step_motor_direction_t direction; /**< Current phase direction. */
    im_step_motor_config_t config; /**< Configuration copied during init. */
    im_step_motor_port_context_t port; /**< Per-instance Port runtime state. */
    uint32_t current_period_us; /**< Current period between microsteps. */
    uint32_t target_period_us;  /**< Requested target period between microsteps. */
    uint32_t remaining_steps;   /**< Pending steps in a finite move. */
    int64_t position_steps;     /**< Signed accumulated microstep position. */
    uint64_t total_positive_steps;
    uint64_t total_negative_steps;
    error_code_t error_code;    /**< Last runtime error recorded by the motor. */
    im_step_motor_pwm_event_callback_t callback; /**< Optional event callback. */
    void *callback_arg;         /**< Application context passed to callback. */
};

error_code_t im_step_motor_pwm_init(im_step_motor_pwm_t *motor,
                                const im_step_motor_config_t *config,
                                const im_step_motor_port_config_t *port_config);

error_code_t im_step_motor_pwm_deinit(im_step_motor_pwm_t *motor);

error_code_t im_step_motor_pwm_run(im_step_motor_pwm_t *motor,
                               im_step_motor_direction_t direction,
                               uint32_t target_period_us);

error_code_t im_step_motor_pwm_move_steps(im_step_motor_pwm_t *motor,
                                      im_step_motor_direction_t direction,
                                      uint32_t step_count,
                                      uint32_t target_period_us);

error_code_t im_step_motor_pwm_move_angle(im_step_motor_pwm_t *motor,
                                      im_step_motor_direction_t direction,
                                      float angle_degrees,
                                      uint32_t target_period_us);

error_code_t im_step_motor_pwm_stop(im_step_motor_pwm_t *motor, im_step_motor_stop_mode_t mode);

error_code_t im_step_motor_pwm_period_update(im_step_motor_pwm_t *motor, uint32_t target_period_us);

error_code_t im_step_motor_pwm_output_enable(im_step_motor_pwm_t *motor);

error_code_t im_step_motor_pwm_output_disable(im_step_motor_pwm_t *motor);

error_code_t im_step_motor_pwm_status_get(const im_step_motor_pwm_t *motor,
                                      im_step_motor_status_t *status_out);

error_code_t im_step_motor_pwm_position_get(const im_step_motor_pwm_t *motor, int64_t *position_steps_out);

error_code_t im_step_motor_pwm_position_set(im_step_motor_pwm_t *motor, int64_t position_steps);

error_code_t im_step_motor_pwm_callback_register(im_step_motor_pwm_t *motor,
                                             im_step_motor_pwm_event_callback_t callback,
                                             void *user_data);

#endif
