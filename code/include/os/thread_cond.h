#ifndef __OS_THREAD_COND_H__
#define __OS_THREAD_COND_H__

#include <os/os_def.h>
#include <os/mutex.h>

/**
 * @file thread_cond.h
 * @brief OS condition variable API.
 */

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Condition variable object.
 */
typedef struct thread_cond_struct {
    /** Associated mutex pointer while waiting. */
    struct mutex *mutex;
    /** Wait queue reserved for backend use. */
    wait_queue_t wait_queue;
    /** Native backend object handle. */
    void *native_handle;
    /** Number of current waiters. */
    unsigned int waiter_count;
} thread_cond_t;

/** Maximum number of supported waiters. */
#define MAX_WAITERS INT32_MAX

/** Infinite timeout in milliseconds for thread condition wait. */
#define THREAD_COND_TIMEOUT_NO_LIMIT_MS -1

#define __THREAD_COND_INITIALIZER(condname) \
    {                                        \
        .mutex = NULL,                       \
        .wait_queue = LIST_HEAD_INIT(condname.wait_queue), \
        .native_handle = NULL,               \
        .waiter_count = 0U,                  \
    }

#define DEFINE_THREADCOND(condname) \
    thread_cond_t condname = __THREAD_COND_INITIALIZER(condname)

/**
 * @brief Initialize one condition variable.
 * @param cond Condition variable object.
 */
void os_thread_cond_init(thread_cond_t *cond);

/**
 * @brief Deinitialize one condition variable.
 * @param cond Condition variable object.
 * @note Call only after preventing new wait, signal, and broadcast operations,
 *       and after all waiters have left. The object may be initialized again.
 */
void os_thread_cond_uninit(thread_cond_t *cond);

/**
 * @brief Wait condition with timeout.
 * @param cond Condition variable object.
 * @param mutex Locked mutex associated with condition.
 * @param timeout_ms Timeout in milliseconds.
 * @return 0 when signaled, otherwise -1.
 */
int os_thread_cond_wait_timeout(thread_cond_t *cond,
                             struct mutex *mutex,
                             uint32_t timeout_ms);

/**
 * @brief Wait condition until absolute end time.
 * @param cond Condition variable object.
 * @param mutex Locked mutex associated with condition.
 * @param end Absolute timeout in microseconds.
 * @return 0 when signaled, otherwise -1.
 */
int os_thread_cond_wait_until(thread_cond_t *cond,
                           struct mutex *mutex,
                           uint64_t end);

/**
 * @brief Wait condition indefinitely.
 * @param cond Condition variable object.
 * @param mutex Locked mutex associated with condition.
 */
void os_thread_cond_wait(thread_cond_t *cond, struct mutex *mutex);

/**
 * @brief Wake one waiter.
 * @param cond Condition variable object.
 */
void os_thread_cond_signal(thread_cond_t *cond);

/**
 * @brief Wake all waiters.
 * @param cond Condition variable object.
 */
void os_thread_cond_broadcast(thread_cond_t *cond);

#ifdef __cplusplus
}
#endif

#endif /* __OS_THREAD_COND_H__ */
