#include "os/os.h"

#include <errno.h>
#include <stdint.h>

#include "FreeRTOS.h"
#include "portmacro.h"
#include "task.h"

#include "csr.h"
#include "im_time.h"

extern void risc_v_vector_table(void);
extern int os_freertos_port_is_in_isr(void);
extern void vPortSetupTimerInterrupt(void);
extern void vPortSuspendTimerInterrupt(void);
extern size_t xCriticalNesting;

static volatile uint32_t s_os_preempt_disable_count;

static int os_local_interrupts_enabled(void)
{
    return ((csr_read(CSR_MSTATUS) & (uintptr_t)CSR_MSTATUS_MIE) != 0U) ? 1 : 0;
}

uint64_t timeout_to_systick_us(uint32_t timeout_ms)
{
    uint64_t now_us;
    uint64_t timeout_us;

    if ((int32_t)timeout_ms == OS_TIMEOUT_NOT_LIMIT_MS) {
        return (uint64_t)OS_TIMEOUT_NOT_LIMIT_END;
    }

    now_us = sys_time_get_us();
    timeout_us = (uint64_t)timeout_ms * 1000ULL;
    return now_us + timeout_us;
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
    taskENTER_CRITICAL();
}

void os_exit_critical(void)
{
    taskEXIT_CRITICAL();
}

int os_is_enter_critical(void)
{
    return (xCriticalNesting != 0U) ? 1 : 0;
}

int os_in_handler_mode(void)
{
    return os_freertos_port_is_in_isr();
}

void os_start_scheduler(void)
{
    uintptr_t mtvec_value;

    mtvec_value = (uintptr_t)risc_v_vector_table | 0x1U;
    csr_clear_bits(CSR_MSTATUS, CSR_MSTATUS_MIE);
    csr_write(CSR_MTVEC, mtvec_value);

    vTaskStartScheduler();
}

void os_end_scheduler(void)
{
    vTaskEndScheduler();
}

void os_suspend_scheduler_timer(void)
{
#if (configMTIME_BASE_ADDRESS != 0) && (configMTIMECMP_BASE_ADDRESS != 0)
    if (xTaskGetSchedulerState() != taskSCHEDULER_NOT_STARTED) {
        vPortSuspendTimerInterrupt();
    }
#endif
}

void os_resume_scheduler_timer(void)
{
    if (xTaskGetSchedulerState() != taskSCHEDULER_NOT_STARTED) {
        vPortSetupTimerInterrupt();
    }
}

int os_is_running(void)
{
    return (xTaskGetSchedulerState() == taskSCHEDULER_RUNNING) ? 1 : 0;
}

int os_is_runing(void)
{
    return os_is_running();
}

void os_schedule(void)
{
    if (os_in_handler_mode() != 0) {
        portYIELD_FROM_ISR(pdTRUE);
    } else {
        taskYIELD();
    }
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
    if (os_is_running() == 0) {
        return 0ULL;
    }

    return (uint64_t)ulTaskGetIdleRunTimeCounter();
}

void os_disable_preempt(void)
{
    if ((os_is_running() == 0) || (os_in_handler_mode() != 0)) {
        return;
    }

    /*
     * On a single hart, once global interrupts are already masked there is no
     * scheduler-driven preemption left to suppress. Avoid nesting
     * vTaskSuspendAll()/xTaskResumeAll() under local_irq_save() callers, as
     * that path can strand the scheduler in the suspended state.
     */
    if (os_local_interrupts_enabled() == 0) {
        return;
    }

    vTaskSuspendAll();
    s_os_preempt_disable_count++;
}

void os_enable_preempt(void)
{
    if ((os_is_running() == 0) || (os_in_handler_mode() != 0)) {
        return;
    }

    if (s_os_preempt_disable_count == 0U) {
        return;
    }

    s_os_preempt_disable_count--;
    (void)xTaskResumeAll();
}

int os_preempt_is_disabled(void)
{
    return (s_os_preempt_disable_count != 0U) ? 1 : 0;
}

int os_is_normal_task_context(void)
{
    return ((os_in_handler_mode() == 0) && (os_is_running() != 0) &&
            (os_preempt_is_disabled() == 0) &&
            (os_is_enter_critical() == 0)
             && (os_local_interrupts_enabled() != 0) ) ? 1 : 0;
}

void os_stop_other_cpu(void)
{
}

void os_start_other_cpu(void)
{
}
