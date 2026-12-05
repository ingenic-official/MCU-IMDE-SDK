#ifndef PORTCONTEXT_AIE_H
#define PORTCONTEXT_AIE_H

#if !defined(__ASSEMBLER__)
#include <stddef.h>
#include <stdint.h>
#endif

#include "csr.h"
#include "im_config.h"

#if defined(CONFIG_SAVE_AIE_CONTEXT)
#if !defined(__riscv_xingenicaie) && !defined(__RISCV_FEATURE_AIE_BITS)
#error CONFIG_SAVE_AIE_CONTEXT requires AIE support in -march.
#endif

#if !defined(CONFIG_AIE_VECTOR_BITS)
#error CONFIG_SAVE_AIE_CONTEXT requires CONFIG_AIE_VECTOR_BITS.
#endif

#if defined(__RISCV_FEATURE_AIE_BITS) && \
    (__RISCV_FEATURE_AIE_BITS != CONFIG_AIE_VECTOR_BITS)
#error CONFIG_AIE_VECTOR_BITS does not match compiler AIE vector bits.
#endif

#define AIE_VLEN_BITS               CONFIG_AIE_VECTOR_BITS

#if (AIE_VLEN_BITS <= 0) || ((AIE_VLEN_BITS % 64) != 0)
#error AIE vector bits must be a positive multiple of 64.
#endif

#define AIE_MSTATUS_XS_MASK         CSR_MSTATUS_XS_MASK
#define AIE_STACK_ALIGN             16
#define AIE_HEADER_USED_SIZE        4
#define AIE_MSTATUS_OFF             0
#define AIE_REG_BASE_OFF            4
#define AIE_PR_BITS                 (AIE_VLEN_BITS / 8)
#define AIE_VR_LEN                  (AIE_VLEN_BITS / 8)
#define AIE_PR_LEN                  (AIE_PR_BITS / 8)
#define AIE_VCSR_LEN                4

#define AIE_VR_COUNT                32
#define AIE_PR_COUNT                4
#define AIE_VCSR_COUNT              1

#define AIE_VR_BASE_OFF             AIE_REG_BASE_OFF
#define AIE_PR_BASE_OFF             (AIE_VR_BASE_OFF + AIE_VR_COUNT * AIE_VR_LEN)

#define AIE_VR_REG_OFF(index)       ((index) * AIE_VR_LEN)
#define AIE_PR_REG_OFF(index)       ((index) * AIE_PR_LEN)

#define AIE_VR_FRAME_OFF(index)     (AIE_VR_BASE_OFF + AIE_VR_REG_OFF(index))
#define AIE_PR_FRAME_OFF(index)     (AIE_PR_BASE_OFF + AIE_PR_REG_OFF(index))
#define AIE_VCSR_OFF                (AIE_PR_BASE_OFF + AIE_PR_COUNT * AIE_PR_LEN)

#define AIE_RAW_SIZE                (AIE_VCSR_OFF + AIE_VCSR_COUNT * AIE_VCSR_LEN)
#define AIE_ALIGN_UP(size)          (((size) + AIE_STACK_ALIGN - 1) & ~(AIE_STACK_ALIGN - 1))
#define AIE_HEADER_SIZE             AIE_ALIGN_UP(AIE_HEADER_USED_SIZE)
#define AIE_SIZE                    AIE_ALIGN_UP(AIE_RAW_SIZE)
#define AIE_INITIAL_CONTEXT_SIZE    AIE_HEADER_SIZE

#if !defined(__ASSEMBLER__)
typedef struct {
    uint32_t mstatus;
} portcontext_aie_header_t;

typedef struct {
    uint32_t mstatus;
    uint8_t vp[AIE_VR_COUNT][AIE_VR_LEN];
    uint8_t pr[AIE_PR_COUNT][AIE_PR_LEN];
    uint32_t vcsr;
} portcontext_aie_frame_t;
#endif
#else
#define AIE_SIZE 0
#define AIE_INITIAL_CONTEXT_SIZE 0
#endif

#if defined(__ASSEMBLER__)
#if defined(CONFIG_SAVE_AIE_CONTEXT)
.macro SAVE_AIE_CONTEXT base
    li      t1, AIE_VCSR_OFF
    add     t2, \base, t1
    csrr    t1, CSR_VCSR
    sw      t1, 0(t2)

    li      t1, AIE_VR_BASE_OFF
    add     t0, \base, t1
    aie.savw vp0,  AIE_VR_REG_OFF(0)(t0), pr0
    aie.savw vp1,  AIE_VR_REG_OFF(1)(t0), pr0
    aie.savw vp2,  AIE_VR_REG_OFF(2)(t0), pr0
    aie.savw vp3,  AIE_VR_REG_OFF(3)(t0), pr0
    aie.savw vp4,  AIE_VR_REG_OFF(4)(t0), pr0
    aie.savw vp5,  AIE_VR_REG_OFF(5)(t0), pr0
    aie.savw vp6,  AIE_VR_REG_OFF(6)(t0), pr0
    aie.savw vp7,  AIE_VR_REG_OFF(7)(t0), pr0

    li      t1, AIE_VR_FRAME_OFF(8)
    add     t0, \base, t1
    aie.savw vp8,  AIE_VR_REG_OFF(0)(t0), pr0
    aie.savw vp9,  AIE_VR_REG_OFF(1)(t0), pr0
    aie.savw vp10, AIE_VR_REG_OFF(2)(t0), pr0
    aie.savw vp11, AIE_VR_REG_OFF(3)(t0), pr0
    aie.savw vp12, AIE_VR_REG_OFF(4)(t0), pr0
    aie.savw vp13, AIE_VR_REG_OFF(5)(t0), pr0
    aie.savw vp14, AIE_VR_REG_OFF(6)(t0), pr0
    aie.savw vp15, AIE_VR_REG_OFF(7)(t0), pr0

    li      t1, AIE_VR_FRAME_OFF(16)
    add     t0, \base, t1
    aie.savw vp16, AIE_VR_REG_OFF(0)(t0), pr0
    aie.savw vp17, AIE_VR_REG_OFF(1)(t0), pr0
    aie.savw vp18, AIE_VR_REG_OFF(2)(t0), pr0
    aie.savw vp19, AIE_VR_REG_OFF(3)(t0), pr0
    aie.savw vp20, AIE_VR_REG_OFF(4)(t0), pr0
    aie.savw vp21, AIE_VR_REG_OFF(5)(t0), pr0
    aie.savw vp22, AIE_VR_REG_OFF(6)(t0), pr0
    aie.savw vp23, AIE_VR_REG_OFF(7)(t0), pr0

    li      t1, AIE_VR_FRAME_OFF(24)
    add     t0, \base, t1
    aie.savw vp24, AIE_VR_REG_OFF(0)(t0), pr0
    aie.savw vp25, AIE_VR_REG_OFF(1)(t0), pr0
    aie.savw vp26, AIE_VR_REG_OFF(2)(t0), pr0
    aie.savw vp27, AIE_VR_REG_OFF(3)(t0), pr0
    aie.savw vp28, AIE_VR_REG_OFF(4)(t0), pr0
    aie.savw vp29, AIE_VR_REG_OFF(5)(t0), pr0
    aie.savw vp30, AIE_VR_REG_OFF(6)(t0), pr0
    aie.savw vp31, AIE_VR_REG_OFF(7)(t0), pr0

    li      t1, AIE_PR_BASE_OFF
    add     t0, \base, t1
    aie.psd pr1, AIE_PR_REG_OFF(1)(t0)
    aie.psd pr2, AIE_PR_REG_OFF(2)(t0)
    aie.psd pr3, AIE_PR_REG_OFF(3)(t0)
.endm

.macro RESTORE_AIE_CONTEXT base
    li      t1, AIE_PR_BASE_OFF
    add     t0, \base, t1
    aie.pld pr1, AIE_PR_REG_OFF(1)(t0)
    aie.pld pr2, AIE_PR_REG_OFF(2)(t0)
    aie.pld pr3, AIE_PR_REG_OFF(3)(t0)

    li      t1, AIE_VR_BASE_OFF
    add     t0, \base, t1
    aie.lavw vp0,  AIE_VR_REG_OFF(0)(t0), pr0
    aie.lavw vp1,  AIE_VR_REG_OFF(1)(t0), pr0
    aie.lavw vp2,  AIE_VR_REG_OFF(2)(t0), pr0
    aie.lavw vp3,  AIE_VR_REG_OFF(3)(t0), pr0
    aie.lavw vp4,  AIE_VR_REG_OFF(4)(t0), pr0
    aie.lavw vp5,  AIE_VR_REG_OFF(5)(t0), pr0
    aie.lavw vp6,  AIE_VR_REG_OFF(6)(t0), pr0
    aie.lavw vp7,  AIE_VR_REG_OFF(7)(t0), pr0

    li      t1, AIE_VR_FRAME_OFF(8)
    add     t0, \base, t1
    aie.lavw vp8,  AIE_VR_REG_OFF(0)(t0), pr0
    aie.lavw vp9,  AIE_VR_REG_OFF(1)(t0), pr0
    aie.lavw vp10, AIE_VR_REG_OFF(2)(t0), pr0
    aie.lavw vp11, AIE_VR_REG_OFF(3)(t0), pr0
    aie.lavw vp12, AIE_VR_REG_OFF(4)(t0), pr0
    aie.lavw vp13, AIE_VR_REG_OFF(5)(t0), pr0
    aie.lavw vp14, AIE_VR_REG_OFF(6)(t0), pr0
    aie.lavw vp15, AIE_VR_REG_OFF(7)(t0), pr0

    li      t1, AIE_VR_FRAME_OFF(16)
    add     t0, \base, t1
    aie.lavw vp16, AIE_VR_REG_OFF(0)(t0), pr0
    aie.lavw vp17, AIE_VR_REG_OFF(1)(t0), pr0
    aie.lavw vp18, AIE_VR_REG_OFF(2)(t0), pr0
    aie.lavw vp19, AIE_VR_REG_OFF(3)(t0), pr0
    aie.lavw vp20, AIE_VR_REG_OFF(4)(t0), pr0
    aie.lavw vp21, AIE_VR_REG_OFF(5)(t0), pr0
    aie.lavw vp22, AIE_VR_REG_OFF(6)(t0), pr0
    aie.lavw vp23, AIE_VR_REG_OFF(7)(t0), pr0

    li      t1, AIE_VR_FRAME_OFF(24)
    add     t0, \base, t1
    aie.lavw vp24, AIE_VR_REG_OFF(0)(t0), pr0
    aie.lavw vp25, AIE_VR_REG_OFF(1)(t0), pr0
    aie.lavw vp26, AIE_VR_REG_OFF(2)(t0), pr0
    aie.lavw vp27, AIE_VR_REG_OFF(3)(t0), pr0
    aie.lavw vp28, AIE_VR_REG_OFF(4)(t0), pr0
    aie.lavw vp29, AIE_VR_REG_OFF(5)(t0), pr0
    aie.lavw vp30, AIE_VR_REG_OFF(6)(t0), pr0
    aie.lavw vp31, AIE_VR_REG_OFF(7)(t0), pr0

    li      t1, AIE_VCSR_OFF
    add     t2, \base, t1
    lw      t1, 0(t2)
    csrw    CSR_VCSR, t1
.endm

.macro PORTCONTEXT_SAVE_AIE
    csrr    t1, mstatus
    li      t2, AIE_MSTATUS_XS_MASK
    and     t2, t1, t2
    beqz    t2, 1f

    li      t0, -AIE_SIZE
    add     sp, sp, t0
    sw      t1, AIE_MSTATUS_OFF(sp)
    SAVE_AIE_CONTEXT sp
    j       2f

1:
    addi    sp, sp, -AIE_HEADER_SIZE
    sw      t1, AIE_MSTATUS_OFF(sp)
2:
.endm

.macro PORTCONTEXT_RESTORE_AIE
    lw      t1, AIE_MSTATUS_OFF(sp)
    li      t2, AIE_MSTATUS_XS_MASK
    and     t2, t1, t2
    beqz    t2, 1f

    csrr    t0, mstatus
    or      t0, t0, t2
    csrw    mstatus, t0

    RESTORE_AIE_CONTEXT sp
    li      t0, AIE_SIZE
    add     sp, sp, t0
    j       2f

1:
    addi    sp, sp, AIE_HEADER_SIZE
2:
.endm

#endif
#endif

#endif /* PORTCONTEXT_AIE_H */
