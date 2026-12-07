/**
 * @file ll_uart.h
 * @brief Inline low-level helpers for the G32S10 UART controller.
 * @note LL APIs do not validate parameters. The caller must pass a valid
 *       uart_regs_t instance and values within the ranges documented in each
 *       parameter description.
 * @note These inline helpers only perform direct register accesses. They may
 *       be called from interrupt context when the caller owns the target
 *       controller state. Calls that touch the same controller are not
 *       reentrant and must be serialized by the caller.
 */
#ifndef LL_UART_H
#define LL_UART_H

#include "im_types.h"
#include "uart_regs.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Check whether a pointer refers to a supported UART controller.
 * @param uartx Valid UART register block pointer; must not be NULL.
 * @return true when @p uartx is a known UART instance, otherwise false.
 */
static inline bool ll_uart_is_instance(const uart_regs_t *uartx)
{
    return (uartx == UART0) ||
           (uartx == UART1) ||
           (uartx == UART2) ||
           (uartx == UART3) ||
           (uartx == UART4) ||
           (uartx == UART5) ||
           (uartx == UART6) ||
           (uartx == UART7);
}

/**
 * @brief Check whether a baud-rate divisor is valid.
 * @param divisor Baud-rate divisor value.
 * @return true when @p divisor is 1..0xFFFF, otherwise false.
 */
static inline bool ll_uart_is_baud_divisor_valid(uint16_t divisor)
{
    return divisor != 0U;
}

/**
 * @brief Check whether an RX FIFO trigger-level encoding is valid.
 * @param trigger FIFO trigger-level encoding.
 * @return true when @p trigger fits the UFCR.RDTR field, otherwise false.
 */
static inline bool ll_uart_is_rx_fifo_trigger_valid(uint32_t trigger)
{
    return (trigger & ~UART_UFCR_RDTR_MASK) == 0U;
}

/**
 * @brief Write the UART FIFO control register.
 * @param uartx Valid UART register block pointer; must not be NULL.
 * @param control UFCR control value.
 * @note UFCR is write-only. Callers must build the full UFCR value from
 *       UART_UFCR_* field macros for the required configuration.
 */
static inline void ll_uart_write_fifo_control(uart_regs_t *uartx, uint32_t control)
{
    uartx->ufcr = control;
}

/**
 * @brief Allow access to the baud-rate divisor latch registers.
 * @param uartx Valid UART register block pointer; must not be NULL.
 */
static inline void ll_uart_enable_baud_divisor_access(uart_regs_t *uartx)
{
    uartx->ulcr |= UART_ULCR_DLAB_MASK;
}

/**
 * @brief Return to the normal register map by clearing ULCR.DLAB.
 * @param uartx Valid UART register block pointer; must not be NULL.
 */
static inline void ll_uart_disable_baud_divisor_access(uart_regs_t *uartx)
{
    uartx->ulcr &= ~UART_ULCR_DLAB_MASK;
}

/**
 * @brief Select the normal UART register map and return the previous DLAB state.
 * @param uartx Valid UART register block pointer; must not be NULL.
 * @return Previous ULCR.DLAB bit value.
 * @note Clears ULCR.DLAB when divisor latch access is currently enabled, so
 *       shared offsets map to the normal UART registers.
 */
static inline uint32_t ll_uart_enter_normal_register_map(uart_regs_t *uartx)
{
    uint32_t dlab = uartx->ulcr & UART_ULCR_DLAB_MASK;

    if (dlab != 0U) {
        uartx->ulcr &= ~UART_ULCR_DLAB_MASK;
    }

    return dlab;
}

/**
 * @brief Restore the UART register map from a saved DLAB state.
 * @param uartx Valid UART register block pointer; must not be NULL.
 * @param dlab Previous ULCR.DLAB bit value returned by
 *             ll_uart_enter_normal_register_map().
 * @note Sets ULCR.DLAB only when @p dlab indicates divisor latch access was
 *       enabled before entering the normal register map.
 */
static inline void ll_uart_restore_register_map(uart_regs_t *uartx, uint32_t dlab)
{
    if (dlab != 0U) {
        uartx->ulcr |= UART_ULCR_DLAB_MASK;
    }
}

/**
 * @brief Set the low byte of the baud-rate divisor.
 * @param uartx Valid UART register block pointer; must not be NULL.
 * @param value Low 8 bits of the baud-rate divisor.
 * @note Call only when divisor latch access is enabled.
 */
static inline void ll_uart_set_baud_divisor_low_byte(uart_regs_t *uartx, uint8_t value)
{
    uartx->udllr = ((uint32_t)value) & UART_UDLLR_DIV_LOW_MASK;
}

/**
 * @brief Set the high byte of the baud-rate divisor.
 * @param uartx Valid UART register block pointer; must not be NULL.
 * @param value High 8 bits of the baud-rate divisor.
 * @note Call only when divisor latch access is enabled.
 */
static inline void ll_uart_set_baud_divisor_high_byte(uart_regs_t *uartx, uint8_t value)
{
    uartx->udlhr = ((uint32_t)value) & UART_UDLHR_DIV_HIGH_MASK;
}

/**
 * @brief Set the complete baud-rate divisor.
 * @param uartx Valid UART register block pointer; must not be NULL.
 * @param divisor Baud-rate divisor value, valid range is 1..0xFFFF.
 * @note This helper sets ULCR.DLAB, writes the divisor latch bytes, then clears
 *       DLAB so the normal URBR/UTHR/UIER register map is selected on return.
 */
static inline void ll_uart_set_baud_divisor(uart_regs_t *uartx, uint16_t divisor)
{
    uartx->ulcr |= UART_ULCR_DLAB_MASK;
    uartx->udllr = ((uint32_t)divisor) & UART_UDLLR_DIV_LOW_MASK;
    uartx->udlhr = (((uint32_t)divisor >> 8U) & UART_UDLHR_DIV_HIGH_MASK);
    uartx->ulcr &= ~UART_ULCR_DLAB_MASK;
}

/**
 * @brief Program data format bits in the line control register.
 * @param uartx Valid UART register block pointer; must not be NULL.
 * @param format_flags Combination of UART_ULCR_WLS/SBLS/PARE/PARM/STPAR bits.
 * @note Preserves the current ULCR.DLAB state.
 */
static inline void ll_uart_set_line_format(uart_regs_t *uartx, uint32_t format_flags)
{
    uint32_t dlab;

    dlab = uartx->ulcr & UART_ULCR_DLAB_MASK;
    uartx->ulcr = dlab | (format_flags & (UART_ULCR_WLS_MASK |
                                          UART_ULCR_SBLS_MASK |
                                          UART_ULCR_PARE_MASK |
                                          UART_ULCR_PARM_MASK |
                                          UART_ULCR_STPAR_MASK));
}

/**
 * @brief Read the line control register.
 * @param uartx Valid UART register block pointer; must not be NULL.
 * @return ULCR register value.
 */
static inline uint32_t ll_uart_get_line_control(const uart_regs_t *uartx)
{
    return uartx->ulcr;
}

/**
 * @brief Force TXD low to send a break condition.
 * @param uartx Valid UART register block pointer; must not be NULL.
 */
static inline void ll_uart_break_enable(uart_regs_t *uartx)
{
    uartx->ulcr |= UART_ULCR_SBK_MASK;
}

/**
 * @brief Release the TXD break condition.
 * @param uartx Valid UART register block pointer; must not be NULL.
 */
static inline void ll_uart_break_disable(uart_regs_t *uartx)
{
    uartx->ulcr &= ~UART_ULCR_SBK_MASK;
}

/**
 * @brief Write one byte to the transmit holding register.
 * @param uartx Valid UART register block pointer; must not be NULL.
 * @param data Data byte to transmit.
 */
static inline void ll_uart_write_tx_data(uart_regs_t *uartx, uint8_t data)
{
    uartx->uthr = ((uint32_t)data) & UART_UTHR_DATA_MASK;
}

/**
 * @brief Read one byte from the receive buffer register.
 * @param uartx Valid UART register block pointer; must not be NULL.
 * @return Received byte.
 */
static inline uint8_t ll_uart_read_rx_data(const uart_regs_t *uartx)
{
    return (uint8_t)(uartx->urbr & UART_URBR_DATA_MASK);
}

/**
 * @brief Get the transmit holding register address for DMA configuration.
 * @param uartx Valid UART register block pointer; must not be NULL.
 * @return UTHR register address.
 */
static inline uintptr_t ll_uart_get_tx_register_address(const uart_regs_t *uartx)
{
    return (uintptr_t)&uartx->uthr;
}

/**
 * @brief Get the receive buffer register address for DMA configuration.
 * @param uartx Valid UART register block pointer; must not be NULL.
 * @return URBR register address.
 */
static inline uintptr_t ll_uart_get_rx_register_address(const uart_regs_t *uartx)
{
    return (uintptr_t)&uartx->urbr;
}

/**
 * @brief Read the line status register.
 * @param uartx Valid UART register block pointer; must not be NULL.
 * @return ULSR status bits.
 */
static inline uint32_t ll_uart_get_line_status(const uart_regs_t *uartx)
{
    return uartx->ulsr;
}

/**
 * @brief Check whether TX can accept more data.
 * @param uartx Valid UART register block pointer; must not be NULL.
 * @return true when ULSR.TDRQ is set, otherwise false.
 */
static inline bool ll_uart_is_tx_ready(const uart_regs_t *uartx)
{
    return (uartx->ulsr & UART_ULSR_TDRQ_MASK) != 0U;
}

/**
 * @brief Check whether all queued TX data has shifted out.
 * @param uartx Valid UART register block pointer; must not be NULL.
 * @return true when ULSR.TEMP is set, otherwise false.
 */
static inline bool ll_uart_is_tx_idle(const uart_regs_t *uartx)
{
    return (uartx->ulsr & UART_ULSR_TEMP_MASK) != 0U;
}

/**
 * @brief Check whether RX data is available.
 * @param uartx Valid UART register block pointer; must not be NULL.
 * @return true when ULSR.DRY is set, otherwise false.
 */
static inline bool ll_uart_is_rx_ready(const uart_regs_t *uartx)
{
    return (uartx->ulsr & UART_ULSR_DRY_MASK) != 0U;
}

/**
 * @brief Check whether any receive error bit is set.
 * @param uartx Valid UART register block pointer; must not be NULL.
 * @return true when ULSR reports an RX error, otherwise false.
 */
static inline bool ll_uart_has_rx_error(const uart_regs_t *uartx)
{
    return (uartx->ulsr & UART_ULSR_ERROR_MASK) != 0U;
}

/**
 * @brief Check whether the RX FIFO contains an erroneous character.
 * @param uartx Valid UART register block pointer; must not be NULL.
 * @return true when ULSR.FIFOE is set, otherwise false.
 */
static inline bool ll_uart_has_rx_fifo_error(const uart_regs_t *uartx)
{
    return (uartx->ulsr & UART_ULSR_FIFOE_MASK) != 0U;
}

/**
 * @brief Read interrupt enable bits.
 * @param uartx Valid UART register block pointer; must not be NULL.
 * @return UIER interrupt enable bits.
 * @note Temporarily clears ULCR.DLAB so offset 0x04 maps to UIER, then
 *       restores the previous DLAB state before returning.
 */
static inline uint32_t ll_uart_get_interrupt_mask(uart_regs_t *uartx)
{
    uint32_t dlab = ll_uart_enter_normal_register_map(uartx);
    uint32_t mask = uartx->uier & UART_UIER_ALL_MASK;

    ll_uart_restore_register_map(uartx, dlab);
    return mask;
}

/**
 * @brief Replace interrupt enable bits.
 * @param uartx Valid UART register block pointer; must not be NULL.
 * @param mask Interrupt enable bits.
 * @note Temporarily clears ULCR.DLAB so offset 0x04 maps to UIER, then
 *       restores the previous DLAB state before returning.
 */
static inline void ll_uart_set_interrupt_mask(uart_regs_t *uartx, uint32_t mask)
{
    uint32_t dlab = ll_uart_enter_normal_register_map(uartx);

    uartx->uier = mask & UART_UIER_ALL_MASK;
    ll_uart_restore_register_map(uartx, dlab);
}

/**
 * @brief Enable selected UART interrupt sources.
 * @param uartx Valid UART register block pointer; must not be NULL.
 * @param mask Interrupt enable bits.
 * @note Temporarily clears ULCR.DLAB so offset 0x04 maps to UIER, then
 *       restores the previous DLAB state before returning.
 */
static inline void ll_uart_enable_interrupts(uart_regs_t *uartx, uint32_t mask)
{
    uint32_t dlab = ll_uart_enter_normal_register_map(uartx);

    uartx->uier = (uartx->uier | mask) & UART_UIER_ALL_MASK;
    ll_uart_restore_register_map(uartx, dlab);
}

/**
 * @brief Disable selected UART interrupt sources.
 * @param uartx Valid UART register block pointer; must not be NULL.
 * @param mask Interrupt enable bits.
 * @note Temporarily clears ULCR.DLAB so offset 0x04 maps to UIER, then
 *       restores the previous DLAB state before returning.
 */
static inline void ll_uart_disable_interrupts(uart_regs_t *uartx, uint32_t mask)
{
    uint32_t dlab = ll_uart_enter_normal_register_map(uartx);

    uartx->uier &= ~(mask & UART_UIER_ALL_MASK);
    ll_uart_restore_register_map(uartx, dlab);
}

/**
 * @brief Disable all UART interrupt sources.
 * @param uartx Valid UART register block pointer; must not be NULL.
 * @note Temporarily clears ULCR.DLAB so offset 0x04 maps to UIER, then
 *       restores the previous DLAB state before returning.
 */
static inline void ll_uart_mask_all_interrupts(uart_regs_t *uartx)
{
    uint32_t dlab = ll_uart_enter_normal_register_map(uartx);

    uartx->uier = 0U;
    ll_uart_restore_register_map(uartx, dlab);
}

/**
 * @brief Read the interrupt identification register.
 * @param uartx Valid UART register block pointer; must not be NULL.
 * @return UIIR register value.
 */
static inline uint32_t ll_uart_get_interrupt_status(const uart_regs_t *uartx)
{
    return uartx->uiir;
}

/**
 * @brief Check whether UIIR reports a pending interrupt.
 * @param uartx Valid UART register block pointer; must not be NULL.
 * @return true when an interrupt is pending, otherwise false.
 */
static inline bool ll_uart_has_pending_interrupt(const uart_regs_t *uartx)
{
    return (uartx->uiir & UART_UIIR_INPEND_MASK) == 0U;
}

/**
 * @brief Read modem control bits.
 * @param uartx Valid UART register block pointer; must not be NULL.
 * @return UMCR register value.
 */
static inline uint32_t ll_uart_get_modem_control(const uart_regs_t *uartx)
{
    return uartx->umcr;
}

/**
 * @brief Replace modem control bits.
 * @param uartx Valid UART register block pointer; must not be NULL.
 * @param control UMCR control bits.
 */
static inline void ll_uart_set_modem_control(uart_regs_t *uartx, uint32_t control)
{
    uartx->umcr = control & (UART_UMCR_RTS_MASK |
                             UART_UMCR_LOOP_MASK |
                             UART_UMCR_FCM_MASK |
                             UART_UMCR_MDCE_MASK);
}

/**
 * @brief Enable modem control.
 * @param uartx Valid UART register block pointer; must not be NULL.
 */
static inline void ll_uart_modem_control_enable(uart_regs_t *uartx)
{
    uartx->umcr |= UART_UMCR_MDCE_MASK;
}

/**
 * @brief Disable modem control.
 * @param uartx Valid UART register block pointer; must not be NULL.
 */
static inline void ll_uart_modem_control_disable(uart_regs_t *uartx)
{
    uartx->umcr &= ~UART_UMCR_MDCE_MASK;
}

/**
 * @brief Select hardware flow control.
 * @param uartx Valid UART register block pointer; must not be NULL.
 */
static inline void ll_uart_hardware_flow_control_enable(uart_regs_t *uartx)
{
    uartx->umcr |= UART_UMCR_FCM_MASK;
}

/**
 * @brief Disable hardware flow control.
 * @param uartx Valid UART register block pointer; must not be NULL.
 */
static inline void ll_uart_hardware_flow_control_disable(uart_regs_t *uartx)
{
    uartx->umcr &= ~UART_UMCR_FCM_MASK;
}

/**
 * @brief Enable internal loopback mode.
 * @param uartx Valid UART register block pointer; must not be NULL.
 * @note Hardware requires loopback mode to be selected before enabling UART.
 */
static inline void ll_uart_loopback_enable(uart_regs_t *uartx)
{
    uartx->umcr |= UART_UMCR_LOOP_MASK;
}

/**
 * @brief Disable internal loopback mode.
 * @param uartx Valid UART register block pointer; must not be NULL.
 */
static inline void ll_uart_loopback_disable(uart_regs_t *uartx)
{
    uartx->umcr &= ~UART_UMCR_LOOP_MASK;
}

/**
 * @brief Drive RTS_ to the active-low state.
 * @param uartx Valid UART register block pointer; must not be NULL.
 */
static inline void ll_uart_rts_assert(uart_regs_t *uartx)
{
    uartx->umcr |= UART_UMCR_RTS_MASK;
}

/**
 * @brief Drive RTS_ to the inactive-high state.
 * @param uartx Valid UART register block pointer; must not be NULL.
 */
static inline void ll_uart_rts_deassert(uart_regs_t *uartx)
{
    uartx->umcr &= ~UART_UMCR_RTS_MASK;
}

/**
 * @brief Read modem status bits.
 * @param uartx Valid UART register block pointer; must not be NULL.
 * @return UMSR register value.
 * @note Reading UMSR clears modem delta flags and the modem-status interrupt.
 *       Read once and evaluate the returned snapshot with the helpers below.
 */
static inline uint32_t ll_uart_get_modem_status(const uart_regs_t *uartx)
{
    return uartx->umsr;
}

/**
 * @brief Check whether a UMSR snapshot reports CTS_ active low.
 * @param modem_status Value returned by ll_uart_get_modem_status().
 * @return true when UMSR.CTS is set, otherwise false.
 */
static inline bool ll_uart_modem_status_is_cts_asserted(uint32_t modem_status)
{
    return (modem_status & UART_UMSR_CTS_MASK) != 0U;
}

/**
 * @brief Check whether a UMSR snapshot reports CTS_ changed.
 * @param modem_status Value returned by ll_uart_get_modem_status().
 * @return true when UMSR.CCTS is set, otherwise false.
 */
static inline bool ll_uart_modem_status_has_cts_changed(uint32_t modem_status)
{
    return (modem_status & UART_UMSR_CCTS_MASK) != 0U;
}

/**
 * @brief Write scratchpad data.
 * @param uartx Valid UART register block pointer; must not be NULL.
 * @param data Scratchpad byte.
 */
static inline void ll_uart_set_scratch_data(uart_regs_t *uartx, uint8_t data)
{
    uartx->uspr = ((uint32_t)data) & UART_USPR_DATA_MASK;
}

/**
 * @brief Read scratchpad data.
 * @param uartx Valid UART register block pointer; must not be NULL.
 * @return Scratchpad byte.
 */
static inline uint8_t ll_uart_get_scratch_data(const uart_regs_t *uartx)
{
    return (uint8_t)(uartx->uspr & UART_USPR_DATA_MASK);
}

/**
 * @brief Replace infrared select register bits.
 * @param uartx Valid UART register block pointer; must not be NULL.
 * @param control ISR control bits.
 */
static inline void ll_uart_set_irda_control(uart_regs_t *uartx, uint32_t control)
{
    uartx->isr = control & (UART_ISR_XMITIR_MASK |
                            UART_ISR_RCVEIR_MASK |
                            UART_ISR_XMODE_MASK |
                            UART_ISR_TDPL_MASK |
                            UART_ISR_RDPL_MASK |
                            UART_ISR_OLD_MASK);
}

/**
 * @brief Read infrared select register bits.
 * @param uartx Valid UART register block pointer; must not be NULL.
 * @return ISR register value.
 */
static inline uint32_t ll_uart_get_irda_control(const uart_regs_t *uartx)
{
    return uartx->isr;
}

/**
 * @brief Enable SIR transmit mode.
 * @param uartx Valid UART register block pointer; must not be NULL.
 */
static inline void ll_uart_irda_tx_enable(uart_regs_t *uartx)
{
    uartx->isr |= UART_ISR_XMITIR_MASK;
}

/**
 * @brief Disable SIR transmit mode.
 * @param uartx Valid UART register block pointer; must not be NULL.
 */
static inline void ll_uart_irda_tx_disable(uart_regs_t *uartx)
{
    uartx->isr &= ~UART_ISR_XMITIR_MASK;
}

/**
 * @brief Enable SIR receive mode.
 * @param uartx Valid UART register block pointer; must not be NULL.
 */
static inline void ll_uart_irda_rx_enable(uart_regs_t *uartx)
{
    uartx->isr |= UART_ISR_RCVEIR_MASK;
}

/**
 * @brief Disable SIR receive mode.
 * @param uartx Valid UART register block pointer; must not be NULL.
 */
static inline void ll_uart_irda_rx_disable(uart_regs_t *uartx)
{
    uartx->isr &= ~UART_ISR_RCVEIR_MASK;
}

/**
 * @brief Select the fixed 1.6 us SIR transmit pulse width.
 * @param uartx Valid UART register block pointer; must not be NULL.
 */
static inline void ll_uart_irda_fixed_pulse_enable(uart_regs_t *uartx)
{
    uartx->isr |= UART_ISR_XMODE_MASK;
}

/**
 * @brief Select the 3/16 bit-time SIR transmit pulse width.
 * @param uartx Valid UART register block pointer; must not be NULL.
 */
static inline void ll_uart_irda_fixed_pulse_disable(uart_regs_t *uartx)
{
    uartx->isr &= ~UART_ISR_XMODE_MASK;
}

/**
 * @brief Set the UART M register field.
 * @param uartx Valid UART register block pointer; must not be NULL.
 * @param m_value UMR.M field value.
 */
static inline void ll_uart_set_m_value(uart_regs_t *uartx, uint8_t m_value)
{
    uartx->umr = ((uint32_t)m_value << UART_UMR_M_SHIFT) & UART_UMR_M_MASK;
}

/**
 * @brief Read the UART M register field.
 * @param uartx Valid UART register block pointer; must not be NULL.
 * @return UMR.M field value.
 */
static inline uint8_t ll_uart_get_m_value(const uart_regs_t *uartx)
{
    return (uint8_t)((uartx->umr & UART_UMR_M_MASK) >> UART_UMR_M_SHIFT);
}

/**
 * @brief Set the UART add-cycle bitmap.
 * @param uartx Valid UART register block pointer; must not be NULL.
 * @param add_cycle_mask UACR.AC field value.
 */
static inline void ll_uart_set_add_cycle_mask(uart_regs_t *uartx, uint16_t add_cycle_mask)
{
    uartx->uacr = ((uint32_t)add_cycle_mask << UART_UACR_AC_SHIFT) & UART_UACR_AC_MASK;
}

/**
 * @brief Read the UART add-cycle bitmap.
 * @param uartx Valid UART register block pointer; must not be NULL.
 * @return UACR.AC field value.
 */
static inline uint16_t ll_uart_get_add_cycle_mask(const uart_regs_t *uartx)
{
    return (uint16_t)((uartx->uacr & UART_UACR_AC_MASK) >> UART_UACR_AC_SHIFT);
}

/**
 * @brief Read the RX FIFO count.
 * @param uartx Valid UART register block pointer; must not be NULL.
 * @return Number of entries currently in the RX FIFO.
 */
static inline uint32_t ll_uart_get_rx_fifo_count(const uart_regs_t *uartx)
{
    return (uartx->urcr & UART_URCR_RCNT_MASK) >> UART_URCR_RCNT_SHIFT;
}

/**
 * @brief Read the TX FIFO count.
 * @param uartx Valid UART register block pointer; must not be NULL.
 * @return Number of entries currently in the TX FIFO.
 */
static inline uint32_t ll_uart_get_tx_fifo_count(const uart_regs_t *uartx)
{
    return (uartx->utcr & UART_UTCR_TCNT_MASK) >> UART_UTCR_TCNT_SHIFT;
}

#ifdef __cplusplus
}
#endif

#endif /* LL_UART_H */
