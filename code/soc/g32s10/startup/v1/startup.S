#include "csr.h"

.global _start

.section .reset_entry, "ax", @progbits
.global _reset_entry
_reset_entry:
    j     reset_handler

.section .start_section, "ax", @progbits
.type reset_handler, @function

.option push
.option norvc
.option norelax

reset_handler:
    /* Set mtvec before jumping over the fixed RTOS header. */
    la    x10, risc_v_vector_table
    ori   x10, x10, 0x1
    csrw  mtvec, x10
    j     _code_start
    . = reset_handler + 0x14
/*
 * The SPL parses this RTOS header by fixed image offsets. Keep
 * __rtos_header at __ro_start + 0x114 and keep the field list in sync
 * with struct spl_rtos_header in the SPL.
 */
    .global __rtos_header

__rtos_header:
    .word   0x534f5452                          /* 'RTOS' magic */
    .word   0x00000001                          /* version 1: img_start is valid */
    .word   __start                             /* entry point */
    .word   __image_copy_end                    /* end of the loadable image */
    .word   _user_heap_start
    .word   _user_heap_end
    .word   _mapped_rtosdata_size
    .word   __ro_start                          /* load address of this image */

.option pop

/* Global so the linker script can pin the header size with an ASSERT. */
    .global _code_start
_code_start:
    /* set all registers to zero */
    mv    x1, x0
    mv    x2, x1
    mv    x3, x1
    mv    x4, x1
    mv    x5, x1
    mv    x6, x1
    mv    x7, x1
    mv    x8, x1
    mv    x9, x1
    # mv    x10, x1
    mv    x11, x1
    mv    x12, x1
    mv    x13, x1
    mv    x14, x1
    mv    x15, x1
    mv    x16, x1
    mv    x17, x1
    mv    x18, x1
    mv    x19, x1
    mv    x20, x1
    mv    x21, x1
    mv    x22, x1
    mv    x23, x1
    mv    x24, x1
    mv    x25, x1
    mv    x26, x1
    mv    x27, x1
    mv    x28, x1
    mv    x29, x1
    mv    x30, x1
    mv    x31, x1

    /* redirect global variables */
#if 0
    /* a0 == x10 is the text segment start address */
    la    a1, __got_addr_start
    la    a2, __got_addr_end
    add   a1, a0, a1
    add   a2, a0, a2
    beq   a1, a2, redirect_got_end

redirect_got:
    lw    a3, 0(a1)
    add   a3, a3, a0
    sw    a3, 0(a1)
    addi  a1, a1, 4
    bne   a1, a2, redirect_got
redirect_got_end:

    fence.i
#endif

.option push
.option norelax
    la    gp, __global_pointer$                 /* temporary address */
.option pop

    /* clear BSS */
clear_bss:
    la    x26, __bss_start
    la    x27, __bss_end
    bge   x26, x27, zero_loop_end

zero_loop:
    sw    x0, 0(x26)
    addi  x26, x26, 4
    blt   x26, x27, zero_loop
zero_loop_end:

    /* stack initialization */
    la    sp, _user_stack_end

.global main_entry
main_entry:

#if defined(CONFIG_ENABLE_FPU) || defined(CONFIG_ENABLE_AIE)
    csrr  t0, mstatus
#if defined(CONFIG_ENABLE_FPU)
    li    t1, CSR_MSTATUS_FS_CLEAN
    or    t0, t0, t1
#endif
#if defined(CONFIG_ENABLE_AIE)
    li    t1, CSR_MSTATUS_XS_CLEAN
    or    t0, t0, t1
#endif
    csrw  mstatus, t0
#endif

    jal ra, core_v1_init

1:
    wfi
    j     1b
