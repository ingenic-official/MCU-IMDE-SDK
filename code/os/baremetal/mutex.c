#include "os/os.h"
#include "im_time.h"

void os_mutex_init(struct mutex *mutex)
{
    if (mutex == NULL) {
        return;
    }

    mutex->count = 0U;
    mutex->recursive = 0U;
    mutex->re_count = 0U;
    mutex->thread = NULL;
    mutex->native_handle = NULL;
    INIT_LIST_HEAD(&mutex->wait_queue);
}

void os_mutex_init_recursive(struct mutex *mutex)
{
    os_mutex_init(mutex);
    if (mutex != NULL) {
        mutex->recursive = 1U;
    }
}

void os_mutex_uninit(struct mutex *mutex)
{
    if (mutex == NULL) {
        return;
    }

    mutex->count = 0U;
    mutex->recursive = 0U;
    mutex->re_count = 0U;
    mutex->thread = NULL;
    mutex->native_handle = NULL;
    INIT_LIST_HEAD(&mutex->wait_queue);
}

void os_mutex_lock(struct mutex *mutex)
{
    if (mutex == NULL) {
        return;
    }

    mutex->count = 1U;
    mutex->re_count++;
    mutex->thread = (void *)1;
}

void os_mutex_unlock(struct mutex *mutex)
{
    if (mutex == NULL) {
        return;
    }

    if (mutex->re_count > 0U) {
        mutex->re_count--;
    }
    if (mutex->re_count == 0U) {
        mutex->count = 0U;
        mutex->thread = NULL;
    }
}

int os_mutex_lock_timeout(struct mutex *mutex, unsigned int timeout_ms)
{
    uint32_t start_ms;

    if (mutex == NULL) {
        return -1;
    }

    start_ms = sys_time_get_ms();
    while (mutex->count != 0U) {
        if ((int32_t)timeout_ms != OS_TIMEOUT_NOT_LIMIT_MS) {
            if ((sys_time_get_ms() - start_ms) >= timeout_ms) {
                return -1;
            }
        }
    }

    os_mutex_lock(mutex);

    return 0;
}

int os_mutex_lock_until(struct mutex *mutex, uint64_t end)
{
    return os_mutex_lock_timeout(mutex, systick_us_to_timeout(end));
}

int os_mutex_try_lock(struct mutex *mutex)
{
    return (os_mutex_lock_timeout(mutex, 0U) == 0) ? 1 : 0;
}

int os_mutex_is_locked(struct mutex *mutex)
{
    if (mutex == NULL) {
        return 0;
    }
    return (mutex->count != 0U) ? 1 : 0;
}
