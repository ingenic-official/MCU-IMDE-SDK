#ifndef PORTCONTEXT_FPU_H
#define PORTCONTEXT_FPU_H

#if !defined(__ASSEMBLER__)
#include <stdint.h>
#endif

#include "csr.h"
#include "im_config.h"

#if defined(CONFIG_SAVE_FPU_CONTEXT)
#if !defined(__riscv_flen)
#error CONFIG_SAVE_FPU_CONTEXT requires FPU support in -march.
#endif

#if __riscv_flen != 32
#error CONFIG_SAVE_FPU_CONTEXT supports RV32F only.
#endif

#define FPU_MSTATUS_FS_MASK         CSR_MSTATUS_FS_MASK
#define FPU_STACK_ALIGN             16
#define FPU_REG_SIZE                4
#define FPU_REG_COUNT               32
#define FPU_HEADER_USED_SIZE        4
#define FPU_MSTATUS_OFF             0
#define FPU_REG_BASE_OFF            4
#define FPU_FCSR_OFF                (FPU_REG_BASE_OFF + FPU_REG_COUNT * FPU_REG_SIZE)
#define FPU_RAW_SIZE                (FPU_FCSR_OFF + FPU_REG_SIZE)
#define FPU_ALIGN_UP(size)          (((size) + FPU_STACK_ALIGN - 1) & ~(FPU_STACK_ALIGN - 1))
#define FPU_HEADER_SIZE             FPU_ALIGN_UP(FPU_HEADER_USED_SIZE)
#define FPU_SIZE                    FPU_ALIGN_UP(FPU_RAW_SIZE)
#define FPU_INITIAL_CONTEXT_SIZE    FPU_HEADER_SIZE
#define FPU_OFF(index)              (FPU_REG_BASE_OFF + (index) * FPU_REG_SIZE)

#if !defined(__ASSEMBLER__)
typedef struct {
    uint32_t mstatus;
} portcontext_fpu_header_t;

typedef struct {
    uint32_t mstatus;
    uint32_t f[FPU_REG_COUNT];
    uint32_t fcsr;
} portcontext_fpu_frame_t;
#endif
#else
#define FPU_SIZE 0
#define FPU_INITIAL_CONTEXT_SIZE 0
#endif

#if defined(__ASSEMBLER__)
#if defined(CONFIG_SAVE_FPU_CONTEXT)
.macro SAVE_FPU_CONTEXT base
    fsw     f0,  FPU_OFF(0)(\base)
    fsw     f1,  FPU_OFF(1)(\base)
    fsw     f2,  FPU_OFF(2)(\base)
    fsw     f3,  FPU_OFF(3)(\base)
    fsw     f4,  FPU_OFF(4)(\base)
    fsw     f5,  FPU_OFF(5)(\base)
    fsw     f6,  FPU_OFF(6)(\base)
    fsw     f7,  FPU_OFF(7)(\base)
    fsw     f8,  FPU_OFF(8)(\base)
    fsw     f9,  FPU_OFF(9)(\base)
    fsw     f10, FPU_OFF(10)(\base)
    fsw     f11, FPU_OFF(11)(\base)
    fsw     f12, FPU_OFF(12)(\base)
    fsw     f13, FPU_OFF(13)(\base)
    fsw     f14, FPU_OFF(14)(\base)
    fsw     f15, FPU_OFF(15)(\base)
    fsw     f16, FPU_OFF(16)(\base)
    fsw     f17, FPU_OFF(17)(\base)
    fsw     f18, FPU_OFF(18)(\base)
    fsw     f19, FPU_OFF(19)(\base)
    fsw     f20, FPU_OFF(20)(\base)
    fsw     f21, FPU_OFF(21)(\base)
    fsw     f22, FPU_OFF(22)(\base)
    fsw     f23, FPU_OFF(23)(\base)
    fsw     f24, FPU_OFF(24)(\base)
    fsw     f25, FPU_OFF(25)(\base)
    fsw     f26, FPU_OFF(26)(\base)
    fsw     f27, FPU_OFF(27)(\base)
    fsw     f28, FPU_OFF(28)(\base)
    fsw     f29, FPU_OFF(29)(\base)
    fsw     f30, FPU_OFF(30)(\base)
    fsw     f31, FPU_OFF(31)(\base)

    csrr    t1, fcsr
    sw      t1, FPU_FCSR_OFF(\base)
.endm

.macro RESTORE_FPU_CONTEXT base
    flw     f0,  FPU_OFF(0)(\base)
    flw     f1,  FPU_OFF(1)(\base)
    flw     f2,  FPU_OFF(2)(\base)
    flw     f3,  FPU_OFF(3)(\base)
    flw     f4,  FPU_OFF(4)(\base)
    flw     f5,  FPU_OFF(5)(\base)
    flw     f6,  FPU_OFF(6)(\base)
    flw     f7,  FPU_OFF(7)(\base)
    flw     f8,  FPU_OFF(8)(\base)
    flw     f9,  FPU_OFF(9)(\base)
    flw     f10, FPU_OFF(10)(\base)
    flw     f11, FPU_OFF(11)(\base)
    flw     f12, FPU_OFF(12)(\base)
    flw     f13, FPU_OFF(13)(\base)
    flw     f14, FPU_OFF(14)(\base)
    flw     f15, FPU_OFF(15)(\base)
    flw     f16, FPU_OFF(16)(\base)
    flw     f17, FPU_OFF(17)(\base)
    flw     f18, FPU_OFF(18)(\base)
    flw     f19, FPU_OFF(19)(\base)
    flw     f20, FPU_OFF(20)(\base)
    flw     f21, FPU_OFF(21)(\base)
    flw     f22, FPU_OFF(22)(\base)
    flw     f23, FPU_OFF(23)(\base)
    flw     f24, FPU_OFF(24)(\base)
    flw     f25, FPU_OFF(25)(\base)
    flw     f26, FPU_OFF(26)(\base)
    flw     f27, FPU_OFF(27)(\base)
    flw     f28, FPU_OFF(28)(\base)
    flw     f29, FPU_OFF(29)(\base)
    flw     f30, FPU_OFF(30)(\base)
    flw     f31, FPU_OFF(31)(\base)

    lw      t1, FPU_FCSR_OFF(\base)
    csrw    fcsr, t1
.endm

.macro PORTCONTEXT_SAVE_FPU
    csrr    t1, mstatus
    li      t2, FPU_MSTATUS_FS_MASK
    and     t2, t1, t2
    beqz    t2, 1f

    li      t0, -FPU_SIZE
    add     sp, sp, t0
    sw      t1, FPU_MSTATUS_OFF(sp)
    SAVE_FPU_CONTEXT sp
    j       2f

1:
    addi    sp, sp, -FPU_HEADER_SIZE
    sw      t1, FPU_MSTATUS_OFF(sp)
2:
.endm

.macro PORTCONTEXT_RESTORE_FPU
    lw      t1, FPU_MSTATUS_OFF(sp)
    li      t2, FPU_MSTATUS_FS_MASK
    and     t2, t1, t2
    beqz    t2, 1f

    csrr    t0, mstatus
    or      t0, t0, t2
    csrw    mstatus, t0

    RESTORE_FPU_CONTEXT sp
    li      t0, FPU_SIZE
    add     sp, sp, t0
    j       2f

1:
    addi    sp, sp, FPU_HEADER_SIZE
2:
.endm

#endif
#endif

#endif /* PORTCONTEXT_FPU_H */
