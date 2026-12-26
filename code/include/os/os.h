#ifndef _OS_H_
#define _OS_H_

#include <stdint.h>

/**
 * @file os.h
 * @brief OS abstraction top-level API.
 */

/** Infinite timeout in milliseconds. */
#define OS_TIMEOUT_NOT_LIMIT_MS  -1
/** Infinite absolute timeout marker in microseconds. */
#define OS_TIMEOUT_NOT_LIMIT_END -1

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Convert a relative timeout to absolute systick end time.
 * @param timeout_ms Relative timeout in milliseconds.
 * @return Absolute timeout in microseconds, or OS_TIMEOUT_NOT_LIMIT_END.
 */
uint64_t timeout_to_systick_us(uint32_t timeout_ms);

/**
 * @brief Convert an absolute systick end time to relative timeout.
 * @param end Absolute timeout in microseconds.
 * @return Relative timeout in milliseconds, or OS_TIMEOUT_NOT_LIMIT_MS.
 */
uint32_t systick_us_to_timeout(uint64_t end);

/** Enter critical section. */
void os_enter_critical(void);

/** Exit critical section. */
void os_exit_critical(void);

/**
 * @brief Query whether current context is inside critical section.
 * @return 1 when in critical section, otherwise 0.
 */
int os_is_enter_critical(void);

/**
 * @brief Query whether current context is interrupt handler mode.
 * @return 1 when in ISR context, otherwise 0.
 */
int os_in_handler_mode(void);

/** Start OS scheduler. */
void os_start_scheduler(void);

/** Stop OS scheduler. */
void os_end_scheduler(void);

/**
 * @brief Disarm the scheduler tick timer before CPU sleep.
 * @note Call with the timer interrupt disabled. This does not suspend task
 *       scheduling or compensate ticks elapsed while the timer is stopped.
 *       Bare-metal backends treat this as a no-op.
 */
void os_suspend_scheduler_timer(void);

/**
 * @brief Reinitialize the scheduler tick source after CPU power resume.
 * @note Call before enabling interrupts when resume jumps back into a
 *       pre-suspend context. Bare-metal backends treat this as a no-op.
 */
void os_resume_scheduler_timer(void);

/**
 * @brief Query whether scheduler is running.
 * @return 1 when running, otherwise 0.
 */
int os_is_running(void);

/**
 * @brief Compatibility alias kept for legacy code that used the old misspelled name.
 * @return 1 when running, otherwise 0.
 * @note Prefer os_is_running() in new code.
 */
int os_is_runing(void);

/** Yield CPU to scheduler. */
void os_schedule(void);

/**
 * @brief Set errno for current execution context.
 * @param error Error code value.
 */
void os_set_errno(int error);

/**
 * @brief Get errno for current execution context.
 * @return Current error code value.
 */
int os_get_errno(void);

/**
 * @brief Get accumulated idle time.
 * @return Idle time in microseconds.
 */
uint64_t os_get_total_idle_time(void);

/** Disable scheduler preemption in thread context. */
void os_disable_preempt(void);

/** Re-enable scheduler preemption in thread context. */
void os_enable_preempt(void);

/**
 * @brief Query whether preemption is disabled.
 * @return 1 when preemption is disabled, otherwise 0.
 */
int os_preempt_is_disabled(void);

/**
 * @brief Query whether the caller is in normal task context.
 * @return 1 from a running task outside interrupt handlers and OS critical
 *         sections, with preemption and local CPU interrupts enabled. Otherwise
 *         returns 0. Bare-metal backends always return 0.
 * @note Directly masking local CPU interrupts, for example with
 *       local_irq_save(), also makes this function return 0.
 */
int os_is_normal_task_context(void);

/** Stop the secondary core when supported by platform. */
void os_stop_other_cpu(void);

/** Start the secondary core when supported by platform. */
void os_start_other_cpu(void);

#ifdef __cplusplus
}
#endif

#include <os/thread.h>
#include <os/mutex.h>
#include <os/thread_cond.h>
#include <os/critical_thread_cond.h>
#include <os/thread_waiter.h>
#include <os/semaphore.h>
#include <os/wake_lock.h>

#endif /* _OS_H_ */
