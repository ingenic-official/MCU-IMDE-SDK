#include <stdint.h>
#include <stdlib.h>
#include <sys/lock.h>

#include "os/mutex.h"

DEFINE_MUTEX_RECURSIVE(__lock___sinit_recursive_mutex);
DEFINE_MUTEX_RECURSIVE(__lock___sfp_recursive_mutex);
DEFINE_MUTEX_RECURSIVE(__lock___atexit_recursive_mutex);
DEFINE_MUTEX_RECURSIVE(__lock___at_quick_exit_mutex);
DEFINE_MUTEX_RECURSIVE(__lock___malloc_recursive_mutex);
DEFINE_MUTEX_RECURSIVE(__lock___env_recursive_mutex);
DEFINE_MUTEX_RECURSIVE(__lock___tz_mutex);
DEFINE_MUTEX_RECURSIVE(__lock___dd_hash_mutex);
DEFINE_MUTEX_RECURSIVE(__lock___arc4random_mutex);

static struct mutex *newlib_lock_to_mutex(_LOCK_T lock)
{
    return (struct mutex *)(uintptr_t)lock;
}

void __retarget_lock_init(_LOCK_T *lock)
{
    struct mutex *mutex;

    if (lock == NULL) {
        return;
    }

    mutex = malloc(sizeof(*mutex));
    if (mutex == NULL) {
        *lock = (_LOCK_T)0;
        return;
    }

    os_mutex_init(mutex);
    *lock = (_LOCK_T)(uintptr_t)mutex;
}

void __retarget_lock_init_recursive(_LOCK_T *lock)
{
    struct mutex *mutex;

    if (lock == NULL) {
        return;
    }

    mutex = malloc(sizeof(*mutex));
    if (mutex == NULL) {
        *lock = (_LOCK_T)0;
        return;
    }

    os_mutex_init_recursive(mutex);
    *lock = (_LOCK_T)(uintptr_t)mutex;
}

void __retarget_lock_close(_LOCK_T lock)
{
    struct mutex *mutex;

    mutex = newlib_lock_to_mutex(lock);
    if ((mutex != NULL) && (os_mutex_is_locked(mutex) == 0)) {
        os_mutex_uninit(mutex);
        free(mutex);
    }
}

void __retarget_lock_close_recursive(_LOCK_T lock)
{
    __retarget_lock_close(lock);
}

void __retarget_lock_acquire(_LOCK_T lock)
{
    struct mutex *mutex;

    mutex = newlib_lock_to_mutex(lock);
    if (mutex != NULL) {
        os_mutex_lock(mutex);
    }
}

void __retarget_lock_acquire_recursive(_LOCK_T lock)
{
    __retarget_lock_acquire(lock);
}

int __retarget_lock_try_acquire(_LOCK_T lock)
{
    struct mutex *mutex;

    mutex = newlib_lock_to_mutex(lock);
    return (mutex != NULL) ? os_mutex_try_lock(mutex) : 0;
}

int __retarget_lock_try_acquire_recursive(_LOCK_T lock)
{
    return __retarget_lock_try_acquire(lock);
}

void __retarget_lock_release(_LOCK_T lock)
{
    struct mutex *mutex;

    mutex = newlib_lock_to_mutex(lock);
    if (mutex != NULL) {
        os_mutex_unlock(mutex);
    }
}

void __retarget_lock_release_recursive(_LOCK_T lock)
{
    __retarget_lock_release(lock);
}
