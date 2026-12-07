#include "FreeRTOS.h"
#include "task.h"

#include "lds_symbol.h"
#include "csr.h"
#include "hal_plic.h"
#include "im_irq.h"

#define FREERTOS_V0_MSOFT_PRIORITY    HAL_PLIC_PRIORITY_1
#define FREERTOS_V0_MTIMER_PRIORITY   HAL_PLIC_PRIORITY_2
/*
 * MINTCTRL bit fields: ACC_MODE=1, TAIL_CHAIN=1, MIE=1, MSP=1.
 *
 * TAIL_CHAIN is enabled; the ACC ISR protocol makes the hardware handshake
 * safe. Every vector entry re-arms it and the scheduler wrapper clears it only
 * when the ISR commits a real context switch (see
 * exception_entry_freertos_acc.S), so the handshake can never be replayed onto
 * a task-stack frame that software has already popped. The wrapper also stays
 * on the interrupt stack from entry to exit and never samples CSR_MSP on the
 * way out.
 */
#define FREERTOS_V0_MINTCTRL_VALUE    0xFU

/*
 * Called only from xPortStartScheduler(). The scheduler start path disables
 * global MIE before entering FreeRTOS, so enabling local IRQ delivery here
 * cannot dispatch an interrupt before optional ACC setup completes.
 */
BaseType_t freertos_risc_v_v0_irq_init(void)
{
    error_code_t ret;

#if defined(CONFIG_IRQ_ACC_MODE)
    ret = hal_plic_set_irq_priority(PLIC,
                                    (uint32_t)IRQ_V_MSOFT,
                                    FREERTOS_V0_MSOFT_PRIORITY);
    if (ret != IM_OK) {
        return pdFAIL;
    }

    ret = hal_plic_set_irq_priority(PLIC,
                                    (uint32_t)IRQ_V_MTIMER,
                                    FREERTOS_V0_MTIMER_PRIORITY);
    if (ret != IM_OK) {
        return pdFAIL;
    }
#endif

    ret = im_cpu_irq_enable_msoft();
    if (ret != IM_OK) {
        return pdFAIL;
    }

    ret = im_cpu_irq_enable_mtimer();
    if (ret != IM_OK) {
        (void)im_cpu_irq_disable_msoft();
        return pdFAIL;
    }

#if defined(CONFIG_IRQ_ACC_MODE)
    csr_write(CSR_MSP, (uintptr_t)&_irq_stack_end);
    csr_write(CSR_PSP, (uintptr_t)&_user_stack_end);
    csr_write(CSR_MINTCTRL, FREERTOS_V0_MINTCTRL_VALUE);
#endif
    return pdPASS;
}
