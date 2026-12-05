#include "os/os.h"
#include "im_time.h"

int os_critical_thread_cond_wait_timeout(critical_thread_cond_t *cond,
                                      uint32_t timeout_ms)
{
    if (cond == NULL) {
        return -1;
    }

    os_exit_critical();

    if ((int32_t)timeout_ms != THREAD_COND_TIMEOUT_NO_LIMIT_MS) {
        sys_time_delay_ms(timeout_ms);
    }

    os_enter_critical();

    return -1;
}

int os_critical_thread_cond_wait_until(critical_thread_cond_t *cond, uint64_t end)
{
    return os_critical_thread_cond_wait_timeout(cond, systick_us_to_timeout(end));
}

void os_critical_thread_cond_init(critical_thread_cond_t *cond)
{
    if (cond == NULL) {
        return;
    }

    cond->native_handle = NULL;
    cond->waiter_count = 0U;
    INIT_LIST_HEAD(&cond->wait_queue);
}

void os_critical_thread_cond_uninit(critical_thread_cond_t *cond)
{
    if (cond != NULL) {
        cond->native_handle = NULL;
        cond->waiter_count = 0U;
    }
}

void os_critical_thread_cond_wait(critical_thread_cond_t *cond)
{
    (void)os_critical_thread_cond_wait_timeout(
        cond, (uint32_t)THREAD_COND_TIMEOUT_NO_LIMIT_MS);
}

void os_critical_thread_cond_signal(critical_thread_cond_t *cond)
{
    (void)cond;
}

void os_critical_thread_cond_broadcast(critical_thread_cond_t *cond)
{
    (void)cond;
}
