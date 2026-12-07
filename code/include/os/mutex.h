#ifndef __OS_MUTEX_H__
#define __OS_MUTEX_H__

#include <os/os_def.h>

/**
 * @file mutex.h
 * @brief OS mutex API.
 */

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Mutex object.
 */
struct mutex {
    /** Lock state flag. */
    volatile unsigned int count;
    /** Recursive mutex flag. */
    unsigned int recursive;
    /** Recursive lock depth. */
    unsigned int re_count;
    /** Current owner thread handle. */
    void *thread;
    /** Wait queue reserved for backend use. */
    wait_queue_t wait_queue;
    /** Native backend object handle. */
    void *native_handle;
};

typedef struct mutex mutex_t;

#define __MUTEX_INITIALIZER(mutexname)      \
    {                                       \
        .count = 0,                         \
        .recursive = 0,                     \
        .re_count = 0,                      \
        .thread = NULL,                     \
        .wait_queue = LIST_HEAD_INIT(mutexname.wait_queue), \
        .native_handle = NULL,              \
    }

#define DEFINE_MUTEX(mutexname) \
    struct mutex mutexname = __MUTEX_INITIALIZER(mutexname)

#define __MUTEX_RECURSIVE_INITIALIZER(mutexname) \
    {                                            \
        .count = 0,                              \
        .recursive = 1,                          \
        .re_count = 0,                           \
        .thread = NULL,                          \
        .wait_queue = LIST_HEAD_INIT(mutexname.wait_queue), \
        .native_handle = NULL,                   \
    }

#define DEFINE_MUTEX_RECURSIVE(mutexname) \
    struct mutex mutexname = __MUTEX_RECURSIVE_INITIALIZER(mutexname)

/**
 * @brief Initialize one normal mutex.
 * @param mutex Mutex object.
 */
void os_mutex_init(struct mutex *mutex);

/**
 * @brief Initialize one recursive mutex.
 * @param mutex Mutex object.
 */
void os_mutex_init_recursive(struct mutex *mutex);

/**
 * @brief Uninitialize one mutex.
 * @param mutex Mutex object.
 * @note The caller must ensure the mutex is not locked and no thread is
 *       waiting on it before calling this function.
 */
void os_mutex_uninit(struct mutex *mutex);

/**
 * @brief Lock one mutex with infinite timeout.
 * @param mutex Mutex object.
 */
void os_mutex_lock(struct mutex *mutex);

/**
 * @brief Unlock one mutex.
 * @param mutex Mutex object.
 */
void os_mutex_unlock(struct mutex *mutex);

/**
 * @brief Lock one mutex with timeout.
 * @param mutex Mutex object.
 * @param timeout_ms Timeout in milliseconds.
 * @return 0 on success, otherwise -1.
 */
int os_mutex_lock_timeout(struct mutex *mutex, unsigned int timeout_ms);

/**
 * @brief Lock one mutex until absolute end time.
 * @param mutex Mutex object.
 * @param end Absolute timeout in microseconds.
 * @return 0 on success, otherwise -1.
 */
int os_mutex_lock_until(struct mutex *mutex, uint64_t end);

/**
 * @brief Try to lock one mutex immediately.
 * @param mutex Mutex object.
 * @return 1 on success, 0 on failure.
 */
int os_mutex_try_lock(struct mutex *mutex);

/**
 * @brief Check whether one mutex is locked.
 * @param mutex Mutex object.
 * @return 1 when locked, otherwise 0.
 */
int os_mutex_is_locked(struct mutex *mutex);

#ifdef __cplusplus
}
#endif

#endif /* __OS_MUTEX_H__ */
