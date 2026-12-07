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

.extern risc_v_exception_handle_irq
.extern risc_v_interrupt_handle_irq
.extern risc_v_msoft_handle_irq
.extern risc_v_mtimer_handle_irq
.extern risc_v_mexternal_handle_irq
#if defined(CONFIG_BUILD_CORE_V0)
.extern risc_v_from_host_handle_irq
#endif

#ifdef APP_libmcu_sram_text_section
    .section .sram_text_exception, "ax", @progbits
    .section .sram_text_exception.risc_v_exception_handler, "ax", @progbits
#else
    .section .text.risc_v_exception_handler, "ax", @progbits
    .align 2
#endif
risc_v_exception_handler:
    PORTCONTEXT_SAVE_EXCEPTION_CONTEXT
    PORTCONTEXT_SAVE_EXCEPTION_INFO a0
    call    risc_v_exception_handle_irq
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
    call    risc_v_interrupt_handle_irq
    j       restore_interrupt_context

#ifdef APP_libmcu_sram_text_section
    .section .sram_text_exception, "ax", @progbits
    .section .sram_text_exception.risc_v_msoft_interrupt_handler, "ax", @progbits
#else
    .section .text.risc_v_msoft_interrupt_handler, "ax", @progbits
    .align 2
#endif
risc_v_msoft_interrupt_handler:
    PORTCONTEXT_SAVE_INTERRUPT_CONTEXT
    call    risc_v_msoft_handle_irq
    j       restore_interrupt_context

#ifdef APP_libmcu_sram_text_section
    .section .sram_text_exception, "ax", @progbits
    .section .sram_text_exception.risc_v_mtimer_interrupt_handler, "ax", @progbits
#else
    .section .text.risc_v_mtimer_interrupt_handler, "ax", @progbits
    .align 2
#endif
risc_v_mtimer_interrupt_handler:
    PORTCONTEXT_SAVE_INTERRUPT_CONTEXT
    call    risc_v_mtimer_handle_irq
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
    call    risc_v_mexternal_handle_irq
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
    call    risc_v_from_host_handle_irq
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
