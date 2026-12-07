#ifndef _OS_SEMAPHORE_H_
#define _OS_SEMAPHORE_H_

#include <os/os_def.h>

/**
 * @file semaphore.h
 * @brief OS semaphore API.
 */

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Counting semaphore object.
 */
typedef struct semaphore {
    /** Current software-visible count. */
    volatile int value;
    /** Wait queue reserved for backend use. */
    wait_queue_t wait_queue;
    /** Native backend object handle. */
    void *native_handle;
    /** Maximum count limit used by backend. */
    unsigned int max_count;
} semaphore_t;

#define __SEMAPHORE_INITIALIZER(semname, init_value) \
    {                                                 \
        .value = (int)(init_value),                   \
        .wait_queue = LIST_HEAD_INIT(semname.wait_queue), \
        .native_handle = NULL,                        \
        .max_count = 0U,                              \
    }

#define DEFINE_SEMAPHORE(semname, init_value) \
    semaphore_t semname = __SEMAPHORE_INITIALIZER(semname, init_value)

/**
 * @brief Initialize one counting semaphore.
 * @param sem Semaphore object.
 * @param value Initial count value.
 * @return 0 on success, otherwise -1.
 */
int os_semaphore_init(semaphore_t *sem, unsigned int value);

/**
 * @brief Deinitialize a semaphore and release backend resources.
 * @param sem Initialized semaphore object, or NULL for no operation.
 * @note All users and waiters must have left before this call. The object
 *       storage is not freed and can be initialized again.
 */
void os_semaphore_uninit(semaphore_t *sem);

/**
 * @brief Wait one semaphore token with timeout.
 * @param sem Semaphore object.
 * @param timeout_ms Timeout in milliseconds.
 * @return 0 on success, otherwise -1.
 */
int os_semaphore_wait_timeout(semaphore_t *sem, unsigned int timeout_ms);

/**
 * @brief Wait one semaphore token until absolute end time.
 * @param sem Semaphore object.
 * @param end Absolute timeout in microseconds.
 * @return 0 on success, otherwise -1.
 */
int os_semaphore_wait_until(semaphore_t *sem, uint64_t end);

/**
 * @brief Try to wait one semaphore token immediately.
 * @param sem Semaphore object.
 * @return 0 on success, otherwise -1.
 */
int os_semaphore_try_wait(semaphore_t *sem);

/**
 * @brief Wait one semaphore token indefinitely.
 * @param sem Semaphore object.
 */
void os_semaphore_wait(semaphore_t *sem);

/**
 * @brief Post one semaphore token.
 * @param sem Semaphore object.
 */
void os_semaphore_post(semaphore_t *sem);

/**
 * @brief Get current semaphore count.
 * @param sem Semaphore object.
 * @return Current semaphore count.
 */
unsigned int os_semaphore_get_value(semaphore_t *sem);

#ifdef __cplusplus
}
#endif

#endif /* _OS_SEMAPHORE_H_ */
