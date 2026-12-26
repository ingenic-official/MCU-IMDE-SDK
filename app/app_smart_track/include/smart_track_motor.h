/**
 * @file smart_track_motor.h
 * @brief Step-motor output for the smart-track target.
 */
#ifndef __SMART_TRACK_MOTOR_H__
#define __SMART_TRACK_MOTOR_H__

#include <stdbool.h>
#include <stdint.h>

#include "im_config.h"
#include "ivs_common.h"
#if defined(CONFIG_SMART_TRACK_POWER)
#include "im_error.h"
#endif

/**
 * @brief Initialise the step-motor driver and enable tracking output.
 *
 * No-op when the driver is already running or the configuration cannot be
 * loaded.
 */
void jz_smart_track_motor_start(void);

/**
 * @brief Stop the motor and clear the current tracking state.
 */
void jz_smart_track_motor_stop(void);

#if defined(CONFIG_SMART_TRACK_POWER)
/**
 * @brief Stop motion and reset the tracking controller, reporting driver failure.
 * @return IM_OK if stopped/already inactive, otherwise the driver error.
 * @note Call only from the product worker that owns the motor.
 */
error_code_t jz_smart_track_motor_stop_checked(void);

/**
 * @brief Start asynchronous pan at the configured manual period.
 * @param turn_left True for left, false for right, using the configured wiring.
 * @param turn_count Number of output-shaft revolutions, or zero for continuous pan.
 * @return IM_OK, IM_ERR_NOT_READY, or a driver error.
 * @note Call only from the product worker, after stopping any previous motion.
 */
error_code_t jz_smart_track_motor_manual_start(bool turn_left, uint8_t turn_count);

/**
 * @brief Check motion status, including the last motor driver error.
 * @param[out] is_busy True while the motor is moving, unchanged on error.
 * @return IM_OK, IM_ERR_INVALID_PARAM, IM_ERR_NOT_READY, or a driver error.
 * @note Call only from the product worker that owns the motor.
 */
error_code_t jz_smart_track_motor_is_busy(bool *is_busy);
#endif

/**
 * @brief De-initialise the step-motor driver.
 */
void jz_smart_track_motor_uninit(void);

/**
 * @brief Pause motor movement (PWM holds; GPIO switches all outputs off).
 *
 * Used while a tracked target is temporarily lost.
 */
void jz_smart_track_motor_hold(void);

/**
 * @brief Forget the tracked id and lost-target state without touching the driver.
 */
void jz_smart_track_motor_clear_track(void);

/**
 * @brief Get the id of the target the motor is following.
 * @return Tracking id, or 0 when the motor is idle.
 */
int jz_smart_track_motor_get_track_id(void);

/**
 * @brief Get the number of consecutive frames the tracked target has been lost.
 * @return Lost frame count.
 */
int jz_smart_track_motor_get_lost_cnt(void);

/**
 * @brief Get the image shift produced by motor movement since the previous frame.
 * @return Horizontal shift in pixels.
 */
int jz_smart_track_motor_get_frame_delta_pixels(void);

/**
 * @brief Check whether automatic retracking is armed after a lost target.
 * @return true when the next frame should pick the largest person for
 *         retracking; false otherwise.
 */
bool jz_smart_track_motor_get_lost_retrack_pending(void);

/**
 * @brief Sample the motor position and update the per-frame image shift.
 *
 * Call once per processed frame, before the detection result is used.
 */
void jz_smart_track_motor_update_step(void);

/**
 * @brief Steer the motor toward a target box.
 * @param track_box Target box in frame coordinates.
 */
void jz_smart_track_motor_control_track_box(IVSRect track_box);

/**
 * @brief Report the target followed in the current frame.
 * @param track_id Algorithm tracking id of the target.
 * @param track_box Target box in frame coordinates.
 */
void jz_smart_track_motor_on_target(int track_id, IVSRect track_box);

/**
 * @brief Report that the tracked target was lost in the current frame.
 *
 * Holds the motor for the configured number of frames, then stops it or arms
 * automatic retracking depending on lost_retrack.
 */
void jz_smart_track_motor_on_target_lost(void);

#endif /* __SMART_TRACK_MOTOR_H__ */
