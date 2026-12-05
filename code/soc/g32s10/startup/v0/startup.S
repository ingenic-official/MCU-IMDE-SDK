#include "im_config.h"

.extern __bss_start
.extern __sram_bss_start
.extern __sram_bss_end
.extern v0_sram_text_init
.extern __bss_end
.extern __global_pointer$
.extern __image_copy_end
.extern _user_stack_end
.extern bss_zero
.extern c_main
.extern risc_v_vector_table
.extern uncache_mem
.extern v0_uncache_mem_size

.global _start
.global _reset_entry
.global reset_handler
.global main_entry

.section .start_section, "ax", @progbits
.option push
.option norvc
_start:
_reset_entry:
reset_handler:
    j main_entry
    .word (('L' << 24) | ('E' << 16) | ('P' << 8) | ('T' << 0))
    .word _start
    .word reset_handler
    .word __image_copy_end
    .word 0
    .word uncache_mem
    .word uncache_mem + 32
#if defined(CONFIG_G32S10_V0_RUN_IN_SRAM_ONLY)
    /*
     * SRAM-only release does not use the V1 boot-marker handshake. Keep
     * uncache_addr/size at zero so the legacy pure-SRAM PMA setup remains
     * compatible.
     */
    .word 0
    .word 0
#else
    .word uncache_mem
    .word v0_uncache_mem_size
#endif

    /* V0 starts executing at _start + 0x80 after CRER receives _start. */
    .align 7
.option pop

main_entry:
    .cfi_startproc
    .cfi_undefined ra
    /*
     * Install the trap vector in every V0 mode before C startup. SRAM-only
     * bare-metal init enables interrupts later without reprogramming mtvec.
     */
.option push
.option norelax
    la x10, risc_v_vector_table
    ori x10, x10, 0x1
    csrw mtvec, x10
    la gp, __global_pointer$
.option pop

    la sp, _user_stack_end

    la a0, __bss_start
    la a1, __bss_end
    jal ra, bss_zero

#if defined(CONFIG_G32S10_V0_RUN_IN_SRAM)
    la a0, __sram_bss_start
    la a1, __sram_bss_end
    jal ra, bss_zero

    jal ra, v0_sram_text_init
#endif

    mv a0, zero
    mv a1, zero
    jal ra, c_main

1:
    wfi
    j 1b
    .cfi_endproc
