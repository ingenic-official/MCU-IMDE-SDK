/*
 * PM V1 CPU context save/restore for low-power resume.
 */

#include "portcontext_aie.h"
#include "portcontext_fpu.h"

.set OFF_RA,        0
.set OFF_SP,        4
.set OFF_GP,        8
.set OFF_TP,        12
.set OFF_T0,        16
.set OFF_T1,        20
.set OFF_T2,        24
.set OFF_S0,        28
.set OFF_S1,        32
.set OFF_A0,        36
.set OFF_A1,        40
.set OFF_A2,        44
.set OFF_A3,        48
.set OFF_A4,        52
.set OFF_A5,        56
.set OFF_A6,        60
.set OFF_A7,        64
.set OFF_S2,        68
.set OFF_S3,        72
.set OFF_S4,        76
.set OFF_S5,        80
.set OFF_S6,        84
.set OFF_S7,        88
.set OFF_S8,        92
.set OFF_S9,        96
.set OFF_S10,       100
.set OFF_S11,       104
.set OFF_T3,        108
.set OFF_T4,        112
.set OFF_T5,        116
.set OFF_T6,        120
.set OFF_MSTATUS,   124
.set OFF_MEPC,      128
.set OFF_MCAUSE,    132
.set OFF_MTVEC,     136
.set OFF_MIE,       140
.set OFF_SATP,      144
.set OFF_MAGIC,     148
.set OFF_FPU,       160
.set OFF_AIE,       OFF_FPU + FPU_SIZE
.set CTX_SIZE,      OFF_AIE + AIE_SIZE

.set SAVE_MAGIC,    0x52455443  /* 'RETC' */

.section .pm_ctx.v1_cpu, "aw", @nobits
.balign 16
.global pm_v1_ctx
pm_v1_ctx:
    .space CTX_SIZE

.section .text
.option push
.option norvc

.global pm_v1_ctx_save
.type pm_v1_ctx_save, @function
pm_v1_ctx_save:
    addi    sp, sp, -8
    sw      t0, 0(sp)
    sw      t1, 4(sp)

    la      t0, pm_v1_ctx
    sw      x1,  OFF_RA(t0)
    addi    t1, sp, 8
    sw      t1, OFF_SP(t0)
    sw      x3,  OFF_GP(t0)
    sw      x4,  OFF_TP(t0)

    lw      t1, 0(sp)
    sw      t1, OFF_T0(t0)
    lw      t1, 4(sp)
    sw      t1, OFF_T1(t0)
    addi    sp, sp, 8

    sw      x7,  OFF_T2(t0)
    sw      x8,  OFF_S0(t0)
    sw      x9,  OFF_S1(t0)
    sw      x10, OFF_A0(t0)
    sw      x11, OFF_A1(t0)
    sw      x12, OFF_A2(t0)
    sw      x13, OFF_A3(t0)
    sw      x14, OFF_A4(t0)
    sw      x15, OFF_A5(t0)
    sw      x16, OFF_A6(t0)
    sw      x17, OFF_A7(t0)
    sw      x18, OFF_S2(t0)
    sw      x19, OFF_S3(t0)
    sw      x20, OFF_S4(t0)
    sw      x21, OFF_S5(t0)
    sw      x22, OFF_S6(t0)
    sw      x23, OFF_S7(t0)
    sw      x24, OFF_S8(t0)
    sw      x25, OFF_S9(t0)
    sw      x26, OFF_S10(t0)
    sw      x27, OFF_S11(t0)
    sw      x28, OFF_T3(t0)
    sw      x29, OFF_T4(t0)
    sw      x30, OFF_T5(t0)
    sw      x31, OFF_T6(t0)

    csrr    t1, mstatus
    sw      t1, OFF_MSTATUS(t0)
    csrr    t1, mepc
    sw      t1, OFF_MEPC(t0)
    csrr    t1, mcause
    sw      t1, OFF_MCAUSE(t0)
    csrr    t1, mtvec
    sw      t1, OFF_MTVEC(t0)
    csrr    t1, mie
    sw      t1, OFF_MIE(t0)
    csrr    t1, satp
    sw      t1, OFF_SATP(t0)

    li      t1, SAVE_MAGIC
    sw      t1, OFF_MAGIC(t0)

#if defined(CONFIG_SAVE_FPU_CONTEXT)
    lw      t1, OFF_MSTATUS(t0)
    li      t2, FPU_MSTATUS_FS_MASK
    and     t1, t1, t2
    beqz    t1, 1f
    li      t1, OFF_FPU
    add     s0, t0, t1
    lw      t1, OFF_MSTATUS(t0)
    sw      t1, FPU_MSTATUS_OFF(s0)
    SAVE_FPU_CONTEXT s0
1:
#endif
#if defined(CONFIG_SAVE_AIE_CONTEXT)
    lw      t1, OFF_MSTATUS(t0)
    li      t2, AIE_MSTATUS_XS_MASK
    and     t1, t1, t2
    beqz    t1, 1f
    li      t1, OFF_AIE
    add     s0, t0, t1
    lw      t1, OFF_MSTATUS(t0)
    sw      t1, AIE_MSTATUS_OFF(s0)
    SAVE_AIE_CONTEXT s0
1:
#endif
    /* Optional context macros use s0 as their buffer pointer. Restore the
     * callee-saved register before returning to the caller. */
    .option push
    .option norelax
    lla     t0, pm_v1_ctx
    .option pop
    lw      s0, OFF_S0(t0)
    ret
.size pm_v1_ctx_save, . - pm_v1_ctx_save

.global pm_v1_ctx_restore
.type pm_v1_ctx_restore, @function
pm_v1_ctx_restore:
    .option push
    .option norelax
    lla     t0, pm_v1_ctx
    .option pop
    lw      t1, OFF_MAGIC(t0)
    li      t2, SAVE_MAGIC
    bne     t1, t2, 1f

#if defined(CONFIG_SAVE_FPU_CONTEXT)
    lw      t1, OFF_MSTATUS(t0)
    li      t2, FPU_MSTATUS_FS_MASK
    and     t1, t1, t2
    beqz    t1, 2f
    csrr    t2, mstatus
    or      t2, t2, t1
    csrw    mstatus, t2
    li      t1, OFF_FPU
    add     s0, t0, t1
    RESTORE_FPU_CONTEXT s0
2:
#endif
#if defined(CONFIG_SAVE_AIE_CONTEXT)
    .option push
    .option norelax
    lla     t0, pm_v1_ctx
    .option pop
    lw      t1, OFF_MSTATUS(t0)
    li      t2, AIE_MSTATUS_XS_MASK
    and     t1, t1, t2
    beqz    t1, 2f
    csrr    t2, mstatus
    or      t2, t2, t1
    csrw    mstatus, t2
    li      t1, OFF_AIE
    add     s0, t0, t1
    RESTORE_AIE_CONTEXT s0
2:
#endif
    .option push
    .option norelax
    lla     t0, pm_v1_ctx
    .option pop

    lw      x1,  OFF_RA(t0)
    lw      x3,  OFF_GP(t0)
    lw      x4,  OFF_TP(t0)

    /* Keep all temporary state on the current V1 stack.  The saved
     * application stack must not be touched until every temporary load is
     * complete. */
    addi    sp, sp, -16
    lw      t1, OFF_T0(t0)
    sw      t1, 0(sp)
    lw      t1, OFF_T1(t0)
    sw      t1, 4(sp)
    lw      t1, OFF_T2(t0)
    sw      t1, 8(sp)
    lw      t1, OFF_SP(t0)
    sw      t1, 12(sp)

    lw      x7,  OFF_T2(t0)
    lw      x8,  OFF_S0(t0)
    lw      x9,  OFF_S1(t0)
    lw      x10, OFF_A0(t0)
    lw      x11, OFF_A1(t0)
    lw      x12, OFF_A2(t0)
    lw      x13, OFF_A3(t0)
    lw      x14, OFF_A4(t0)
    lw      x15, OFF_A5(t0)
    lw      x16, OFF_A6(t0)
    lw      x17, OFF_A7(t0)
    lw      x18, OFF_S2(t0)
    lw      x19, OFF_S3(t0)
    lw      x20, OFF_S4(t0)
    lw      x21, OFF_S5(t0)
    lw      x22, OFF_S6(t0)
    lw      x23, OFF_S7(t0)
    lw      x24, OFF_S8(t0)
    lw      x25, OFF_S9(t0)
    lw      x26, OFF_S10(t0)
    lw      x27, OFF_S11(t0)
    lw      x28, OFF_T3(t0)
    lw      x29, OFF_T4(t0)
    lw      x30, OFF_T5(t0)
    lw      x31, OFF_T6(t0)

    lw      t2, OFF_MEPC(t0)
    csrw    mepc, t2
    lw      t2, OFF_MCAUSE(t0)
    csrw    mcause, t2
    lw      t2, OFF_MTVEC(t0)
    csrw    mtvec, t2
    lw      t2, OFF_MIE(t0)
    csrw    mie, t2
    lw      t2, OFF_SATP(t0)
    csrw    satp, t2
    sfence.vma
    lw      t2, OFF_MSTATUS(t0)
    csrw    mstatus, t2

    /* Restore the temporary registers from the old frame first. The final
     * load changes sp only after every scratch-frame access is complete. */
    lw      t0, 0(sp)
    lw      t1, 4(sp)
    lw      t2, 8(sp)
    lw      sp, 12(sp)
    ret

1:
    wfi
    j       1b
.size pm_v1_ctx_restore, . - pm_v1_ctx_restore

.option pop
