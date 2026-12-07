#include "im_config.h"
#include "csr.h"
#if defined(CONFIG_OS_BACKEND_FREERTOS)
#include "portcontext.h"
#endif

#if defined(CONFIG_IRQ_ACC_MODE)
#define IRQ_NUM(name, value) .equ name, value
#include "irq_table.def"
#undef IRQ_NUM

#ifdef APP_libmcu_sram_text_section
    .section .sram_text_exception, "ax", @progbits
    .section .sram_text_exception.acc_irq_handlers, "ax", @progbits
#else
    .section .text.acc_irq_handlers, "ax", @progbits
    .align 2
#endif

/*
 * ACC vectors enter a per-source handler directly. The handler only converts
 * the vector entry to a software IRQ number and dispatches it; PLIC
 * claim/complete is used by the non-ACC external interrupt path.
 */
.macro IRQ_HANDLER_DEF name
.weak \name\()_handler
.type \name\()_handler, @function
\name\()_handler:
#if defined(CONFIG_OS_BACKEND_FREERTOS)
    li      t0, CSR_MINTCTRL_TAIL_CHAIN
    csrs    CSR_MINTCTRL, t0        /* Re-arm the tail-chain handshake for this entry. */
    li      t2, CSR_MSTATUS_MIE
    csrrc   t3, mstatus, t2
    and     t3, t3, t2
    addi    sp, sp, -16
    sw      ra, 0(sp)
    sw      t3, 4(sp)
    PORTCONTEXT_ISR_ENTER
    lw      t3, 4(sp)
    csrs    mstatus, t3
    li      a0, \name
    call    sys_irq_dispatch
    li      t2, CSR_MSTATUS_MIE
    csrrc   t3, mstatus, t2
    and     t3, t3, t2
    PORTCONTEXT_ISR_EXIT
    lw      t3, 4(sp)
    lw      ra, 0(sp)
    addi    sp, sp, 16
    csrs    mstatus, t3
    ret
#else
    li      a0, \name
    tail    sys_irq_dispatch
#endif
.size \name\()_handler, . - \name\()_handler
.endm

IRQ_HANDLER_DEF IRQ_TNPU
IRQ_HANDLER_DEF IRQ_PSRAM1
IRQ_HANDLER_DEF IRQ_PSRAM0
IRQ_HANDLER_DEF IRQ_PWM_AUDIO
IRQ_HANDLER_DEF IRQ_SFC
IRQ_HANDLER_DEF IRQ_EFUSE
IRQ_HANDLER_DEF IRQ_RSA
IRQ_HANDLER_DEF IRQ_HASH
IRQ_HANDLER_DEF IRQ_AES
IRQ_HANDLER_DEF IRQ_OTG
IRQ_HANDLER_DEF IRQ_GMAC
IRQ_HANDLER_DEF IRQ_CAN1
IRQ_HANDLER_DEF IRQ_CAN0
IRQ_HANDLER_DEF IRQ_TPC
IRQ_HANDLER_DEF IRQ_PDMA0_DIP
IRQ_HANDLER_DEF IRQ_PDMA0
IRQ_HANDLER_DEF IRQ_H2ARBITER
IRQ_HANDLER_DEF IRQ_ISP1
IRQ_HANDLER_DEF IRQ_ISP0
IRQ_HANDLER_DEF IRQ_DPU
IRQ_HANDLER_DEF IRQ_I2D
IRQ_HANDLER_DEF IRQ_IPU
IRQ_HANDLER_DEF IRQ_MSC1
IRQ_HANDLER_DEF IRQ_MSC0
IRQ_HANDLER_DEF IRQ_DSITX
IRQ_HANDLER_DEF IRQ_CSIRX
IRQ_HANDLER_DEF IRQ_DTRNG
IRQ_HANDLER_DEF IRQ_MONITOR
IRQ_HANDLER_DEF IRQ_SSLV1
IRQ_HANDLER_DEF IRQ_SSI1
IRQ_HANDLER_DEF IRQ_I2C2
IRQ_HANDLER_DEF IRQ_I2C1
IRQ_HANDLER_DEF IRQ_UART7
IRQ_HANDLER_DEF IRQ_UART6
IRQ_HANDLER_DEF IRQ_UART5
IRQ_HANDLER_DEF IRQ_UART4
IRQ_HANDLER_DEF IRQ_UART3
IRQ_HANDLER_DEF IRQ_UART2
IRQ_HANDLER_DEF IRQ_JPEG_ENC
IRQ_HANDLER_DEF IRQ_SCALER
IRQ_HANDLER_DEF IRQ_JPEG_DEC
IRQ_HANDLER_DEF IRQ_TCU_OST
IRQ_HANDLER_DEF IRQ_TCU_WDT
IRQ_HANDLER_DEF IRQ_TCU
IRQ_HANDLER_DEF IRQ_PWM
IRQ_HANDLER_DEF IRQ_SADC0
IRQ_HANDLER_DEF IRQ_SADC1
IRQ_HANDLER_DEF IRQ_GPIOA
IRQ_HANDLER_DEF IRQ_GPIOB
IRQ_HANDLER_DEF IRQ_GPIOC
IRQ_HANDLER_DEF IRQ_GPIOE
IRQ_HANDLER_DEF IRQ_HMAN_MCU
IRQ_HANDLER_DEF IRQ_PWM_UPDATE
IRQ_HANDLER_DEF IRQ_CPU_V0
IRQ_HANDLER_DEF IRQ_PDMA1
IRQ_HANDLER_DEF IRQ_PDMA1_DIP
IRQ_HANDLER_DEF IRQ_UART0
IRQ_HANDLER_DEF IRQ_UART1
IRQ_HANDLER_DEF IRQ_I2C0
IRQ_HANDLER_DEF IRQ_SSI0
IRQ_HANDLER_DEF IRQ_SSLV0
IRQ_HANDLER_DEF IRQ_GPIOD
IRQ_HANDLER_DEF IRQ_AIC
IRQ_HANDLER_DEF IRQ_V_MSOFT
IRQ_HANDLER_DEF IRQ_V_MTIMER
IRQ_HANDLER_DEF IRQ_V_HOST_NOTIFY
#endif

.section .note.GNU-stack, "", @progbits
