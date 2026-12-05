#include "portcontext.h"

.global risc_v_exception_handler
.global risc_v_interrupt_handler
.global risc_v_msoft_interrupt_handler
.global risc_v_mtimer_interrupt_handler
.global risc_v_mexternal_interrupt_handler
/*
 * IRQ_16 is V0 host notify. V1 keeps this global symbol as an alias to the
 * generic interrupt handler because vectors.S references a common slot.
 */
.global risc_v_from_host_interrupt_handler
#if !defined(CONFIG_BUILD_CORE_V0)
.set risc_v_from_host_interrupt_handler, risc_v_interrupt_handler
#endif
.global risc_v_main_entry_handler

.extern freertos_risc_v_exception_handle_irq
.extern freertos_risc_v_interrupt_handle_irq
.extern freertos_risc_v_msoft_handle_irq
.extern freertos_risc_v_mtimer_handle_irq
.extern freertos_risc_v_mexternal_handle_irq
.extern vTaskSwitchContext
#if defined(CONFIG_BUILD_CORE_V0)
.extern freertos_risc_v_from_host_handle_irq
#endif

#ifdef APP_libmcu_sram_text_section
    .section .sram_text_exception, "ax", @progbits
    .section .sram_text_exception.risc_v_exception_handler, "ax", @progbits
#else
    .section .text.risc_v_exception_handler, "ax", @progbits
    .align 2
#endif
risc_v_exception_handler:
    addi    sp, sp, -8
    sw      t0, 0(sp)
    sw      t1, 4(sp)
    csrr    t0, mcause
    li      t1, 11
    bne     t0, t1, dispatch_exception

    /*
     * FreeRTOS uses ECALL as task-context yield. It must switch
     * synchronously here; interrupt/timer yields are still deferred to MSIP.
     */
    lw      t0, 0(sp)
    lw      t1, 4(sp)
    addi    sp, sp, 8
    PORTCONTEXT_SAVE_ECALL_SCHED_CONTEXT
    call    vTaskSwitchContext
    PORTCONTEXT_RESTORE_SCHED_CONTEXT

dispatch_exception:
    lw      t0, 0(sp)
    lw      t1, 4(sp)
    addi    sp, sp, 8
    PORTCONTEXT_SAVE_EXCEPTION_CONTEXT
    PORTCONTEXT_SAVE_EXCEPTION_INFO a0
    call    freertos_risc_v_exception_handle_irq
    j       restore_exception_context

#ifdef APP_libmcu_sram_text_section
    .section .sram_text_exception, "ax", @progbits
    .section .sram_text_exception.risc_v_interrupt_handler, "ax", @progbits
#else
    .section .text.risc_v_interrupt_handler, "ax", @progbits
    .align 2
#endif
risc_v_interrupt_handler:
    PORTCONTEXT_SAVE_INTERRUPT_CONTEXT
    PORTCONTEXT_ISR_ENTER
    call    freertos_risc_v_interrupt_handle_irq
    PORTCONTEXT_ISR_EXIT 1
    j       restore_interrupt_context

#ifdef APP_libmcu_sram_text_section
    .section .sram_text_exception, "ax", @progbits
    .section .sram_text_exception.risc_v_msoft_interrupt_handler, "ax", @progbits
#else
    .section .text.risc_v_msoft_interrupt_handler, "ax", @progbits
    .align 2
#endif
risc_v_msoft_interrupt_handler:
    PORTCONTEXT_SAVE_ASYNC_SCHED_CONTEXT
    PORTCONTEXT_ISR_ENTER
    call    freertos_risc_v_msoft_handle_irq
    PORTCONTEXT_ISR_EXIT 0
    PORTCONTEXT_RESTORE_SCHED_CONTEXT

#ifdef APP_libmcu_sram_text_section
    .section .sram_text_exception, "ax", @progbits
    .section .sram_text_exception.risc_v_mtimer_interrupt_handler, "ax", @progbits
#else
    .section .text.risc_v_mtimer_interrupt_handler, "ax", @progbits
    .align 2
#endif
risc_v_mtimer_interrupt_handler:
    PORTCONTEXT_SAVE_INTERRUPT_CONTEXT
    PORTCONTEXT_ISR_ENTER
    call    freertos_risc_v_mtimer_handle_irq
    PORTCONTEXT_ISR_EXIT 1
    j       restore_interrupt_context

#ifdef APP_libmcu_sram_text_section
    .section .sram_text_exception, "ax", @progbits
    .section .sram_text_exception.risc_v_mexternal_interrupt_handler, "ax", @progbits
#else
    .section .text.risc_v_mexternal_interrupt_handler, "ax", @progbits
    .align 2
#endif
risc_v_mexternal_interrupt_handler:
    PORTCONTEXT_SAVE_INTERRUPT_CONTEXT
    PORTCONTEXT_ISR_ENTER
    call    freertos_risc_v_mexternal_handle_irq
    PORTCONTEXT_ISR_EXIT 1
    j       restore_interrupt_context

#if defined(CONFIG_BUILD_CORE_V0)
#ifdef APP_libmcu_sram_text_section
    .section .sram_text_exception, "ax", @progbits
    .section .sram_text_exception.risc_v_from_host_interrupt_handler, "ax", @progbits
#else
    .section .text.risc_v_from_host_interrupt_handler, "ax", @progbits
    .align 2
#endif
risc_v_from_host_interrupt_handler:
    PORTCONTEXT_SAVE_INTERRUPT_CONTEXT
    PORTCONTEXT_ISR_ENTER
    call    freertos_risc_v_from_host_handle_irq
    PORTCONTEXT_ISR_EXIT 1
    j       restore_interrupt_context
#endif

#ifdef APP_libmcu_sram_text_section
    .section .sram_text_exception, "ax", @progbits
    .section .sram_text_exception.risc_v_main_entry_handler, "ax", @progbits
#else
    .section .text.risc_v_main_entry_handler, "ax", @progbits
    .align 2
#endif
risc_v_main_entry_handler:
    auipc   t0, %pcrel_hi(main_entry)
    jalr    x0, %pcrel_lo(risc_v_main_entry_handler)(t0)

restore_exception_context:
    PORTCONTEXT_RESTORE_EXCEPTION_CONTEXT

restore_interrupt_context:
    PORTCONTEXT_RESTORE_INTERRUPT_CONTEXT

.section .note.GNU-stack, "", @progbits
