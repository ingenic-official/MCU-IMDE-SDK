#ifndef _FREERTOS_THREAD_H_
#define _FREERTOS_THREAD_H_

#include <stdint.h>
#include <stdio.h>
#include <unistd.h>

/**
 * @file thread.h
 * @brief OS thread management API.
 */

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Thread priority identifiers.
 */
typedef enum {
    /** Idle/background priority. */
    OS_priority_idle = 0,
    /** Low priority. */
    OS_priority_low,
    /** Normal/default priority. */
    OS_priority_normal,
    /** High priority. */
    OS_priority_high,
    /** Highest realtime priority. */
    OS_priority_realtime,
    /** Invalid priority marker. */
    OS_priority_err,
} os_priority_id;

/**
 * @brief Check whether one priority value is valid.
 * @param priority Priority value to check.
 * @return Non-zero when valid, otherwise 0.
 */
static inline int os_priority_is_valid(os_priority_id priority)
{
    return (unsigned int)priority < OS_priority_err;
}

/** Opaque thread handle. */
typedef void *thread_ptr_t;

/**
 * @brief Thread runtime states.
 */
typedef enum {
    /** Thread is currently running. */
    OS_thread_running = 0,
    /** Thread is ready to run. */
    OS_thread_ready,
    /** Thread is blocked by wait object or delay. */
    OS_thread_blocked,
    /** Thread is suspended. */
    OS_thread_suspended,
    /** Thread has exited or been deleted. */
    OS_thread_deleted,
    /** Invalid/unknown state. */
    OS_thread_err,
} os_thread_state_id;

/**
 * @brief Thread entry callback type.
 * @param data User data passed at thread creation.
 */
typedef void (*thread_func_t)(void *data);

struct console_device;

/**
 * @brief Create one thread.
 * @param thread_name Thread name string, can be NULL.
 * @param stack_depth Stack size in bytes.
 * @param thread_func Thread entry callback.
 * @param data User data passed to entry callback.
 * @return Thread handle on success, NULL on failure.
 */
thread_ptr_t os_thread_create(const char *thread_name,
                           unsigned int stack_depth,
                           thread_func_t thread_func,
                           void *data);

/**
 * @brief Delete one thread.
 * @param thread Thread handle, NULL means current thread.
 */
void os_thread_delete(thread_ptr_t thread);

/**
 * @brief Set thread return value for join.
 * @param thread Thread handle, NULL means current thread.
 * @param retval Return value pointer.
 */
void os_thread_set_retval(thread_ptr_t thread, void *retval);

/**
 * @brief Join one thread and optionally fetch return value.
 * @param thread Thread handle.
 * @param retval Output return value pointer, can be NULL.
 * @return 0 on success, otherwise -1.
 */
int os_thread_join(thread_ptr_t thread, void **retval);

/**
 * @brief Detach a thread for automatic resource release on exit.
 * @param thread Thread handle, NULL means current thread.
 * @return 0 on success, otherwise -1. The baremetal backend always returns -1.
 * @note The thread must not have a joiner, and callers must prevent concurrent
 *       join and detach operations. A detached thread cannot be joined.
 *       Resources are released immediately if the thread has already exited.
 */
int os_thread_detach(thread_ptr_t thread);

/**
 * @brief Set thread priority.
 * @param thread Thread handle, NULL means current thread.
 * @param priority Priority value.
 */
void os_thread_set_priority(thread_ptr_t thread, os_priority_id priority);

/**
 * @brief Get thread priority.
 * @param thread Thread handle, NULL means current thread.
 * @return Priority value, or OS_priority_err when unavailable.
 */
os_priority_id os_thread_get_priority(thread_ptr_t thread);

/**
 * @brief Suspend one thread.
 * @param thread Thread handle, NULL means current thread.
 */
void os_thread_suspend(thread_ptr_t thread);

/**
 * @brief Get thread name.
 * @param thread Thread handle, NULL means current thread.
 * @return Thread name string, or NULL when unavailable.
 */
const char *os_thread_get_name(thread_ptr_t thread);

/**
 * @brief Resume one suspended thread.
 * @param thread Thread handle.
 */
void os_thread_resume(thread_ptr_t thread);

/** Yield current thread. */
void os_thread_yield(void);

/**
 * @brief Get thread state.
 * @param thread Thread handle.
 * @return Thread state.
 */
os_thread_state_id os_thread_get_state(thread_ptr_t thread);

/**
 * @brief Get current thread handle.
 * @return Current thread handle, or NULL when unavailable.
 */
thread_ptr_t os_thread_get_current(void);

/**
 * @brief Check whether thread is suspended.
 * @param thread Thread handle.
 * @return 1 when suspended, otherwise 0.
 */
int os_thread_is_suspend(thread_ptr_t thread);

/**
 * @brief Check whether thread is ready.
 * @param thread Thread handle.
 * @return 1 when ready, otherwise 0.
 */
int os_thread_is_ready(thread_ptr_t thread);

/**
 * @brief Check whether thread is deleted.
 * @param thread Thread handle.
 * @return 1 when deleted, otherwise 0.
 */
int os_thread_is_deleted(thread_ptr_t thread);

/** Wait indefinitely for thread wake event. */
void os_thread_wait(void);

/**
 * @brief Wait for thread wake event with timeout.
 * @param ms Timeout in milliseconds.
 * @return 0 when woken, otherwise -1.
 */
int os_thread_wait_timeout(uint32_t ms);

/**
 * @brief Wait for thread wake event until absolute end time.
 * @param end Absolute timeout in microseconds.
 * @return 0 when woken, otherwise -1.
 */
int os_thread_wait_until(uint64_t end);

/**
 * @brief Wake one thread from os_thread_wait*().
 * @param thread Target thread handle.
 */
void os_thread_wakeup(thread_ptr_t thread);

/**
 * @brief Sleep current thread in seconds.
 * @param sec Delay in seconds.
 * @return Always 0.
 */
unsigned sleep(unsigned int sec);

/**
 * @brief Sleep current thread in milliseconds.
 * @param msec Delay in milliseconds.
 */
void os_msleep(unsigned int msec);

/**
 * @brief Sleep current thread in milliseconds.
 * @param msec Delay in milliseconds.
 * @note Equivalent to os_msleep, the new code should prioritize the use of os_msleep.
 */
void msleep(unsigned int msec);

/**
 * @brief Sleep current thread in microseconds.
 * @param usec Delay in microseconds.
 * @return 0 on success.
 */
int usleep(useconds_t usec);

/**
 * @brief Get thread user data pointer.
 * @param thread Thread handle, NULL means current thread.
 * @return User data pointer, or NULL.
 */
void *os_thread_get_user_data(thread_ptr_t thread);

/**
 * @brief Set thread user data pointer.
 * @param thread Thread handle, NULL means current thread.
 * @param user_data User data pointer.
 */
void os_thread_set_user_data(thread_ptr_t thread, void *user_data);

/**
 * @brief Get console binding for one thread.
 * @param thread Thread handle, NULL means current thread.
 * @return Console pointer, or NULL.
 */
struct console_device *os_thread_get_console(thread_ptr_t thread);

/**
 * @brief Set console binding for one thread.
 * @param thread Thread handle, NULL means current thread.
 * @param console Console device pointer.
 */
void os_thread_set_console(thread_ptr_t thread, struct console_device *console);

/**
 * @brief Get accumulated runtime of one thread.
 * @param thread Thread handle, NULL means current thread.
 * @return Runtime in microseconds.
 */
uint64_t os_thread_get_totalruntime(thread_ptr_t thread);

#ifdef __cplusplus
}
#endif

#endif /* _FREERTOS_THREAD_H_ */
