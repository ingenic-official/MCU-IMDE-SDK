/**
 * @file hal_v0_core.h
 * @brief HAL interface for V0 core lifecycle control and state query.
 *
 * V0-side API (called on V0 itself):
 *   hal_v0_core_enter_sleep() -- Execute WFI, enter sleep/idle.
 *   hal_v0_core_get_state() -- Return the current core lifecycle state.
 *
 * V1-side API (called from V1 to query V0 lifecycle state):
 *   hal_v0_core_is_sleeping() -- Check whether V0 is sleeping.
 *   hal_v0_core_is_in_reset() -- Check whether V0 is in reset.
 *   hal_v0_core_is_reset_held() -- Check whether V1 is holding V0 reset.
 *   hal_v0_core_start() -- Release V0 soft reset.
 *   hal_v0_core_stop() -- Hold V0 soft reset after V0 has entered sleep.
 */
#ifndef HAL_V0_CORE_H
#define HAL_V0_CORE_H

#include <stdbool.h>

#include "im_error.h"

#ifdef __cplusplus
extern "C" {
#endif

/** V0 core lifecycle states. */
typedef enum {
    HAL_V0_CORE_STATE_UNKNOWN  = 0, /**< Cannot determine state. */
    HAL_V0_CORE_STATE_RUNNING  = 1, /**< Core is running normally. */
    HAL_V0_CORE_STATE_SLEEPING = 2, /**< Core is in sleep (WFI). */
    HAL_V0_CORE_STATE_RESET    = 3, /**< Core is in reset. */
} hal_v0_core_state_t;

/* ========================================================================
 *  V0-Side API (called on V0 itself)
 * ======================================================================== */

/**
 * @brief Execute WFI and enter idle/sleep state.
 *
 * The core remains idle until an enabled wakeup interrupt is delivered.
 *
 * @note This function does not return unless the core is woken by an
 *       interrupt and the caller resumes.  For a clean shutdown V0 must
 *       disable MEIE before calling this function so that only a hard
 *       reset can wake it.
 */
void hal_v0_core_enter_sleep(void);

/**
 * @brief Query the current V0 core lifecycle state.
 * @return One of ::hal_v0_core_state_t.
 */
hal_v0_core_state_t hal_v0_core_get_state(void);

/* ========================================================================
 *  V1-Side API (called from V1 via CCU register reads)
 * ======================================================================== */

/**
 * @brief Check whether the V0 core is in sleep (WFI) state.
 * @return true when V0 is currently sleeping.
 */
bool hal_v0_core_is_sleeping(void);

/**
 * @brief Check whether the V0 core is in reset state.
 * @return true when V0 is currently in reset.
 */
bool hal_v0_core_is_in_reset(void);

/**
 * @brief Check whether V0 reset is currently held by V1.
 * @return true when V1 is currently holding V0 in reset.
 */
bool hal_v0_core_is_reset_held(void);

/**
 * @brief Release V0 from soft reset.
 * @return IM_OK on success, IM_ERR_UNSUPPORTED on non-V1 builds.
 */
error_code_t hal_v0_core_start(void);

/**
 * @brief Hold V0 in soft reset after it has entered sleep.
 * @return IM_OK on success, IM_ERR_BUSY if V0 is not sleeping, otherwise an
 *         error code.
 */
error_code_t hal_v0_core_stop(void);

#ifdef __cplusplus
}
#endif

#endif /* HAL_V0_CORE_H */
