/**
 * @file audio_run_status_ctrl.h
 * @brief Audio worker state transitions and shutdown synchronization.
 */

#ifndef _AUDIO_RUN_STATUS_CTRL_H_
#define _AUDIO_RUN_STATUS_CTRL_H_

#include <stdbool.h>

/** @brief Maximum wait for worker shutdown, in milliseconds. */
#define AUDIO_EXIT_TIMEOUT_MS 2000

/** @brief Audio worker lifecycle states. */
typedef enum {
    AUDIO_RUN_INIT = 0, /**< Idle; no worker is running. */
    AUDIO_RUN_RUNNING, /**< Worker launched and not asked to stop. */
    AUDIO_RUN_STOP, /**< Shutdown requested; teardown may still be in progress. */
} audio_run_status_t;

/** @brief Initialize the shared state transition mutex before starting workers. */
void im_audio_run_status_lock_init(void);
/**
 * @brief Apply a valid lifecycle transition under the shared mutex.
 * @param[in,out] status Worker state to update.
 * @param target Requested state.
 * @param name Service name for diagnostics, or NULL for the default name.
 * @return true if the transition was applied; false otherwise.
 */
bool im_audio_run_status_set(volatile audio_run_status_t *status,
                             audio_run_status_t target, const char *name);
/**
 * @brief Poll a worker state until it reaches the requested value.
 * @param status Worker state to observe.
 * @param target State to wait for.
 * @param timeout_ms Timeout in milliseconds, or a negative value to wait indefinitely.
 * @param name Service name for diagnostics, or NULL for the default name.
 * @return 0 when the target is reached, or -1 on timeout or null state pointer.
 */
int im_audio_run_status_wait(volatile audio_run_status_t *status,
                             audio_run_status_t target, int timeout_ms,
                             const char *name);

#endif /* _AUDIO_RUN_STATUS_CTRL_H_ */
