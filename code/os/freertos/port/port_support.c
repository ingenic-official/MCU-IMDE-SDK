#include <inttypes.h>
#include <stddef.h>
#include <stdint.h>

#include "FreeRTOS.h"
#include "task.h"

#include "csr.h"
#include "im_log.h"

extern uint64_t ullNextTime;
extern const size_t uxTimerIncrementsForOneTick;
extern volatile uint64_t *pullMachineTimerCompareRegister;

void freertos_assert_failed(const char *file, uint32_t line)
{
    IM_LOGE("FreeRTOS assert failed: %s:%" PRIu32, file, line);
    csr_clear_bits(CSR_MSTATUS, CSR_MSTATUS_MIE);
    for (;;) {
        __asm__ volatile("wfi" ::: "memory");
    }
}

void freertos_risc_v_update_mtimer_compare(void)
{
    volatile uint32_t *compare;
    uint32_t next_low;
    uint32_t next_high;

    compare = (volatile uint32_t *)pullMachineTimerCompareRegister;
    next_low = (uint32_t)ullNextTime;
    next_high = (uint32_t)(ullNextTime >> 32);

    compare[0] = UINT32_MAX;
    compare[1] = next_high;
    compare[0] = next_low;

    ullNextTime += (uint64_t)uxTimerIncrementsForOneTick;
}

void freertos_task_return_handler(void)
{
    /*
     * FreeRTOS tasks should not return. If a task returns, try to delete the
     * current task first; if that unexpectedly returns, stop in a safe idle loop.
     */
    vTaskDelete(NULL);
    csr_clear_bits(CSR_MSTATUS, CSR_MSTATUS_MIE);
    for (;;) {
        __asm__ volatile("wfi" ::: "memory");
    }
}
