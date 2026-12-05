#include "os/os.h"

#include "im_time.h"

thread_ptr_t os_thread_create(const char *thread_name,
                           unsigned int stack_depth,
                           thread_func_t thread_func,
                           void *data)
{
    (void)thread_name;
    (void)stack_depth;
    (void)thread_func;
    (void)data;
    return NULL;
}

void os_thread_delete(thread_ptr_t thread)
{
    (void)thread;
}

void os_thread_set_retval(thread_ptr_t thread, void *retval)
{
    (void)thread;
    (void)retval;
}

int os_thread_join(thread_ptr_t thread, void **retval)
{
    (void)thread;
    (void)retval;
    return -1;
}

int os_thread_detach(thread_ptr_t thread)
{
    (void)thread;
    return -1;
}

void os_thread_set_priority(thread_ptr_t thread, os_priority_id priority)
{
    (void)thread;
    (void)priority;
}

os_priority_id os_thread_get_priority(thread_ptr_t thread)
{
    (void)thread;
    return OS_priority_err;
}

void os_thread_suspend(thread_ptr_t thread)
{
    (void)thread;
}

const char *os_thread_get_name(thread_ptr_t thread)
{
    (void)thread;
    return NULL;
}

void os_thread_resume(thread_ptr_t thread)
{
    (void)thread;
}

void os_thread_yield(void)
{
}

os_thread_state_id os_thread_get_state(thread_ptr_t thread)
{
    (void)thread;
    return OS_thread_err;
}

thread_ptr_t os_thread_get_current(void)
{
    return NULL;
}

int os_thread_is_suspend(thread_ptr_t thread)
{
    (void)thread;
    return 0;
}

int os_thread_is_ready(thread_ptr_t thread)
{
    (void)thread;
    return 0;
}

int os_thread_is_deleted(thread_ptr_t thread)
{
    (void)thread;
    return 1;
}

void os_thread_wait(void)
{
    for (;;) {
    }
}

int os_thread_wait_timeout(uint32_t ms)
{
    if ((int32_t)ms != OS_TIMEOUT_NOT_LIMIT_MS) {
        sys_time_delay_ms(ms);
    }
    return -1;
}

int os_thread_wait_until(uint64_t end)
{
    return os_thread_wait_timeout(systick_us_to_timeout(end));
}

void os_thread_wakeup(thread_ptr_t thread)
{
    (void)thread;
}

unsigned sleep(unsigned int sec)
{
    os_msleep(sec * 1000U);
    return 0U;
}

void os_msleep(unsigned int msec)
{
    sys_time_delay_ms(msec);
}

void msleep(unsigned int msec)
{
    os_msleep(msec);
}

int usleep(useconds_t usec)
{
    sys_time_delay_us((uint32_t)usec);
    return 0;
}

void *os_thread_get_user_data(thread_ptr_t thread)
{
    (void)thread;
    return NULL;
}

void os_thread_set_user_data(thread_ptr_t thread, void *user_data)
{
    (void)thread;
    (void)user_data;
}

struct console_device *os_thread_get_console(thread_ptr_t thread)
{
    (void)thread;
    return NULL;
}

void os_thread_set_console(thread_ptr_t thread, struct console_device *console)
{
    (void)thread;
    (void)console;
}

uint64_t os_thread_get_totalruntime(thread_ptr_t thread)
{
    (void)thread;
    return 0ULL;
}
