#include "portcontext.h"
#include "csr.h"

.extern freertos_risc_v_msoft_handle_irq
.extern freertos_risc_v_mtimer_handle_irq

#define IRQ_NUM(name, value) .equ name, value
#include "irq_table.def"
#undef IRQ_NUM

.macro FREERTOS_ACC_SCHED_WRAPPER wrapper, handler
.global \wrapper
.type \wrapper, @function
\wrapper\():
    li      t0, CSR_MINTCTRL_TAIL_CHAIN
    csrs    CSR_MINTCTRL, t0        /* Re-arm the tail-chain handshake for this entry. */
    li      t0, CSR_MSTATUS_MIE
    csrc    mstatus, t0
    /*
     * The handler runs on the interrupt stack from entry to exit. CSR_PSP is
     * only used as the base register (a0) for the task-stack frame and is
     * handed back to the hardware on the way out; sp itself never switches
     * between the two stacks here.
     */
    csrr    a0, CSR_PSP
    PORTCONTEXT_SAVE_FREERTOS_ACC_SCHED_CONTEXT

    addi    sp, sp, -16
    sw      ra, 0(sp)               /* Preserve EXC_RETURN across the C call. */
    PORTCONTEXT_ISR_ENTER
    call    \handler
    PORTCONTEXT_ISR_EXIT
    lw      ra, 0(sp)
    addi    sp, sp, 16

    PORTCONTEXT_RESTORE_FREERTOS_ACC_SCHED_CONTEXT
    csrr    t0, CSR_PSP
    beq     t0, a0, 1f              /* Same task: keep the tail-chain handshake armed. */
    li      t0, CSR_MINTCTRL_TAIL_CHAIN
    csrc    CSR_MINTCTRL, t0        /* Task switch committed: return without tail-chaining. */
1:
    csrw    CSR_PSP, a0             /* Hand the resume PSP back to the hardware. */
    ret
.size \wrapper, . - \wrapper
.endm

#ifdef APP_libmcu_sram_text_section
    .section .sram_text_exception, "ax", @progbits
    .section .sram_text_exception.freertos_acc_irq_wrappers, "ax", @progbits
#else
    .section .text.freertos_acc_irq_wrappers, "ax", @progbits
    .align 2
#endif
FREERTOS_ACC_SCHED_WRAPPER IRQ_V_MSOFT_wrapper, IRQ_V_MSOFT_handler

.global IRQ_V_MSOFT_handler
IRQ_V_MSOFT_handler:
    tail    freertos_risc_v_msoft_handle_irq

.global IRQ_V_MTIMER_handler
IRQ_V_MTIMER_handler:
    li      t0, CSR_MINTCTRL_TAIL_CHAIN
    csrs    CSR_MINTCTRL, t0        /* Re-arm the tail-chain handshake for this entry. */
    addi    sp, sp, -16
    sw      ra, 0(sp)
    PORTCONTEXT_ISR_ENTER
    call    freertos_risc_v_mtimer_handle_irq
    PORTCONTEXT_ISR_EXIT
    lw      ra, 0(sp)
    addi    sp, sp, 16
    ret

.section .note.GNU-stack, "", @progbits
