#ifndef CRITICAL_THREAD_COND_H
#define CRITICAL_THREAD_COND_H

#include <os/os_def.h>

/**
 * @file critical_thread_cond.h
 * @brief Condition wait API intended for critical-section wait paths.
 */

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Critical condition object.
 */
typedef struct critical_thread_cond_struct {
    /** Wait queue reserved for backend use. */
    wait_queue_t wait_queue;
    /** Native backend object handle. */
    void *native_handle;
    /** Number of current waiters. */
    unsigned int waiter_count;
} critical_thread_cond_t;

#define __CRITICAL_THREAD_COND_INITIALIZER(condname) \
    {                                                 \
        .wait_queue = LIST_HEAD_INIT(condname.wait_queue), \
        .native_handle = NULL,                       \
        .waiter_count = 0U,                          \
    }

#define DEFINE_CRITICAL_THREADCOND(condname) \
    critical_thread_cond_t condname = __CRITICAL_THREAD_COND_INITIALIZER(condname)

/**
 * @brief Wait condition with timeout while releasing critical section.
 * @param cond Critical condition object.
 * @param timeout_ms Timeout in milliseconds.
 * @return 0 when signaled, otherwise -1.
 */
int os_critical_thread_cond_wait_timeout(critical_thread_cond_t *cond,
                                      uint32_t timeout_ms);

/**
 * @brief Wait condition until absolute end time while releasing critical section.
 * @param cond Critical condition object.
 * @param end Absolute timeout in microseconds.
 * @return 0 when signaled, otherwise -1.
 */
int os_critical_thread_cond_wait_until(critical_thread_cond_t *cond, uint64_t end);

/**
 * @brief Initialize one critical condition object.
 * @param cond Critical condition object.
 */
void os_critical_thread_cond_init(critical_thread_cond_t *cond);

/**
 * @brief Deinitialize one critical condition object.
 * @param cond Critical condition object.
 * @note Call only after preventing new wait, signal, and broadcast operations,
 *       and after all waiters have left. The object may be initialized again.
 */
void os_critical_thread_cond_uninit(critical_thread_cond_t *cond);

/**
 * @brief Wait condition indefinitely while releasing critical section.
 * @param cond Critical condition object.
 */
void os_critical_thread_cond_wait(critical_thread_cond_t *cond);

/**
 * @brief Wake one waiter.
 * @param cond Critical condition object.
 */
void os_critical_thread_cond_signal(critical_thread_cond_t *cond);

/**
 * @brief Wake all waiters.
 * @param cond Critical condition object.
 */
void os_critical_thread_cond_broadcast(critical_thread_cond_t *cond);

#ifdef __cplusplus
}
#endif

#endif /* CRITICAL_THREAD_COND_H */
