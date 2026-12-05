#include "csr.h"
#include "portcontext.h"

#define MSTATUS_MPP_M (3UL << 11)
#define FREERTOS_INITIAL_MSTATUS \
    (MSTATUS_MPP_M | CSR_MSTATUS_MPIE)

#define FREERTOS_INITIAL_CONTEXT_PREFIX_SIZE \
    (PORTCONTEXT_FREERTOS_CONTEXT_SIZE + PORTCONTEXT_INITIAL_EXTENSION_SIZE)
#define FREERTOS_INITIAL_CONTEXT_SIZE \
    (FREERTOS_INITIAL_CONTEXT_PREFIX_SIZE + PORTCONTEXT_CONTEXT_SIZE)

.extern pxCurrentTCB
.extern xTaskReturnAddress

.section .text.freertos_start, "ax", @progbits
.align 2

.global pxPortInitialiseStack
pxPortInitialiseStack:
    mv      t3, a0
    li      t0, -FREERTOS_INITIAL_CONTEXT_SIZE
    add     a0, a0, t0

    mv      t4, a0
1:
    sw      x0, 0(t4)
    addi    t4, t4, 4
    bltu    t4, t3, 1b

    li      t0, FREERTOS_INITIAL_CONTEXT_PREFIX_SIZE
    add     t1, a0, t0

    li      t2, FREERTOS_INITIAL_MSTATUS
#if defined(CONFIG_SAVE_FPU_CONTEXT)
    li      t0, CSR_MSTATUS_FS_CLEAN
    or      t2, t2, t0
#endif
#if defined(CONFIG_SAVE_AIE_CONTEXT)
    li      t0, CSR_MSTATUS_XS_CLEAN
    or      t2, t2, t0
#endif
    sw      t2, MSTATUS_OFFSET(t1)
    sw      a1, MEPC_OFFSET(t1)

    lw      t2, xTaskReturnAddress
    sw      t2, RA_OFFSET(t1)
    sw      a2, A0_OFFSET(t1)
    ret

.global xPortStartFirstTask
xPortStartFirstTask:
    lw      sp, pxCurrentTCB
    lw      sp, 0(sp)

    PORTCONTEXT_OS_RESTORE_STATE sp
#if defined(CONFIG_SAVE_AIE_CONTEXT)
    PORTCONTEXT_RESTORE_AIE
#endif
#if defined(CONFIG_SAVE_FPU_CONTEXT)
    PORTCONTEXT_RESTORE_FPU
#endif
    PORTCONTEXT_RESTORE_FULL_CONTEXT
#if defined(CONFIG_IRQ_ACC_MODE)
    csrw    CSR_PSP, sp
#endif
    mret

.section .note.GNU-stack, "", @progbits
