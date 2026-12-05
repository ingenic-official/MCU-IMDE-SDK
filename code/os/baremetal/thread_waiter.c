#include "os/os.h"
#include "im_time.h"

void os_thread_waiter_init(thread_waiter_t *waiter)
{
    if (waiter == NULL) {
        return;
    }

    waiter->thread = NULL;
    waiter->is_pending = 0;
    waiter->native_handle = NULL;
}

void os_thread_waiter_uninit(thread_waiter_t *waiter)
{
    if (waiter != NULL) {
        waiter->thread = NULL;
        waiter->is_pending = 0;
        waiter->native_handle = NULL;
    }
}

int os_thread_waiter_wait_timeout(thread_waiter_t *waiter, uint32_t timeout_ms)
{
    if (waiter == NULL) {
        return -1;
    }

    if (waiter->is_pending != 0) {
        waiter->is_pending = 0;
        return 0;
    }

    if ((int32_t)timeout_ms != OS_TIMEOUT_NOT_LIMIT_MS) {
        sys_time_delay_ms(timeout_ms);
    }

    return -1;
}

int os_thread_waiter_wait_until(thread_waiter_t *waiter, uint64_t end)
{
    return os_thread_waiter_wait_timeout(waiter, systick_us_to_timeout(end));
}

void os_thread_waiter_wait(thread_waiter_t *waiter)
{
    (void)os_thread_waiter_wait_timeout(waiter, (uint32_t)OS_TIMEOUT_NOT_LIMIT_MS);
}

void os_thread_waiter_wakeup(thread_waiter_t *waiter)
{
    if (waiter == NULL) {
        return;
    }

    waiter->is_pending = 1;
}
