#ifndef _SEMAPHORE_H_
#define _SEMAPHORE_H_

#include <time.h>

#ifndef SEM_VALUE_MAX
#define SEM_VALUE_MAX        0x7FFFU
#endif

#ifdef __cplusplus
extern "C" {
#endif

typedef unsigned int sem_t;

/**
 * @brief Initialize an unnamed POSIX semaphore.
 * @param sem Semaphore storage to initialize; it must be non-NULL.
 * @param pshared Sharing mode. Only 0 (process-local) is supported; non-zero
 *                values fail with ENOTSUP.
 * @param value Initial semaphore count. It must not exceed SEM_VALUE_MAX.
 * @return 0 on success, or -1 on failure. errno is set to EINVAL for invalid
 *         arguments or a value above SEM_VALUE_MAX, ENOTSUP for pshared != 0,
 *         or ENOMEM when semaphore resources cannot be allocated.
 * @note The semaphore must be destroyed with sem_destroy() after all users and
 *       waiters have left. This function is task-context only.
 */
int sem_init(sem_t *sem, int pshared, unsigned value);

/**
 * @brief Get the current count of an unnamed semaphore.
 * @param sem Initialized semaphore.
 * @param sval Output location for the current count; it must be non-NULL.
 * @return 0 on success, or -1 on failure with errno set to EINVAL.
 * @note The returned value is a snapshot and may change immediately. This
 *       function is task-context only and must not be called from an ISR.
 */
int sem_getvalue(sem_t *sem, int *sval);

/**
 * @brief Add one count to an unnamed semaphore.
 * @param sem Initialized semaphore.
 * @return 0 on success, or -1 on failure. errno is set to EINVAL for an
 *         invalid semaphore or EOVERFLOW when the count is SEM_VALUE_MAX.
 * @note This implementation may wake a waiting task, so it is task-context
 *       only and must not be called from an interrupt handler.
 */
int sem_post(sem_t *sem);

/**
 * @brief Wait for one semaphore count until an absolute deadline.
 * @param sem Initialized semaphore.
 * @param abstime Absolute CLOCK_REALTIME deadline. NULL means wait forever;
 *                 an expired deadline performs an immediate timeout.
 * @return 0 when a count is acquired, or -1 on failure. errno is set to
 *         EINVAL for an invalid semaphore or timespec, or ETIMEDOUT when the
 *         deadline expires.
 * @note This function may block and is task-context only; it cannot be called
 *       from an interrupt handler.
 */
int sem_timedwait(sem_t *sem, const struct timespec *abstime);

/**
 * @brief Try to acquire one semaphore count without blocking.
 * @param sem Initialized semaphore.
 * @return 0 when a count is acquired, or -1 on failure. errno is set to
 *         EINVAL for an invalid semaphore or EAGAIN when no count is available.
 * @note This function is task-context only and must not be called from an ISR.
 */
int sem_trywait(sem_t *sem);

/**
 * @brief Wait indefinitely until one semaphore count is available.
 * @param sem Initialized semaphore.
 * @return 0 when a count is acquired, or -1 on failure with errno set to
 *         EINVAL for an invalid semaphore.
 * @note This function uses sem_timedwait(sem, NULL), may block indefinitely,
 *       and is task-context only.
 */
int sem_wait(sem_t *sem);

/**
 * @brief Destroy an unnamed semaphore and release its resources.
 * @param sem Initialized semaphore with no active users or waiters.
 * @return 0 on success, or -1 on failure with errno set to EINVAL.
 * @note The semaphore storage is supplied by the caller and remains valid for
 *       reuse after this call. This function is task-context only.
 */
int sem_destroy(sem_t *sem);

#ifdef __cplusplus
}
#endif

#endif /* _SEMAPHORE_H_ */
