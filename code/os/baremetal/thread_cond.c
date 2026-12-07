#include "os/os.h"
#include "im_time.h"

int os_thread_cond_wait_timeout(thread_cond_t *cond,
                             struct mutex *mutex,
                             uint32_t timeout_ms)
{
    if ((cond == NULL) || (mutex == NULL)) {
        return -1;
    }

    cond->mutex = mutex;

    os_mutex_unlock(mutex);

    if ((int32_t)timeout_ms != THREAD_COND_TIMEOUT_NO_LIMIT_MS) {
        sys_time_delay_ms(timeout_ms);
    }

    os_mutex_lock(mutex);

    return -1;
}

int os_thread_cond_wait_until(thread_cond_t *cond, struct mutex *mutex, uint64_t end)
{
    return os_thread_cond_wait_timeout(cond, mutex, systick_us_to_timeout(end));
}

void os_thread_cond_wait(thread_cond_t *cond, struct mutex *mutex)
{
    (void)os_thread_cond_wait_timeout(cond,
                                   mutex,
                                   (uint32_t)THREAD_COND_TIMEOUT_NO_LIMIT_MS);
}

void os_thread_cond_signal(thread_cond_t *cond)
{
    (void)cond;
}

void os_thread_cond_broadcast(thread_cond_t *cond)
{
    (void)cond;
}

void os_thread_cond_init(thread_cond_t *cond)
{
    if (cond == NULL) {
        return;
    }

    cond->mutex = NULL;
    cond->native_handle = NULL;
    cond->waiter_count = 0U;
    INIT_LIST_HEAD(&cond->wait_queue);
}

void os_thread_cond_uninit(thread_cond_t *cond)
{
    if (cond != NULL) {
        cond->mutex = NULL;
        cond->native_handle = NULL;
        cond->waiter_count = 0U;
    }
}
