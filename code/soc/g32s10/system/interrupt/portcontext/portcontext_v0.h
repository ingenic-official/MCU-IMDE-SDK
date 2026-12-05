#ifndef PORTCONTEXT_V0_H
#define PORTCONTEXT_V0_H

#include "portcontext_common.h"
#if defined(CONFIG_OS_BACKEND_FREERTOS)
#include "portcontext_freertos.h"
#endif

#define PORTCONTEXT_INITIAL_EXTENSION_SIZE 0

#if defined(__ASSEMBLER__)
#if defined(CONFIG_OS_BACKEND_FREERTOS) && defined(CONFIG_IRQ_ACC_MODE)
/*
 * ACC scheduler context: sp stays on the interrupt stack for the whole handler
 * and the task-stack frame is addressed through a0 = CSR_PSP. The layout
 * written below is identical to the sp-based path: the hardware caller/acc
 * frame sits above PSP, software commits [critical nesting] + [frame prefix +
 * callee context] right below it.
 */
.macro PORTCONTEXT_SAVE_FREERTOS_ACC_SCHED_CONTEXT
    addi    a0, a0, -FRAME_PREFIX_SIZE
    PORTCONTEXT_STORE_CALLEE_CONTEXT a0, CALLEE_CONTEXT_OFFSET
    PORTCONTEXT_OS_SAVE_CONTEXT a0
.endm

.macro PORTCONTEXT_RESTORE_FREERTOS_ACC_SCHED_CONTEXT
    PORTCONTEXT_OS_LOAD_SP a0
    PORTCONTEXT_OS_RESTORE_STATE a0
    PORTCONTEXT_LOAD_CALLEE_CONTEXT a0, CALLEE_CONTEXT_OFFSET
    addi    a0, a0, FRAME_PREFIX_SIZE
.endm
#endif

.macro PORTCONTEXT_SAVE_EXCEPTION_CONTEXT
    PORTCONTEXT_SAVE_FULL_CONTEXT
    mv      a0, sp                  /* a0 keeps the core frame base for the exception C handler. */
.endm

.macro PORTCONTEXT_SAVE_INTERRUPT_CONTEXT
    PORTCONTEXT_SAVE_CALLER_CONTEXT
.endm

.macro PORTCONTEXT_RESTORE_INTERRUPT_CONTEXT
    PORTCONTEXT_RESTORE_CALLER_CONTEXT
    mret
.endm

.macro PORTCONTEXT_RESTORE_EXCEPTION_CONTEXT
    PORTCONTEXT_RESTORE_FULL_CONTEXT
    mret
.endm

#if defined(CONFIG_OS_BACKEND_FREERTOS)
.macro PORTCONTEXT_SAVE_ASYNC_SCHED_CONTEXT
    PORTCONTEXT_SAVE_FULL_CONTEXT
    PORTCONTEXT_OS_SAVE_CONTEXT sp
.endm

.macro PORTCONTEXT_SAVE_ECALL_SCHED_CONTEXT
    PORTCONTEXT_SAVE_FREERTOS_YIELD_CONTEXT
    PORTCONTEXT_OS_SAVE_CONTEXT sp
.endm

.macro PORTCONTEXT_RESTORE_SCHED_CONTEXT
    PORTCONTEXT_OS_LOAD_SP sp
    PORTCONTEXT_OS_RESTORE_STATE sp
    PORTCONTEXT_RESTORE_FULL_CONTEXT
    mret
.endm
#endif
#endif

#endif /* PORTCONTEXT_V0_H */
