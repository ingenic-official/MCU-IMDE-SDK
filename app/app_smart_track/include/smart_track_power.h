/**
 * @file smart_track_power.h
 * @brief CZQ7 smart-track product soft-latch power management.
 *
 * Emulates the PMIC behaviour the board does not have: configurable power-key
 * holds are required to boot and to shut down, a critically low battery
 * requests a shutdown, and 15 minutes without confirmed tracking or manual
 * pan also power the board off. Built when CONFIG_SMART_TRACK_POWER is enabled.
 * Keeping it disabled lets a board powered directly from USB boot without
 * the key being held.
 */
#ifndef SMART_TRACK_POWER_H
#define SMART_TRACK_POWER_H

#include <stdbool.h>
#include <stdint.h>

#include "im_error.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Hold the board alive only if the power key is being held.
 *
 * Called once from main() before board and application initialization.
 *
 * A key held for the configured power-on period re-asserts the latch and
 * returns IM_OK. A key released earlier releases the latch and returns
 * IM_ERR_NOT_READY, and the caller must not continue initializing. A battery
 * below SMART_TRACK_BATTERY_POWER_ON_MIN_MV also releases the latch and returns
 * IM_ERR_NOT_READY.
 *
 * If the key is not pressed at entry the latch is released and
 * IM_ERR_NOT_READY is returned: the board was not switched on by the user.
 *
 * @return IM_OK to continue booting, IM_ERR_NOT_READY to abandon the boot.
 * @note Call from task context after bsp_pinmux_init(), before
 *       smart_track_battery_start() (the battery one-shot read needs ADC instance 1).
 */
error_code_t smart_track_power_wait_power_on(void);

/**
 * @brief Start the button monitor thread.
 *
 * The thread waits for the boot key to be released, then requests shutdown
 * after the configured power-off hold period. It queues short clicks for
 * the product worker to handle tracking and manual pan. It consumes requests
 * posted by smart_track_power_request_shutdown(), and requests one itself
 * after 15 minutes without confirmed tracking or manual pan, measured from
 * monitor start if there has been no activity yet.
 * During shutdown the latch stays released while the key is held. The
 * power-drop timeout starts only after a debounced release; another press
 * restarts that interval instead of immediately re-asserting the latch.
 *
 * @return IM_OK on success, IM_ERR_NO_MEMORY if the thread cannot be created.
 */
error_code_t smart_track_power_start(void);

/** @brief Stop the button monitor thread. */
void smart_track_power_stop(void);

/**
 * @brief Register the callback that runs before the latch is released.
 * @param hook Function that stops the motor and the LEDs; may be NULL.
 * @note The hook runs in the power thread. Keep it short and do not call
 *       smart_track_power_stop() or block on the shutdown sequence.
 */
void smart_track_power_set_shutdown_hook(void (*hook)(void));

/**
 * @brief Refresh the idle timer after confirming a tracked target on a frame.
 * @note Call from the detection thread when a valid target is selected for
 *       tracking. Do not call for a retained target ID on a lost frame or for
 *       a person detected while tracking is paused.
 */
void smart_track_power_note_tracking(void);

/**
 * @brief Request a shutdown from any thread.
 *
 * Used by the battery monitor for a critical battery and by the idle auto-off.
 * Safe to call before smart_track_power_start(): the request is consumed as
 * soon as the thread runs.
 */
void smart_track_power_request_shutdown(void);

/**
 * @brief Check whether a shutdown is pending or already in progress.
 * @return true after smart_track_power_request_shutdown() until the latch is released.
 */
bool smart_track_power_shutdown_requested(void);

#ifdef __cplusplus
}
#endif

#endif /* SMART_TRACK_POWER_H */
