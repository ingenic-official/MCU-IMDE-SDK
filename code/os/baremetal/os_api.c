#include "os/os.h"

#include <errno.h>

#include "csr.h"
#include "im_time.h"

static volatile uintptr_t s_os_critical_saved_mie;
static volatile uint32_t s_os_critical_nesting;
static volatile uint32_t s_os_preempt_disable_count;

uint64_t timeout_to_systick_us(uint32_t timeout_ms)
{
    if ((int32_t)timeout_ms == OS_TIMEOUT_NOT_LIMIT_MS) {
        return (uint64_t)OS_TIMEOUT_NOT_LIMIT_END;
    }

    return sys_time_get_us() + ((uint64_t)timeout_ms * 1000ULL);
}

uint32_t systick_us_to_timeout(uint64_t end)
{
    uint64_t now_us;
    uint64_t delta_us;
    uint64_t timeout_ms;

    if ((int64_t)end == OS_TIMEOUT_NOT_LIMIT_END) {
        return (uint32_t)OS_TIMEOUT_NOT_LIMIT_MS;
    }

    now_us = sys_time_get_us();
    if (end <= now_us) {
        return 0U;
    }

    delta_us = end - now_us;
    timeout_ms = (delta_us + 999ULL) / 1000ULL;
    if (timeout_ms > UINT32_MAX) {
        return UINT32_MAX;
    }
    return (uint32_t)timeout_ms;
}

void os_enter_critical(void)
{
    if (s_os_critical_nesting == 0U) {
        s_os_critical_saved_mie = csr_load_clear_bits(CSR_MSTATUS, CSR_MSTATUS_MIE);
    } else {
        csr_clear_bits(CSR_MSTATUS, CSR_MSTATUS_MIE);
    }
    s_os_critical_nesting++;
}

void os_exit_critical(void)
{
    if (s_os_critical_nesting == 0U) {
        return;
    }

    s_os_critical_nesting--;
    if (s_os_critical_nesting == 0U) {
        csr_restore_bits(CSR_MSTATUS, CSR_MSTATUS_MIE, s_os_critical_saved_mie);
    }
}

int os_is_enter_critical(void)
{
    return (s_os_critical_nesting != 0U) ? 1 : 0;
}

int os_in_handler_mode(void)
{
    return 0;
}

void os_start_scheduler(void)
{
}

void os_end_scheduler(void)
{
}

void os_suspend_scheduler_timer(void)
{
}

void os_resume_scheduler_timer(void)
{
}

int os_is_running(void)
{
    return 0;
}

int os_is_runing(void)
{
    return os_is_running();
}

void os_schedule(void)
{
}

void os_set_errno(int error)
{
    errno = error;
}

int os_get_errno(void)
{
    return errno;
}

uint64_t os_get_total_idle_time(void)
{
    return 0ULL;
}

void os_disable_preempt(void)
{
    s_os_preempt_disable_count++;
}

void os_enable_preempt(void)
{
    if (s_os_preempt_disable_count > 0U) {
        s_os_preempt_disable_count--;
    }
}

int os_preempt_is_disabled(void)
{
    return (s_os_preempt_disable_count != 0U) ? 1 : 0;
}

int os_is_normal_task_context(void)
{
    return 0;
}

void os_stop_other_cpu(void)
{
}

void os_start_other_cpu(void)
{
}
