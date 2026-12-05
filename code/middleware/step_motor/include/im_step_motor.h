/**
 * @file im_step_motor.h
 * @brief Configurable multi-instance step motor middleware.
 *
 * @details The backend is selected at build time, not switched at runtime.
 * One logical step is 1/256 of an electrical cycle on either backend. PWM
 * outputs one logical step at a time; GPIO outputs 32 logical steps per
 * half-step. Public periods are microseconds per logical step, not per GPIO
 * commutation. The native interval is the logical period times step_quantum.
 * Nonzero GPIO distances round to the nearest half-step, with a one-half-step
 * minimum. Out-of-range native intervals fail unless allow_period_clamp is
 * enabled; status reports the accepted distance, interval and limiting.
 *
 * Instance APIs are task-context operations. The application must serialize
 * access to each instance, including queries and initialization/teardown.
 * Internal interrupt masking is not a task mutex or a cross-core lock.
 * Motion is asynchronous: IM_OK accepts a command, not mechanical completion.
 * Poll status or use supported callbacks to observe completion and errors.
 */
#ifndef IM_STEP_MOTOR_H
#define IM_STEP_MOTOR_H

#include <stdbool.h>
#include <stdint.h>

#include "im_error.h"
#include "im_step_motor_port.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Number of electrical microsteps in one phase cycle. */
#define IM_STEP_MOTOR_MICROSTEP_COUNT    256U
/** @brief Full-scale normalized PWM duty. */
#define IM_STEP_MOTOR_FULL_DUTY IM_STEP_MOTOR_DUTY_SCALE_MAX
/** @brief 95% normalized PWM duty. */
#define IM_STEP_MOTOR_DUTY_95   (IM_STEP_MOTOR_FULL_DUTY * 95UL / 100UL)
/** @brief 90% normalized PWM duty. */
#define IM_STEP_MOTOR_DUTY_90   (IM_STEP_MOTOR_FULL_DUTY * 90UL / 100UL)
/** @brief 89% normalized PWM duty. */
#define IM_STEP_MOTOR_DUTY_89   (IM_STEP_MOTOR_FULL_DUTY * 89UL / 100UL)
/** @brief 85% normalized PWM duty. */
#define IM_STEP_MOTOR_DUTY_85   (IM_STEP_MOTOR_FULL_DUTY * 85UL / 100UL)
/** @brief 80% normalized PWM duty. */
#define IM_STEP_MOTOR_DUTY_80   (IM_STEP_MOTOR_FULL_DUTY * 80UL / 100UL)
/** @brief 75% normalized PWM duty. */
#define IM_STEP_MOTOR_DUTY_75   (IM_STEP_MOTOR_FULL_DUTY * 75UL / 100UL)
/** @brief 70% normalized PWM duty. */
#define IM_STEP_MOTOR_DUTY_70   (IM_STEP_MOTOR_FULL_DUTY * 70UL / 100UL)
/** @brief 68% normalized PWM duty. */
#define IM_STEP_MOTOR_DUTY_68   (IM_STEP_MOTOR_FULL_DUTY * 68UL / 100UL)
/** @brief 65% normalized PWM duty. */
#define IM_STEP_MOTOR_DUTY_65   (IM_STEP_MOTOR_FULL_DUTY * 65UL / 100UL)
/** @brief 60% normalized PWM duty. */
#define IM_STEP_MOTOR_DUTY_60   (IM_STEP_MOTOR_FULL_DUTY * 60UL / 100UL)
/** @brief 55% normalized PWM duty. */
#define IM_STEP_MOTOR_DUTY_55   (IM_STEP_MOTOR_FULL_DUTY * 55UL / 100UL)
/** @brief 50% normalized PWM duty. */
#define IM_STEP_MOTOR_DUTY_50   (IM_STEP_MOTOR_FULL_DUTY * 50UL / 100UL)
/** @brief 45% normalized PWM duty. */
#define IM_STEP_MOTOR_DUTY_45   (IM_STEP_MOTOR_FULL_DUTY * 45UL / 100UL)
/** @brief 43% normalized PWM duty. */
#define IM_STEP_MOTOR_DUTY_43   (IM_STEP_MOTOR_FULL_DUTY * 43UL / 100UL)
/** @brief 40% normalized PWM duty. */
#define IM_STEP_MOTOR_DUTY_40   (IM_STEP_MOTOR_FULL_DUTY * 40UL / 100UL)
/** @brief 35% normalized PWM duty. */
#define IM_STEP_MOTOR_DUTY_35   (IM_STEP_MOTOR_FULL_DUTY * 35UL / 100UL)
/** @brief 31% normalized PWM duty. */
#define IM_STEP_MOTOR_DUTY_31   (IM_STEP_MOTOR_FULL_DUTY * 31UL / 100UL)
/** @brief 30% normalized PWM duty. */
#define IM_STEP_MOTOR_DUTY_30   (IM_STEP_MOTOR_FULL_DUTY * 30UL / 100UL)
/** @brief 25% normalized PWM duty. */
#define IM_STEP_MOTOR_DUTY_25   (IM_STEP_MOTOR_FULL_DUTY * 25UL / 100UL)
/** @brief 20% normalized PWM duty. */
#define IM_STEP_MOTOR_DUTY_20   (IM_STEP_MOTOR_FULL_DUTY * 20UL / 100UL)
/** @brief 15% normalized PWM duty. */
#define IM_STEP_MOTOR_DUTY_15   (IM_STEP_MOTOR_FULL_DUTY * 15UL / 100UL)
/** @brief 12% normalized PWM duty. */
#define IM_STEP_MOTOR_DUTY_12   (IM_STEP_MOTOR_FULL_DUTY * 12UL / 100UL)
/** @brief 10% normalized PWM duty. */
#define IM_STEP_MOTOR_DUTY_10   (IM_STEP_MOTOR_FULL_DUTY * 10UL / 100UL)
/** @brief 8% normalized PWM duty. */
#define IM_STEP_MOTOR_DUTY_8    (IM_STEP_MOTOR_FULL_DUTY * 8UL / 100UL)
/** @brief 7% normalized PWM duty. */
#define IM_STEP_MOTOR_DUTY_7    (IM_STEP_MOTOR_FULL_DUTY * 7UL / 100UL)
/** @brief 5% normalized PWM duty. */
#define IM_STEP_MOTOR_DUTY_5    (IM_STEP_MOTOR_FULL_DUTY * 5UL / 100UL)
/** @brief 4% normalized PWM duty. */
#define IM_STEP_MOTOR_DUTY_4    (IM_STEP_MOTOR_FULL_DUTY * 4UL / 100UL)
/** @brief 3% normalized PWM duty. */
#define IM_STEP_MOTOR_DUTY_3    (IM_STEP_MOTOR_FULL_DUTY * 3UL / 100UL)
/** @brief 2% normalized PWM duty. */
#define IM_STEP_MOTOR_DUTY_2    (IM_STEP_MOTOR_FULL_DUTY * 2UL / 100UL)
/** @brief 1% normalized PWM duty. */
#define IM_STEP_MOTOR_DUTY_1    (IM_STEP_MOTOR_FULL_DUTY * 1UL / 100UL)
/** @brief 0.6% normalized PWM duty. */
#define IM_STEP_MOTOR_DUTY_0_6  (IM_STEP_MOTOR_FULL_DUTY * 6UL / 1000UL)
/** @brief 0.5% normalized PWM duty. */
#define IM_STEP_MOTOR_DUTY_0_5  (IM_STEP_MOTOR_FULL_DUTY * 5UL / 1000UL)
/** @brief 0.3% normalized PWM duty. */
#define IM_STEP_MOTOR_DUTY_0_3  (IM_STEP_MOTOR_FULL_DUTY * 3UL / 1000UL)
/** @brief 0.2% normalized PWM duty. */
#define IM_STEP_MOTOR_DUTY_0_2  (IM_STEP_MOTOR_FULL_DUTY * 2UL / 1000UL)
/** @brief 0.1% normalized PWM duty. */
#define IM_STEP_MOTOR_DUTY_0_1  (IM_STEP_MOTOR_FULL_DUTY * 1UL / 1000UL)

/** @brief Caller-owned runtime object for one motor instance. */
typedef struct im_step_motor im_step_motor_t;

/** @brief Common phase direction (PWM convention); GPIO maps it internally. */
typedef enum {
    IM_STEP_MOTOR_DIRECTION_NEGATIVE = 0U, /**< Decrease the electrical phase index. */
    IM_STEP_MOTOR_DIRECTION_POSITIVE = 1U, /**< Increase the electrical phase index. */
} im_step_motor_direction_t;

/** @brief Runtime state reported by the middleware. */
typedef enum {
    IM_STEP_MOTOR_STATE_UNINITIALIZED = 0U, /**< Object has not been initialized. */
    IM_STEP_MOTOR_STATE_IDLE,               /**< Initialized and not moving. */
    IM_STEP_MOTOR_STATE_PRECHARGE,          /**< Building starting torque. */
    IM_STEP_MOTOR_STATE_ACCELERATING,       /**< Period is decreasing toward target. */
    IM_STEP_MOTOR_STATE_RUNNING,            /**< Running at the target period. */
    IM_STEP_MOTOR_STATE_DECELERATING,       /**< Period is increasing toward the stop period. */
    IM_STEP_MOTOR_STATE_HOLDING,            /**< Holding the final electrical phase. */
    IM_STEP_MOTOR_STATE_ERROR,              /**< A runtime hardware error occurred. */
} im_step_motor_state_t;

/** @brief Stop behavior selected by the application. */
typedef enum {
    IM_STEP_MOTOR_STOP_DECELERATED = 0U, /**< Decelerate, then apply hold output. */
    IM_STEP_MOTOR_STOP_IMMEDIATE_HOLD,    /**< Stop stepping and apply hold output now. */
    IM_STEP_MOTOR_STOP_DISABLE_OUTPUT, /**< Stop stepping and disable outputs. */
    IM_STEP_MOTOR_STOP_DEFAULT, /**< Use backend policy reported by caps_get(). */
} im_step_motor_stop_mode_t;

/** @brief Events delivered through the registered callback. */
typedef enum {
    IM_STEP_MOTOR_EVENT_MOVE_COMPLETE = 0U, /**< A finite move completed. */
    IM_STEP_MOTOR_EVENT_STOPPED,             /**< A stop request completed. */
    IM_STEP_MOTOR_EVENT_OUTPUT_DISABLED,    /**< Motor outputs were disabled. */
    IM_STEP_MOTOR_EVENT_ERROR,              /**< Motion ended because of an error. */
} im_step_motor_event_t;

/** @brief Motion, current, and startup ramp configuration. */
typedef struct {
    uint32_t steps_per_revolution_positive; /**< Positive-direction calibration. */
    uint32_t steps_per_revolution_negative; /**< Negative-direction calibration. */
    uint32_t ramp_start_period_us;          /**< Slow period used at start/stop. */
    uint32_t ramp_period_step_us;           /**< Period increment per TCU tick. */
    uint16_t hold_duty_scale;               /**< 0..65535, maximum hold output. */
    uint16_t start_align_duty_scale;        /**< Duty reached before stepping. */
    uint16_t run_duty_scale;                /**< Steady-state differential duty. */
    uint16_t drive_ramp_step_scale;         /**< Duty increase per tick above 70%. */
    uint16_t stop_ramp_step_scale;          /**< Duty decrease per tick above 70%. */
    uint8_t precharge_tick_count;           /**< Initial fixed-phase tick count. */
    bool allow_period_clamp; /**< Explicitly allow backend rate limiting. */
    bool hold_after_init;                   /**< Apply hold output during init. */
} im_step_motor_config_t;

/** @brief Snapshot of the state that is safe for application polling. */
typedef struct {
    im_step_motor_state_t state;         /**< Current motion state. */
    im_step_motor_direction_t direction; /**< Current electrical direction. */
    bool output_enabled;                 /**< True when motor outputs are enabled. */
    bool busy;                           /**< True through the final step interval. */
    uint32_t current_period_us;          /**< Logical-step period, rounded up on GPIO. */
    uint32_t target_period_us;           /**< Requested target period. */
    uint32_t remaining_steps;            /**< Remaining finite logical steps. */
    uint64_t total_positive_steps;      /**< Lifetime positive logical steps. */
    uint64_t total_negative_steps;      /**< Lifetime negative logical steps. */
    uint32_t step_quantum;              /**< Logical steps per output: 1 or 32. */
    uint32_t current_step_interval_us;  /**< Exact native interval. */
    uint32_t target_step_interval_us;   /**< Accepted native target interval. */
    uint32_t requested_period_us;       /**< Most recent logical-period request. */
    uint32_t command_steps;             /**< Accepted quantized finite distance. */
    bool period_limited;               /**< Backend rate limit was applied. */
    int64_t position_steps;              /**< Signed accumulated position. */
    error_code_t error_code;             /**< Last asynchronous runtime error. */
} im_step_motor_status_t;

/**
 * @brief Event callback.
 * @param motor Motor instance that emitted the event.
 * @param event Event being reported.
 * @param user_data Application context supplied at registration.
 * @return None.
 * @note Completion and decelerated-stop events may run in TCU interrupt
 *       context; direct API operations invoke the callback in caller context.
 *       Callbacks must be short and nonblocking. Do not initialize, deinitialize
 *       or issue motion/output commands on the emitting instance from its
 *       callback; notify a task instead. GPIO does not deliver callbacks.
 */
typedef void (*im_step_motor_event_callback_t)(im_step_motor_t *motor,
                                               im_step_motor_event_t event,
                                               void *user_data);

/**
 * Static caller-owned handle. Zero-initialize before init and serialize task
 * calls. Private backend storage comes from a bounded static MID pool, not heap.
 * Do not copy/move this object while initialized. No backend fields are public.
 */
struct im_step_motor {
    struct im_step_motor_context *context;
};

typedef enum {
    IM_STEP_MOTOR_BACKEND_PWM = 0,
    IM_STEP_MOTOR_BACKEND_GPIO_HALF_STEP,
} im_step_motor_backend_t;

typedef struct {
    im_step_motor_backend_t backend;
    const char *name;
    uint32_t step_quantum;
    uint32_t min_step_interval_us;
    bool supports_hold;
    bool supports_duty;
    bool supports_precharge;
    bool supports_acceleration;
    bool supports_continuous;
    bool supports_callbacks;
    im_step_motor_stop_mode_t default_stop_mode;
} im_step_motor_caps_t;

/**
 * @brief Query the capabilities of the build-time selected backend.
 * @param[out] caps_out Non-NULL destination for the capability description.
 * @return IM_OK on success.
 * @retval IM_ERR_INVALID_PARAM caps_out is NULL.
 * @note Callable before initialization, from task or interrupt context. This
 *       read-only query neither reserves resources nor initializes hardware.
 */
error_code_t im_step_motor_caps_get(im_step_motor_caps_t *caps_out);

/**
 * @brief Initialize a caller-owned motor using the selected backend.
 * @param[in,out] motor Non-NULL, zero-initialized handle; keep it at the same
 *        address until deinitialization and do not copy it while initialized.
 * @param[in] config Non-NULL motion configuration, copied during initialization.
 * @param[in] port_config Non-NULL hardware routing and TCU clock description.
 * @return IM_OK on success; otherwise a listed or propagated backend/Port error.
 * @retval IM_ERR_INVALID_PARAM A pointer, calibration, timing, route or PWM
 *         tuning parameter is invalid for the selected backend.
 * @retval IM_ERR_ALREADY_EXISTS motor already has an assigned context.
 * @retval IM_ERR_NO_MEMORY The static MID instance pool is exhausted.
 * @retval IM_ERR_BUSY Required hardware resources are already owned.
 * @retval IM_ERR_UNSUPPORTED hold_after_init requests unsupported holding.
 * @note Task context; serialize instance access. Both directional calibrations
 *       must be nonzero. PWM duty, precharge and ramp tuning is inactive on GPIO.
 *       If manage_phase_pins is false, the BSP must reserve and configure the
 *       pads for the selected backend before this call. GPIO requires valid
 *       gpio_phase_a/b/c/d signals and does not support hold_after_init.
 *       Logical-step units, quantization and period limits are described above.
 */
error_code_t im_step_motor_init(im_step_motor_t *motor,
    const im_step_motor_config_t *config,
    const im_step_motor_port_config_t *port_config);

/**
 * @brief Stop motion, disable drive and release the instance's resources.
 * @param[in,out] motor Non-NULL initialized motor handle.
 * @return IM_OK on success; otherwise a listed or propagated cleanup error.
 * @retval IM_ERR_INVALID_PARAM motor is NULL.
 * @retval IM_ERR_NOT_READY motor is not initialized.
 * @retval IM_ERR_BUSY A PWM command is in progress; the handle remains valid.
 * @note Task context; exclude all other accesses to this instance during
 *       teardown. This does not wait for a finite move or perform deceleration.
 *       After backend teardown the handle and static MID slot are cleared,
 *       including on cleanup errors; an error does not prove all hardware
 *       resources were released. BSP-owned pad reservations are not released.
 */
error_code_t im_step_motor_deinit(im_step_motor_t *motor);

/**
 * @brief Start or retarget continuous motion without a finite distance limit.
 * @param[in,out] motor Non-NULL initialized motor handle.
 * @param[in] direction Logical direction in the common PWM convention.
 * @param[in] target_period_us Nonzero target microseconds per logical step.
 * @return IM_OK when accepted; otherwise a listed or propagated backend error.
 * @retval IM_ERR_INVALID_PARAM motor, direction or the converted period is
 *         invalid; out-of-range periods require allow_period_clamp.
 * @retval IM_ERR_NOT_READY The handle or PWM runtime state is not ready.
 * @retval IM_ERR_BUSY A PWM command is already in progress.
 * @retval IM_ERR_UNSUPPORTED The backend does not support continuous motion.
 * @note Task context; serialize instance access. Returns without waiting for
 *       motion. Replaces an active finite/continuous command, without queuing;
 *       motion continues until stopped, replaced or interrupted by an error.
 *       GPIO can propagate a latched runtime error; inspect status.error_code.
 */
error_code_t im_step_motor_run(im_step_motor_t *motor,
    im_step_motor_direction_t direction, uint32_t target_period_us);

/**
 * @brief Start or replace a finite move measured from the current position.
 * @param[in,out] motor Non-NULL initialized motor handle.
 * @param[in] direction Logical direction in the common PWM convention.
 * @param[in] step_count Nonzero requested distance in logical steps.
 * @param[in] target_period_us Nonzero target microseconds per logical step.
 * @return IM_OK when accepted; otherwise a listed or propagated backend error.
 * @retval IM_ERR_INVALID_PARAM An argument, period or quantized distance is
 *         invalid, including overflow beyond UINT32_MAX logical steps.
 * @retval IM_ERR_NOT_READY The handle or PWM runtime state is not ready.
 * @retval IM_ERR_BUSY A PWM command is already in progress.
 * @note Task context; serialize instance access. Replaces remaining distance;
 *       does not append or queue. Same-direction updates preserve timer count,
 *       phase and startup progress. Reversal restarts PWM precharge, while GPIO
 *       reverses from the last emitted phase to its adjacent phase.
 *       GPIO rounds to 32-logical-step units; status.command_steps reports the
 *       accepted distance. IM_OK is not completion; poll busy and error_code.
 */
error_code_t im_step_motor_move_steps(im_step_motor_t *motor,
    im_step_motor_direction_t direction, uint32_t step_count,
    uint32_t target_period_us);

/**
 * @brief Explicit tracking alias for replacing a finite move.
 * @param[in,out] motor Non-NULL initialized motor handle.
 * @param[in] direction Logical direction in the common PWM convention.
 * @param[in] step_count Nonzero requested remaining distance in logical steps.
 * @param[in] target_period_us Nonzero target microseconds per logical step.
 * @return IM_OK when accepted; otherwise IM_ERR_INVALID_PARAM,
 *         IM_ERR_NOT_READY, IM_ERR_BUSY or a propagated backend error.
 * @note Task context; serialize instance access. Identical to
 *       im_step_motor_move_steps(), including replacement, quantization,
 *       reversal and asynchronous completion; it never appends distance.
 */
error_code_t im_step_motor_move_update(im_step_motor_t *motor,
    im_step_motor_direction_t direction, uint32_t step_count,
    uint32_t target_period_us);

/**
 * @brief Replace a move using the direction-specific mechanical calibration.
 * @param[in,out] motor Non-NULL initialized motor handle.
 * @param[in] direction Logical direction; ignored for a nonpositive angle.
 * @param[in] angle_degrees Finite mechanical angle in degrees. A nonpositive
 *        value requests IM_STEP_MOTOR_STOP_DEFAULT, not reverse rotation.
 * @param[in] target_period_us Nonzero microseconds per logical step; ignored
 *        when angle_degrees requests a stop.
 * @return IM_OK when accepted; otherwise a listed or propagated backend error.
 * @retval IM_ERR_INVALID_PARAM A pointer, direction, period or angle is invalid,
 *         including NaN, infinity or an unrepresentable converted distance.
 * @retval IM_ERR_NOT_READY The handle or backend runtime state is not ready.
 * @retval IM_ERR_BUSY A PWM command is already in progress.
 * @note Task context; serialize instance access. Positive angles use the
 *       selected directional steps_per_revolution calibration and round to the
 *       nearest native step, with a one-native-step minimum. Replacement and
 *       completion semantics match im_step_motor_move_steps(); a default stop
 *       can complete asynchronously on PWM.
 */
error_code_t im_step_motor_move_angle(im_step_motor_t *motor,
    im_step_motor_direction_t direction, float angle_degrees,
    uint32_t target_period_us);

/**
 * @brief Request a backend-supported stop or immediately disable drive.
 * @param[in,out] motor Non-NULL initialized motor handle.
 * @param[in] mode Stop policy; DEFAULT selects caps_get().default_stop_mode.
 * @return IM_OK when accepted; otherwise a listed or propagated backend error.
 * @retval IM_ERR_INVALID_PARAM motor is NULL or mode is invalid.
 * @retval IM_ERR_NOT_READY motor is not initialized.
 * @retval IM_ERR_BUSY A PWM command is already in progress.
 * @retval IM_ERR_UNSUPPORTED Explicit hold/deceleration is unsupported.
 * @note Task context; serialize instance access. DEFAULT means decelerate then
 *       hold on PWM, and immediately disable outputs on GPIO. Unsupported
 *       explicit modes fail rather than silently changing policy. PWM
 *       deceleration is asynchronous and may emit additional steps; poll busy
 *       and error_code to observe completion. DISABLE_OUTPUT does not decelerate
 *       or release resources; the PWM idle TCU continues counting.
 */
error_code_t im_step_motor_stop(im_step_motor_t *motor,
    im_step_motor_stop_mode_t mode);

/**
 * @brief Update the target period of an active finite or continuous move.
 * @param[in,out] motor Non-NULL initialized motor handle.
 * @param[in] target_period_us Nonzero target microseconds per logical step.
 * @return IM_OK when accepted; otherwise IM_ERR_INVALID_PARAM for a NULL handle
 *         or invalid/unpermitted out-of-range period, IM_ERR_NOT_READY for an
 *         uninitialized handle or inactive move, or a backend error.
 * @note Task context; serialize instance access. Direction and remaining
 *       distance are unchanged. The backend applies the update through its
 *       tick/ramp logic; IM_OK does not mean the current period already matches
 *       the target. GPIO also returns IM_ERR_NOT_READY after a runtime error.
 */
error_code_t im_step_motor_period_update(im_step_motor_t *motor,
    uint32_t target_period_us);

/**
 * @brief Enable the idle PWM motor's holding waveform without starting motion.
 * @param[in,out] motor Non-NULL initialized motor handle.
 * @return IM_OK on success; otherwise a listed or propagated backend error.
 * @retval IM_ERR_INVALID_PARAM motor is NULL.
 * @retval IM_ERR_NOT_READY motor is not initialized.
 * @retval IM_ERR_BUSY PWM motion or another PWM command is in progress.
 * @retval IM_ERR_UNSUPPORTED The GPIO backend does not support holding.
 * @note Task context; serialize instance access. Uses the configured hold duty
 *       and does not advance the electrical phase. Move/run commands enable
 *       drive as needed; this call is not required before a motion command.
 */
error_code_t im_step_motor_output_enable(im_step_motor_t *motor);

/**
 * @brief Stop phase advancement and immediately disable the drive outputs.
 * @param[in,out] motor Non-NULL initialized motor handle.
 * @return IM_OK on success; otherwise IM_ERR_INVALID_PARAM for a NULL handle,
 *         IM_ERR_NOT_READY for an uninitialized handle, IM_ERR_BUSY for an
 *         in-progress PWM command, or a propagated backend error.
 * @note Task context; serialize instance access. Equivalent to
 *       im_step_motor_stop(motor, IM_STEP_MOTOR_STOP_DISABLE_OUTPUT) on both
 *       backends. Does not decelerate or release resources; the PWM idle TCU
 *       continues counting. GPIO does not emit an output-disabled callback.
 */
error_code_t im_step_motor_output_disable(im_step_motor_t *motor);

/**
 * @brief Read an interrupt-consistent snapshot for polling motion and errors.
 * @param[in] motor Non-NULL initialized motor handle.
 * @param[out] status_out Non-NULL destination; use its contents only on IM_OK.
 * @return IM_OK when the snapshot is available; otherwise IM_ERR_INVALID_PARAM
 *         for a NULL argument, IM_ERR_NOT_READY for an uninitialized handle,
 *         or a backend error.
 * @note Task context; serialize instance access, especially against deinit.
 *       IM_OK does not imply error-free motion: also inspect error_code.
 *       busy remains true through the final output interval. Positions and
 *       distances are logical steps, not encoder feedback. GPIO logical periods
 *       are rounded up; inspect the native *_step_interval_us fields when
 *       comparing exact requested/accepted intervals and period limiting.
 */
error_code_t im_step_motor_status_get(const im_step_motor_t *motor,
    im_step_motor_status_t *status_out);

/**
 * @brief Read the signed software position in common logical-step units.
 * @param[in] motor Non-NULL initialized motor handle.
 * @param[out] position_steps_out Non-NULL destination; unchanged on failure.
 * @return IM_OK on success; otherwise IM_ERR_INVALID_PARAM for a NULL argument,
 *         IM_ERR_NOT_READY for an uninitialized handle, or a backend error.
 * @note Task context; serialize instance access. Includes the logical origin
 *       set by im_step_motor_position_set(). This is accumulated output, not
 *       measured rotor position; query status separately for runtime errors.
 */
error_code_t im_step_motor_position_get(const im_step_motor_t *motor,
    int64_t *position_steps_out);

/**
 * @brief Set the current logical position without physically moving the motor.
 * @param[in,out] motor Non-NULL initialized motor handle.
 * @param[in] position_steps New signed software position in logical steps.
 * @return IM_OK on success; otherwise IM_ERR_INVALID_PARAM for a NULL handle,
 *         IM_ERR_NOT_READY for an uninitialized handle, IM_ERR_BUSY while a move
 *         is active, or a backend error.
 * @note Task context; serialize instance access. Changes the logical origin
 *       only when status.busy is false. Electrical phase and lifetime positive/
 *       negative counters are unchanged; this is not a homing operation.
 */
error_code_t im_step_motor_position_set(im_step_motor_t *motor,
    int64_t position_steps);

/**
 * @brief Register, replace or unregister the instance's optional event callback.
 * @param[in,out] motor Non-NULL initialized motor handle.
 * @param[in] callback Event handler, or NULL to unregister.
 * @param[in] user_data Opaque context passed to callback; may be NULL.
 * @return IM_OK on success; otherwise IM_ERR_INVALID_PARAM for a NULL handle,
 *         IM_ERR_NOT_READY for an uninitialized handle, or IM_ERR_UNSUPPORTED
 *         for a non-NULL callback on the GPIO backend.
 * @note Task context; serialize instance access. PWM callbacks may execute in
 *       TCU interrupt context or synchronously during an API call, not on a
 *       worker task. Follow im_step_motor_event_callback_t restrictions and keep
 *       user_data valid while callbacks can occur. GPIO accepts NULL as a no-op;
 *       use status_get() polling instead of callbacks on that backend.
 */
error_code_t im_step_motor_callback_register(im_step_motor_t *motor,
    im_step_motor_event_callback_t callback, void *user_data);

#ifdef __cplusplus
}
#endif
#endif /* IM_STEP_MOTOR_H */
