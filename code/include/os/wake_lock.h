#ifndef OS_WAKE_LOCK_H
#define OS_WAKE_LOCK_H

#include <stdbool.h>
#include <stdint.h>

/**
 * @file wake_lock.h
 * @brief OS wake-lock API for preventing idle/power-down paths while work is active.
 */

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Wake-lock object owned by the caller.
 */
struct wake_lock {
    /** Debug name shown by wake_locks_show(). */
    const char *name;
    /** Recursive lock reference count. */
    uint32_t ref_count;
    /** Whether os_wake_lock_init() has completed. */
    bool is_initialized;
    /** Whether a timeout release is currently armed. */
    bool timeout_active;
    /** Absolute timeout deadline in microseconds for diagnostics/fallbacks. */
    uint64_t timeout_deadline_us;
    /** Reserved backend-private handle. */
    void *native_timer;
    /** Internal list links. */
    struct wake_lock *prev;
    struct wake_lock *next;
};

/**
 * @brief Initialize one wake lock.
 * @param lock Wake-lock object.
 * @param name Optional debug name.
 */
void os_wake_lock_init(struct wake_lock *lock, const char *name);

/**
 * @brief Remove one wake lock from the global list and release backend resources.
 * @param lock Wake-lock object.
 */
void os_wake_lock_deinit(struct wake_lock *lock);

/**
 * @brief Increment one wake-lock reference count.
 * @param lock Wake-lock object.
 */
void wake_lock(struct wake_lock *lock);

/**
 * @brief Increment one wake-lock reference and auto-release it after timeout.
 * @param lock Wake-lock object.
 * @param timeout_us Timeout in microseconds.
 * @note Timeout release is refreshed by wait/query paths and, on FreeRTOS, the
 *       idle hook. It is intended for idle/power gating, not hard real-time
 *       timer expiry.
 */
void os_wake_lock_timeout(struct wake_lock *lock, uint32_t timeout_us);

/**
 * @brief Decrement one wake-lock reference count.
 * @param lock Wake-lock object.
 */
void wake_unlock(struct wake_lock *lock);

/**
 * @brief Query whether one wake lock is currently held.
 * @param lock Wake-lock object.
 * @return 1 when locked, otherwise 0.
 */
int os_wake_lock_is_locked(struct wake_lock *lock);

/**
 * @brief Get the number of wake-lock objects currently held.
 * @return Number of wake locks with non-zero reference count.
 */
int os_wake_lock_get_locked_count(void);

/**
 * @brief Wait until all wake locks are released.
 * @param timeout_ms Timeout in milliseconds, or OS_TIMEOUT_NOT_LIMIT_MS.
 * @return 0 when all wake locks are released, otherwise -1 on timeout/error.
 */
int os_wake_lock_wait_unlock_timeout(uint32_t timeout_ms);

/**
 * @brief Wait until all wake locks are released while already in critical section.
 * @param timeout_ms Timeout in milliseconds, or OS_TIMEOUT_NOT_LIMIT_MS.
 * @return 0 when all wake locks are released, otherwise -1 on timeout/error.
 */
int os_wake_lock_wait_timeout(uint32_t timeout_ms);

/**
 * @brief Log all initialized wake locks and their reference counts.
 */
void wake_locks_show(void);

#ifdef __cplusplus
}
#endif

#endif /* OS_WAKE_LOCK_H */
