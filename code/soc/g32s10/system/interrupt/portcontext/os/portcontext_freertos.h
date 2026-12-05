#ifndef PORTCONTEXT_FREERTOS_H
#define PORTCONTEXT_FREERTOS_H

#define PORTCONTEXT_FREERTOS_CONTEXT_SIZE              4
#define PORTCONTEXT_FREERTOS_CRITICAL_NESTING_OFFSET   0

#if !defined(__ASSEMBLER__)
#include <stdint.h>

typedef struct {
    uint32_t critical_nesting;
} portcontext_freertos_frame_t;
#endif

#if defined(__ASSEMBLER__)
.extern pxCurrentTCB
.extern xCriticalNesting
.extern pxCriticalNesting
.extern g_freertos_risc_v_isr_nesting

#if !defined(CONFIG_IRQ_ACC_MODE)
.extern g_irq_stack_saved_sp
#endif

.macro PORTCONTEXT_ISR_ENTER
    la      t0, g_freertos_risc_v_isr_nesting
    lw      t1, 0(t0)
#if !defined(CONFIG_IRQ_ACC_MODE)
    bnez    t1, 1f
    la      t2, g_irq_stack_saved_sp
    sw      sp, 0(t2)
    la      sp, _irq_stack_end
    csrci   mie, 8
1:
#endif
    addi    t1, t1, 1
    sw      t1, 0(t0)
.endm

.macro PORTCONTEXT_ISR_EXIT restore_sp=1
    la      t0, g_freertos_risc_v_isr_nesting
    lw      t1, 0(t0)
    addi    t1, t1, -1
    sw      t1, 0(t0)
#if !defined(CONFIG_IRQ_ACC_MODE)
    bnez    t1, 1f
.if \restore_sp
    la      t2, g_irq_stack_saved_sp
    lw      sp, 0(t2)
.endif
    csrsi   mie, 8
1:
#endif
.endm

.macro PORTCONTEXT_SAVE_FREERTOS_YIELD_CONTEXT
    PORTCONTEXT_SAVE_FULL_CONTEXT
    lw      t0, MEPC_OFFSET(sp)
    addi    t0, t0, 4
    sw      t0, MEPC_OFFSET(sp)
.endm

/*
 * OS context is used by synchronous ECALL yield and the non-reentrant msoft
 * scheduler path. Ordinary interrupts only pend msoft and never switch tasks
 * directly.
 *
 * \areg is the frame-base register: sp on the software stack-switch paths,
 * a0 (= CSR_PSP) on the V0 ACC scheduler path, which keeps sp on the
 * interrupt stack and commits the task-stack frame through a0. The committed
 * layout is identical either way:
 *   \areg + 0 : critical nesting
 */
.macro PORTCONTEXT_OS_SAVE_CONTEXT areg
    addi    \areg, \areg, -PORTCONTEXT_FREERTOS_CONTEXT_SIZE

    lw      t0, xCriticalNesting
    sw      t0, PORTCONTEXT_FREERTOS_CRITICAL_NESTING_OFFSET(\areg)

    lw      t0, pxCurrentTCB
    sw      \areg, 0(t0)
.endm

.macro PORTCONTEXT_OS_LOAD_SP areg
    lw      t0, pxCurrentTCB
    lw      \areg, 0(t0)
.endm

.macro PORTCONTEXT_OS_RESTORE_STATE areg
    lw      t0, PORTCONTEXT_FREERTOS_CRITICAL_NESTING_OFFSET(\areg)
    lw      t1, pxCriticalNesting
    sw      t0, 0(t1)
    addi    \areg, \areg, PORTCONTEXT_FREERTOS_CONTEXT_SIZE
.endm
#endif

#endif /* PORTCONTEXT_FREERTOS_H */
