#ifndef PORTCONTEXT_COMMON_H
#define PORTCONTEXT_COMMON_H

#if __riscv_xlen != 32
#error G32S10 interrupt context port supports RV32 only.
#endif

#define PORTCONTEXT_CALLER_FRAME_SIZE          76
#define PORTCONTEXT_ACC_CONTEXT_SIZE           4
#define PORTCONTEXT_CALLER_CONTEXT_SIZE        80
#define PORTCONTEXT_CALLEE_CONTEXT_SIZE        48
#define PORTCONTEXT_DEBUG_CONTEXT_SIZE         16
#define PORTCONTEXT_CONTEXT_SIZE               144

#define DEBUG_CONTEXT_OFFSET                   0
#define CALLEE_CONTEXT_OFFSET                  16
#define CALLER_CONTEXT_OFFSET                  64
#define ACC_CONTEXT_OFFSET                     140
#define FRAME_PREFIX_SIZE                      (PORTCONTEXT_DEBUG_CONTEXT_SIZE + PORTCONTEXT_CALLEE_CONTEXT_SIZE)

#define CALLER_RA_OFFSET                       0
#define CALLER_T0_OFFSET                       4
#define CALLER_T1_OFFSET                       8
#define CALLER_T2_OFFSET                       12
#define CALLER_A0_OFFSET                       16
#define CALLER_A1_OFFSET                       20
#define CALLER_A2_OFFSET                       24
#define CALLER_A3_OFFSET                       28
#define CALLER_A4_OFFSET                       32
#define CALLER_A5_OFFSET                       36
#define CALLER_A6_OFFSET                       40
#define CALLER_A7_OFFSET                       44
#define CALLER_T3_OFFSET                       48
#define CALLER_T4_OFFSET                       52
#define CALLER_T5_OFFSET                       56
#define CALLER_T6_OFFSET                       60
#define CALLER_MSTATUS_OFFSET                  64
#define CALLER_MEPC_OFFSET                     68
#define CALLER_MCAUSE_OFFSET                   72
#define RA_OFFSET                              (CALLER_CONTEXT_OFFSET + CALLER_RA_OFFSET)
#define A0_OFFSET                              (CALLER_CONTEXT_OFFSET + CALLER_A0_OFFSET)
#define MSTATUS_OFFSET                         (CALLER_CONTEXT_OFFSET + CALLER_MSTATUS_OFFSET)
#define MEPC_OFFSET                            (CALLER_CONTEXT_OFFSET + CALLER_MEPC_OFFSET)
#define MCAUSE_OFFSET                          (CALLER_CONTEXT_OFFSET + CALLER_MCAUSE_OFFSET)
#define MINTSTATUS_OFFSET                      ACC_CONTEXT_OFFSET
#define MTVAL_OFFSET                           DEBUG_CONTEXT_OFFSET
#define ORIGINAL_SP_OFFSET                     (DEBUG_CONTEXT_OFFSET + 4)
#define GP_OFFSET                              (DEBUG_CONTEXT_OFFSET + 8)
#define TP_OFFSET                              (DEBUG_CONTEXT_OFFSET + 12)

/*
 * Frame model:
 * - caller-only frame is 80 bytes and is only for bare-metal interrupt paths.
 *   It stores caller context at 0(sp) and must not be used as portcontext_frame_t.
 * - full frame is 144 bytes and is used by exception, OS, and ACC-compatible
 *   paths. It can be passed to C as portcontext_frame_t *.
 * - ACC hardware entry already saves caller + acc. Software must extend the
 *   stack downward before using full-frame offsets and must not access CSR 0x7c2.
 */
#if !defined(__ASSEMBLER__)
#include <stdint.h>

/* Software caller frame. */
typedef struct {
    uint32_t ra;
    uint32_t t0;
    uint32_t t1;
    uint32_t t2;
    uint32_t a0;
    uint32_t a1;
    uint32_t a2;
    uint32_t a3;
    uint32_t a4;
    uint32_t a5;
    uint32_t a6;
    uint32_t a7;
    uint32_t t3;
    uint32_t t4;
    uint32_t t5;
    uint32_t t6;
    uint32_t mstatus;
    uint32_t mepc;
    uint32_t mcause; /* Filled by exception info or ACC hardware. */
} portcontext_caller_frame_t;

typedef struct {
    /* Software leaves this undefined; hardware accelerated IRQ stores mintstatus here. */
    uint32_t mintstatus;
} portcontext_acc_frame_t;

typedef struct {
    uint32_t s0;
    uint32_t s1;
    uint32_t s2;
    uint32_t s3;
    uint32_t s4;
    uint32_t s5;
    uint32_t s6;
    uint32_t s7;
    uint32_t s8;
    uint32_t s9;
    uint32_t s10;
    uint32_t s11;
} portcontext_callee_frame_t;

typedef struct {
    uint32_t mtval;
    uint32_t original_sp;
    uint32_t gp;
    uint32_t tp;
} portcontext_debug_frame_t;

typedef struct {
    portcontext_debug_frame_t debug;
    portcontext_callee_frame_t callee;
    portcontext_caller_frame_t caller;
    portcontext_acc_frame_t acc;
} portcontext_frame_t;
#else
/*
 * Core frame, RV32 only:
 *
 * Debug frame:
 *   0(sp):  mtval
 *   4(sp):  original sp
 *   8(sp):  x3 / gp
 *  12(sp):  x4 / tp
 *
 * Callee frame:
 *  16(sp):  x8  / s0
 *  20(sp):  x9  / s1
 *  24(sp):  x18 / s2
 *  28(sp):  x19 / s3
 *  32(sp):  x20 / s4
 *  36(sp):  x21 / s5
 *  40(sp):  x22 / s6
 *  44(sp):  x23 / s7
 *  48(sp):  x24 / s8
 *  52(sp):  x25 / s9
 *  56(sp):  x26 / s10
 *  60(sp):  x27 / s11
 *
 * Caller frame:
 *  64(sp):  x1  / ra
 *  68(sp):  x5  / t0
 *  72(sp):  x6  / t1
 *  76(sp):  x7  / t2
 *  80(sp):  x10 / a0
 *  84(sp):  x11 / a1
 *  88(sp):  x12 / a2
 *  92(sp):  x13 / a3
 *  96(sp):  x14 / a4
 * 100(sp):  x15 / a5
 * 104(sp):  x16 / a6
 * 108(sp):  x17 / a7
 * 112(sp):  x28 / t3
 * 116(sp):  x29 / t4
 * 120(sp):  x30 / t5
 * 124(sp):  x31 / t6
 * 128(sp):  mstatus
 * 132(sp):  mepc
 * 136(sp):  mcause, valid only for exception info or ACC hardware
 *
 * Reserved acceleration slot:
 * 140(sp):  mintstatus
 */
.macro PORTCONTEXT_STORE_CALLER_CONTEXT base
    sw      x1, \base + 0(sp)
    sw      x5, \base + 4(sp)
    sw      x6, \base + 8(sp)
    sw      x7, \base + 12(sp)
    sw      x10, \base + 16(sp)
    sw      x11, \base + 20(sp)
    sw      x12, \base + 24(sp)
    sw      x13, \base + 28(sp)
    sw      x14, \base + 32(sp)
    sw      x15, \base + 36(sp)
    sw      x16, \base + 40(sp)
    sw      x17, \base + 44(sp)
    sw      x28, \base + 48(sp)
    sw      x29, \base + 52(sp)
    sw      x30, \base + 56(sp)
    sw      x31, \base + 60(sp)

    csrr    t0, mstatus
    sw      t0, \base + CALLER_MSTATUS_OFFSET(sp)
    csrr    t0, mepc
    sw      t0, \base + CALLER_MEPC_OFFSET(sp)
.endm

.macro PORTCONTEXT_LOAD_CALLER_CONTEXT base
    lw      t0, \base + CALLER_MEPC_OFFSET(sp)
    csrw    mepc, t0
    lw      t0, \base + CALLER_MSTATUS_OFFSET(sp)
    csrw    mstatus, t0

    lw      x1, \base + 0(sp)
    lw      x5, \base + 4(sp)
    lw      x6, \base + 8(sp)
    lw      x7, \base + 12(sp)
    lw      x10, \base + 16(sp)
    lw      x11, \base + 20(sp)
    lw      x12, \base + 24(sp)
    lw      x13, \base + 28(sp)
    lw      x14, \base + 32(sp)
    lw      x15, \base + 36(sp)
    lw      x16, \base + 40(sp)
    lw      x17, \base + 44(sp)
    lw      x28, \base + 48(sp)
    lw      x29, \base + 52(sp)
    lw      x30, \base + 56(sp)
    lw      x31, \base + 60(sp)
.endm

/*
 * Callee context is stored at a byte offset from a frame base register:
 * the regular paths pass sp, the V0 ACC scheduler path passes a0 (= CSR_PSP)
 * so its handler can keep sp on the interrupt stack.
 * \areg = frame base register, \base = byte offset from that base.
 */
.macro PORTCONTEXT_STORE_CALLEE_CONTEXT areg, base
    sw      x8, \base + 0(\areg)
    sw      x9, \base + 4(\areg)
    sw      x18, \base + 8(\areg)
    sw      x19, \base + 12(\areg)
    sw      x20, \base + 16(\areg)
    sw      x21, \base + 20(\areg)
    sw      x22, \base + 24(\areg)
    sw      x23, \base + 28(\areg)
    sw      x24, \base + 32(\areg)
    sw      x25, \base + 36(\areg)
    sw      x26, \base + 40(\areg)
    sw      x27, \base + 44(\areg)
.endm

.macro PORTCONTEXT_LOAD_CALLEE_CONTEXT areg, base
    lw      x8, \base + 0(\areg)
    lw      x9, \base + 4(\areg)
    lw      x18, \base + 8(\areg)
    lw      x19, \base + 12(\areg)
    lw      x20, \base + 16(\areg)
    lw      x21, \base + 20(\areg)
    lw      x22, \base + 24(\areg)
    lw      x23, \base + 28(\areg)
    lw      x24, \base + 32(\areg)
    lw      x25, \base + 36(\areg)
    lw      x26, \base + 40(\areg)
    lw      x27, \base + 44(\areg)
.endm

.macro PORTCONTEXT_SAVE_FULL_CONTEXT
    addi    sp, sp, -PORTCONTEXT_CONTEXT_SIZE
    PORTCONTEXT_STORE_CALLEE_CONTEXT sp, CALLEE_CONTEXT_OFFSET
    PORTCONTEXT_STORE_CALLER_CONTEXT CALLER_CONTEXT_OFFSET
.endm

.macro PORTCONTEXT_RESTORE_FULL_CONTEXT
    PORTCONTEXT_LOAD_CALLER_CONTEXT CALLER_CONTEXT_OFFSET
    PORTCONTEXT_LOAD_CALLEE_CONTEXT sp, CALLEE_CONTEXT_OFFSET
    addi    sp, sp, PORTCONTEXT_CONTEXT_SIZE
.endm

.macro PORTCONTEXT_SAVE_CALLER_CONTEXT
    addi    sp, sp, -PORTCONTEXT_CALLER_CONTEXT_SIZE
    PORTCONTEXT_STORE_CALLER_CONTEXT 0
.endm

.macro PORTCONTEXT_RESTORE_CALLER_CONTEXT
    PORTCONTEXT_LOAD_CALLER_CONTEXT 0
    addi    sp, sp, PORTCONTEXT_CALLER_CONTEXT_SIZE
.endm

#endif

#endif /* PORTCONTEXT_COMMON_H */
