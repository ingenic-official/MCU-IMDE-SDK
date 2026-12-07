#include "csr.h"
#include "im_config.h"
#include "im_irq.h"
#include "im_log.h"
#if !defined(CONFIG_G32S10_V0_RUN_IN_SRAM_ONLY)
#include "stacktrace.h"
#endif

#include "portcontext.h"

static void risc_v_exception_fatal(const char *reason,
                                   const portcontext_frame_t *context_frame)
{
#if !defined(CONFIG_G32S10_V0_RUN_IN_SRAM_ONLY)
    IM_LOGE("%s mcause=0x%08x mepc=0x%08x mtval=0x%08x",
            reason,
            (unsigned int)context_frame->caller.mcause,
            (unsigned int)context_frame->caller.mepc,
            (unsigned int)context_frame->debug.mtval);

    stacktrace_dump_context((uintptr_t)context_frame->debug.original_sp,
                            (uintptr_t)context_frame->caller.mepc,
                            (uintptr_t)context_frame->caller.ra);
#else
    /*
     * SRAM-only V0 cannot afford the newlib formatting and stacktrace
     * dependencies. Preserve the trap state in registers only; a fatal
     * exception stops the V0 image with interrupts disabled.
     */
    (void)reason;
    (void)context_frame;
#endif

    csr_clear_bits(CSR_MSTATUS, CSR_MSTATUS_MIE);
    for (;;) {
        __asm__ volatile("wfi" ::: "memory");
    }
}

/**
 * @brief Handle bare-metal synchronous exceptions.
 * @param context_frame Saved trap context frame.
 * @note Called from trap context. The handler must not block.
 */
void risc_v_exception_handle_irq(const portcontext_frame_t *context_frame)
{
    uint32_t exception_code;

    exception_code = context_frame->caller.mcause & (uint32_t)CSR_MCAUSE_CODE_MASK;

    switch (exception_code) {
    case CSR_MCAUSE_EXCEPTION_INSTRUCTION_ADDRESS_MISALIGNED:
        risc_v_exception_fatal("Instruction address misaligned exception",
                               context_frame);
        break;
    case CSR_MCAUSE_EXCEPTION_INSTRUCTION_ACCESS_FAULT:
        risc_v_exception_fatal("Instruction access fault exception",
                               context_frame);
        break;
    case CSR_MCAUSE_EXCEPTION_ILLEGAL_INSTRUCTION:
        risc_v_exception_fatal("Illegal instruction exception",
                               context_frame);
        break;
    case CSR_MCAUSE_EXCEPTION_BREAKPOINT:
        risc_v_exception_fatal("Breakpoint exception",
                               context_frame);
        break;
    case CSR_MCAUSE_EXCEPTION_LOAD_ADDRESS_MISALIGNED:
        risc_v_exception_fatal("Load address misaligned exception",
                               context_frame);
        break;
    case CSR_MCAUSE_EXCEPTION_LOAD_ACCESS_FAULT:
        risc_v_exception_fatal("Load access fault exception",
                               context_frame);
        break;
    case CSR_MCAUSE_EXCEPTION_STORE_ADDRESS_MISALIGNED:
        risc_v_exception_fatal("Store address misaligned exception",
                               context_frame);
        break;
    case CSR_MCAUSE_EXCEPTION_STORE_ACCESS_FAULT:
        risc_v_exception_fatal("Store access fault exception",
                               context_frame);
        break;
    case CSR_MCAUSE_EXCEPTION_ECALL_FROM_M_MODE:
        risc_v_exception_fatal("Machine ECALL exception",
                               context_frame);
        break;
    default:
        risc_v_exception_fatal("Unhandled exception",
                               context_frame);
        break;
    }
}

/**
 * @brief Handle bare-metal generic machine interrupt entry.
 * @note Called from trap context. The handler must not block.
 */
void risc_v_interrupt_handle_irq(void)
{
    IM_LOGE("Unexpected machine interrupt");
}

/**
 * @brief Dispatch bare-metal machine software interrupts.
 * @note Called from trap context. The registered handler must not block.
 */
void risc_v_msoft_handle_irq(void)
{
    (void)sys_irq_dispatch(IRQ_V_MSOFT);
}

/**
 * @brief Dispatch bare-metal machine timer interrupts.
 * @note Called from trap context. The registered handler must not block.
 */
void risc_v_mtimer_handle_irq(void)
{
    (void)sys_irq_dispatch(IRQ_V_MTIMER);
}

/**
 * @brief Dispatch bare-metal machine external interrupts through PLIC.
 * @note Called from trap context. PLIC dispatch re-enables global interrupts
 *       while running a claimed IRQ handler to support priority-based nesting.
 */
void risc_v_mexternal_handle_irq(void)
{
    (void)sys_irq_plic_dispatch();
}

#if defined(CONFIG_BUILD_CORE_V0)
/**
 * @brief Dispatch bare-metal host notification interrupts.
 * @note Called from trap context. The registered handler must not block.
 */
void risc_v_from_host_handle_irq(void)
{
    (void)sys_irq_dispatch(IRQ_V_HOST_NOTIFY);
}
#endif
