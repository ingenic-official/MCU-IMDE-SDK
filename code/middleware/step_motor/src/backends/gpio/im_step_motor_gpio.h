/**
 * @file im_step_motor_gpio.h
 * @brief Independent, asynchronous GPIO eight-state half-step motor driver.
 */
#ifndef IM_STEP_MOTOR_GPIO_H
#define IM_STEP_MOTOR_GPIO_H

#include "im_step_motor_gpio_port.h"

#ifdef __cplusplus
extern "C" {
#endif

#define IM_STEP_MOTOR_GPIO_PHASE_COUNT 8U
/** No faster than the uploaded GPIO demo's shortest commutation interval. */
#define IM_STEP_MOTOR_GPIO_MIN_PERIOD_US 1000U

typedef enum {
    IM_STEP_MOTOR_GPIO_DIRECTION_NEGATIVE = -1,
    IM_STEP_MOTOR_GPIO_DIRECTION_POSITIVE = 1,
} im_step_motor_gpio_direction_t;

typedef struct {
    bool busy;
    bool continuous;
    uint32_t steps_completed;
    /** Lifetime half-step counters; reset only by init, not by new commands. */
    uint64_t total_positive_steps;
    uint64_t total_negative_steps;
    uint32_t remaining_steps;
    uint32_t step_period_us;
    im_step_motor_gpio_direction_t direction;
    uint8_t phase_index;
    uint8_t output_mask;
    error_code_t error_code;
} im_step_motor_gpio_status_t;

/**
 * Application-owned object. Zero-initialize before first init, and keep its
 * address stable until deinit. Fields are private to the middleware.
 * Task-context calls must be serialized by the application; the driver protects
 * task/ISR state against the local TCU interrupt.
 */
typedef struct {
    im_step_motor_gpio_port_context_t port;
    im_step_motor_gpio_status_t status;
    bool initialized;
    bool phase_valid;
    bool finish_pending;
    uint32_t pending_period_us;
} im_step_motor_gpio_t;

/** Reserve four GPIO pins and one TCU IRQ; initially all outputs are off. */
error_code_t im_step_motor_gpio_init(
    im_step_motor_gpio_t *motor,
    const im_step_motor_gpio_port_config_t *port_config);

/** Stop, switch all outputs off, and release this driver's resources. */
error_code_t im_step_motor_gpio_deinit(im_step_motor_gpio_t *motor);

/**
 * Start an asynchronous, constant-speed move. A step is ONE half-step state,
 * not one PWM microstep and not one millisecond of running time.
 *
 * Positive sequence: AD -> A -> AB -> B -> BC -> C -> CD -> D.
 * Negative follows the reverse sequence; a fresh negative move starts at D.
 * Later moves continue from the last emitted phase, including on reversal.
 * Actual physical direction must be checked on the connected motor.
 *
 * steps must be nonzero. period_us >= 1000 and must fit the selected TCU's
 * 16-bit count (<= 65535 us at the board's 1 MHz timer rate).
 * The first phase is emitted after one period. busy remains true through one
 * full period after the last phase; completion switches all four outputs off.
 * There is no PWM/current regulation, acceleration, or holding current.
 * Returns IM_ERR_BUSY for another command during motion; no queue/overwrite.
 */
error_code_t im_step_motor_gpio_move_steps(
    im_step_motor_gpio_t *motor,
    im_step_motor_gpio_direction_t direction,
    uint32_t steps,
    uint32_t period_us);

/**
 * Tracking variant: replace remaining steps/direction without dropping outputs
 * or restarting the running timer. The next tick advances from the last actual
 * phase in the new direction and applies the requested period. A final pending
 * completion is canceled. Unlike move_steps(), an active move is replaceable;
 * steps_completed is preserved while busy, and lifetime counters never reset.
 * When idle, this starts a normal finite move with all the usual safety checks.
 */
error_code_t im_step_motor_gpio_move_update(
    im_step_motor_gpio_t *motor,
    im_step_motor_gpio_direction_t direction,
    uint32_t steps,
    uint32_t period_us);

/** Immediately cancel motion and switch all outputs off, without deceleration. */
error_code_t im_step_motor_gpio_stop(im_step_motor_gpio_t *motor);

/** Private MID adapters; zero remaining steps only means continuous here. */
error_code_t im_step_motor_gpio_run(im_step_motor_gpio_t *motor,
    im_step_motor_gpio_direction_t direction, uint32_t period_us);
error_code_t im_step_motor_gpio_period_update(im_step_motor_gpio_t *motor,
    uint32_t period_us);

/** Return a coherent snapshot; no logging or application callback runs in ISR. */
error_code_t im_step_motor_gpio_status_get(
    const im_step_motor_gpio_t *motor,
    im_step_motor_gpio_status_t *status_out);

#ifdef __cplusplus
}
#endif

#endif /* IM_STEP_MOTOR_GPIO_H */
