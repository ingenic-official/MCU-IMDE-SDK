#ifndef _THREAD_WAITER_H_
#define _THREAD_WAITER_H_

#include "im_config.h"
#include <os/os_def.h>

/**
 * @file thread_waiter.h
 * @brief Single-thread waiter/wakeup helper API.
 */

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Thread waiter object.
 */
typedef struct thread_waiter {
    /** Waiting thread handle. */
    volatile void *thread;
    /** Pending wakeup flag. */
    volatile int is_pending;
    /** Native backend object handle. */
    void *native_handle;
#if defined(CONFIG_OS_BACKEND_FREERTOS)
    /** Opaque storage for the statically allocated FreeRTOS semaphore. */
    uintptr_t native_storage[20];
#endif
} thread_waiter_t;

#define __THREAD_WAITER_INITIALIZER(waitername) \
    {                                            \
        .thread = NULL,                          \
        .is_pending = 0,                         \
        .native_handle = NULL,                   \
    }

#define DEFINE_THREAD_WAITER(waitername) \
    thread_waiter_t waitername = __THREAD_WAITER_INITIALIZER(waitername)

/**
 * @brief Initialize one waiter object.
 * @param waiter Waiter object.
 */
void os_thread_waiter_init(thread_waiter_t *waiter);

/**
 * @brief Deinitialize one waiter object.
 * @param waiter Waiter object.
 * @note Call only after preventing concurrent wait and wakeup operations, and
 *       after the waiting thread has exited. The object may be initialized
 *       again.
 */
void os_thread_waiter_uninit(thread_waiter_t *waiter);

/**
 * @brief Wait for wakeup with timeout.
 * @param waiter Waiter object.
 * @param timeout_ms Timeout in milliseconds.
 * @return 0 when woken, otherwise -1.
 */
int os_thread_waiter_wait_timeout(thread_waiter_t *waiter, uint32_t timeout_ms);

/**
 * @brief Wait for wakeup until absolute end time.
 * @param waiter Waiter object.
 * @param end Absolute timeout in microseconds.
 * @return 0 when woken, otherwise -1.
 */
int os_thread_waiter_wait_until(thread_waiter_t *waiter, uint64_t end);

/**
 * @brief Wait for wakeup indefinitely.
 * @param waiter Waiter object.
 */
void os_thread_waiter_wait(thread_waiter_t *waiter);

/**
 * @brief Wake one waiting thread.
 * @param waiter Waiter object.
 */
void os_thread_waiter_wakeup(thread_waiter_t *waiter);

#ifdef __cplusplus
}
#endif

#endif /* _THREAD_WAITER_H_ */
