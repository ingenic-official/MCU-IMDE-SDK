#include <stddef.h>
#include <stdint.h>

#include "FreeRTOS.h"
#include "task.h"

#include "clint.h"
#include "csr.h"
#include "im_irq.h"
#include "im_log.h"
#include "stacktrace.h"

#include "portcontext.h"

extern void freertos_risc_v_update_mtimer_compare(void);

static void freertos_risc_v_exception_fatal(
    const char *reason,
    const portcontext_frame_t *context_frame)
{
    IM_LOGE("%s mcause=0x%08x mepc=0x%08x mtval=0x%08x",
            reason,
            (unsigned int)context_frame->caller.mcause,
            (unsigned int)context_frame->caller.mepc,
            (unsigned int)context_frame->debug.mtval);

    stacktrace_dump_context((uintptr_t)context_frame->debug.original_sp,
                            (uintptr_t)context_frame->caller.mepc,
                            (uintptr_t)context_frame->caller.ra);

    csr_clear_bits(CSR_MSTATUS, CSR_MSTATUS_MIE);
    for (;;) {
        __asm__ volatile("wfi" ::: "memory");
    }
}

static inline uintptr_t freertos_risc_v_get_hart_id(void)
{
    uintptr_t hart_id;

    __asm__ volatile("csrr %0, mhartid" : "=r"(hart_id));
    return hart_id;
}

volatile uint32_t g_freertos_risc_v_isr_nesting;

#if !defined(CONFIG_IRQ_ACC_MODE)
/*
 * Non-ACC interrupt path: task SP parked by PORTCONTEXT_ISR_ENTER on the
 * outermost entry (nesting count 0 -> 1, in trap context with mstatus.MIE
 * already cleared by hardware) and read back by PORTCONTEXT_ISR_EXIT only
 * when the count returns to 0. Nested entries (count > 0) and task context
 * must never access it, otherwise a stale SP would be restored and corrupt
 * the stack pointer. Shared with the asm macros in portcontext_freertos.h,
 * hence external linkage; no other initialization beyond that first write.
 */
volatile uintptr_t g_irq_stack_saved_sp;
#endif

int os_freertos_port_is_in_isr(void)
{
    return (g_freertos_risc_v_isr_nesting != 0U) ? 1 : 0;
}

static inline void freertos_risc_v_set_msip(void)
{
    *(volatile uint32_t *)(CLINT_BASE + CLINT_MSIP_OFFSET(
                               freertos_risc_v_get_hart_id())) = 1U;
}

static inline void freertos_risc_v_clear_msip(void)
{
    *(volatile uint32_t *)(CLINT_BASE + CLINT_MSIP_OFFSET(
                               freertos_risc_v_get_hart_id())) = 0U;
}

static inline uint32_t freertos_risc_v_disable_msoft(void)
{
    uint32_t mie;

    __asm__ volatile("csrrc %0, mie, %1"
                     : "=r"(mie)
                     : "r"((uint32_t)CSR_MIE_MSIE)
                     : "memory");
    return mie & (uint32_t)CSR_MIE_MSIE;
}

static inline void freertos_risc_v_restore_msoft(uint32_t saved)
{
    if (saved != 0U) {
        csr_set_bits(CSR_MIE, (uintptr_t)CSR_MIE_MSIE);
    } else {
        csr_clear_bits(CSR_MIE, (uintptr_t)CSR_MIE_MSIE);
    }
}

/**
 * @brief Handle FreeRTOS synchronous exceptions.
 * @param context_frame Saved trap context frame.
 * @note Called from trap context. The handler must not block.
 */
void freertos_risc_v_exception_handle_irq(
    const portcontext_frame_t *context_frame)
{
    uint32_t exception_code;

    exception_code = context_frame->caller.mcause & (uint32_t)CSR_MCAUSE_CODE_MASK;

    switch (exception_code) {
    case CSR_MCAUSE_EXCEPTION_INSTRUCTION_ADDRESS_MISALIGNED:
        freertos_risc_v_exception_fatal("Instruction address misaligned exception",
                                        context_frame);
        break;
    case CSR_MCAUSE_EXCEPTION_INSTRUCTION_ACCESS_FAULT:
        freertos_risc_v_exception_fatal("Instruction access fault exception",
                                        context_frame);
        break;
    case CSR_MCAUSE_EXCEPTION_ILLEGAL_INSTRUCTION:
        freertos_risc_v_exception_fatal("Illegal instruction exception",
                                        context_frame);
        break;
    case CSR_MCAUSE_EXCEPTION_BREAKPOINT:
        freertos_risc_v_exception_fatal("Breakpoint exception",
                                        context_frame);
        break;
    case CSR_MCAUSE_EXCEPTION_LOAD_ADDRESS_MISALIGNED:
        freertos_risc_v_exception_fatal("Load address misaligned exception",
                                        context_frame);
        break;
    case CSR_MCAUSE_EXCEPTION_LOAD_ACCESS_FAULT:
        freertos_risc_v_exception_fatal("Load access fault exception",
                                        context_frame);
        break;
    case CSR_MCAUSE_EXCEPTION_STORE_ADDRESS_MISALIGNED:
        freertos_risc_v_exception_fatal("Store address misaligned exception",
                                        context_frame);
        break;
    case CSR_MCAUSE_EXCEPTION_STORE_ACCESS_FAULT:
        freertos_risc_v_exception_fatal("Store access fault exception",
                                        context_frame);
        break;
    default:
        freertos_risc_v_exception_fatal("Unhandled exception",
                                        context_frame);
        break;
    }
}

/**
 * @brief Handle FreeRTOS generic machine interrupt entry.
 * @note Called from trap context. The handler must not block.
 */
void freertos_risc_v_interrupt_handle_irq(void)
{
    IM_LOGE("Unexpected machine interrupt");
}

/**
 * @brief Run the pending FreeRTOS scheduler switch.
 * @note Called from machine software interrupt context. This path must not be
 *       re-entered.
 */
void freertos_risc_v_msoft_handle_irq(void)
{
    freertos_risc_v_clear_msip();
    vTaskSwitchContext();
}

/**
 * @brief Handle the FreeRTOS machine timer tick.
 * @note Called from machine timer interrupt context. A required task switch is
 *       pended through MSIP.
 */
void freertos_risc_v_mtimer_handle_irq(void)
{
    freertos_risc_v_update_mtimer_compare();

    if (xTaskIncrementTick() != pdFALSE) {
        freertos_risc_v_set_msip();
    }
}

/**
 * @brief Dispatch FreeRTOS external interrupts through PLIC.
 * @note Called from machine external interrupt context. Machine software
 *       interrupts are masked while nested external IRQs are dispatched.
 */
void freertos_risc_v_mexternal_handle_irq(void)
{
    uint32_t saved_msoft;

    saved_msoft = freertos_risc_v_disable_msoft();
    (void)sys_irq_plic_dispatch();
    freertos_risc_v_restore_msoft(saved_msoft);
}

#if defined(CONFIG_BUILD_CORE_V0)
/**
 * @brief Dispatch FreeRTOS host notification interrupts.
 * @note Called from trap context. The registered handler must not block.
 */
void freertos_risc_v_from_host_handle_irq(void)
{
    (void)sys_irq_dispatch(IRQ_V_HOST_NOTIFY);
}
#endif
