/*
 * V1 retention wake stub entry.
 *
 * AON_SWC1 is programmed with v1_retention_stub_entry before the HP domain
 * is powered down. When V0 releases HPDO_RESET, V1 resumes through this
 * address instead of the reset vector. The retained SRAM stub restores the
 * clock/PSRAM environment, then transfers control to the saved V1 context
 * through AON_SWC2.
 */

    .section .retention_stub.entry, "ax", @progbits
    .option push
    .option norvc
    .align 2

    .global v1_retention_stub_entry
    .type   v1_retention_stub_entry, @function
    .extern v1_retention_stub_main
    .extern __retention_stub_stack_top
    .extern __global_pointer$

v1_retention_stub_entry:
    .cfi_startproc
    .cfi_undefined ra

    /* Disable all local interrupts before touching the retained context. */
    li      t0, 0
    csrci   mstatus, 8
    csrw    mie, t0
    csrw    mip, t0

.option push
.option norelax
    la      gp, __global_pointer$
.option pop

    la      sp, __retention_stub_stack_top
    andi    sp, sp, -16

    /* Keep the stub exception handling self-contained. */
    la      t0, v1_retention_stub_trap
    csrw    mtvec, t0

    call    v1_retention_stub_main

1:
    wfi
    j       1b
    .cfi_endproc
    .size   v1_retention_stub_entry, . - v1_retention_stub_entry

    .align 2
    .global v1_light_pd_stub_entry
    .type   v1_light_pd_stub_entry, @function
    .extern v1_light_pd_stub_main

v1_light_pd_stub_entry:
    .cfi_startproc
    .cfi_undefined ra

    /* LIGHT-PD also wakes V1 through retained SRAM.  It shares the same
     * independent stack and early trap handling as RETENTION, but its C
     * body only restores the LIGHT-PD clock/handshake state. */
    li      t0, 0
    csrci   mstatus, 8
    csrw    mie, t0
    csrw    mip, t0

.option push
.option norelax
    la      gp, __global_pointer$
.option pop

    la      sp, __retention_stub_stack_top
    andi    sp, sp, -16

    la      t0, v1_light_pd_stub_trap
    csrw    mtvec, t0

    call    v1_light_pd_stub_main

1:
    wfi
    j       1b
    .cfi_endproc
    .size   v1_light_pd_stub_entry, . - v1_light_pd_stub_entry

    .align 2
v1_light_pd_stub_trap:
1:
    wfi
    j 1b

    .align 2
v1_retention_stub_trap:
1:
    wfi
    j       1b

    .option pop
