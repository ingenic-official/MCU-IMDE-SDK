/**
 * @file ll_can.h
 * @brief Inline low-level helpers for the G32S10 CAN FD register block.
 * @note LL APIs do not validate parameters. The caller must pass a valid
 *       can_regs_t instance and values within the ranges documented in each
 *       parameter description.
 * @note These inline helpers only perform direct register accesses. They may
 *       be called from interrupt context when the caller owns the target
 *       controller state. Calls that touch the same controller are not
 *       reentrant and must be serialized by the caller.
 */
#ifndef LL_CAN_H
#define LL_CAN_H

#include "can_regs.h"
#include "im_field.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ==========================================================================
 * MODE Register (0x00)
 * ========================================================================== */

/**
 * @brief Read raw MODE register value.
 * @param canx CAN register block pointer.
 * @return Raw CANMODE register value.
 */
static inline uint32_t ll_can_get_mode_raw(const can_regs_t *canx)
{
    return canx->mode;
}

/**
 * @brief Set the RXCNT4 field in the MODE register. Set to 1 to indicate that
 *        RX entry count is always 4 words.
 * @param canx CAN register block pointer.
 * @param val Value to write to RXCNT4 (1 bit).
 * @note  This register can only be modified in reset mode (RSTM=1).
 */
static inline void ll_can_set_rxcnt4(can_regs_t *canx, uint32_t val)
{
    canx->mode = im_field_write_32(canx->mode,
                                   CAN_MODE_RXCNT4_MASK,
                                   CAN_MODE_RXCNT4_SHIFT,
                                   val);
}

/**
 * @brief Read the RXCNT4 field from the MODE register.
 * @param canx CAN register block pointer.
 * @return RXCNT4 value (0 or 1).
 */
static inline uint32_t ll_can_get_rxcnt4(const can_regs_t *canx)
{
    return (canx->mode & CAN_MODE_RXCNT4_MASK) != 0U;
}

/**
 * @brief Enable TX auto request, Set TXAR to 1 to indicate that request a transmission
 *        when access the last valid CANTXDATA (decided by dlc, fd, rtr).
 * @param canx CAN register block pointer.
 * @note  This register can only be modified in reset mode (RSTM=1).
 */
static inline void ll_can_enable_tx_auto_request(can_regs_t *canx)
{
    canx->mode |= CAN_MODE_TX_AUTO_REQUEST_MASK;
}

/**
 * @brief Disable TX auto request.
 * @param canx CAN register block pointer.
 * @note  This register can only be modified in reset mode (RSTM=1).
 */
static inline void ll_can_disable_tx_auto_request(can_regs_t *canx)
{
    canx->mode &= ~CAN_MODE_TX_AUTO_REQUEST_MASK;
}

/**
 * @brief Enter sleep mode. Set the register to 1 to indicate that CAN
 *        Controller is going to enter the SLEEP mode.
 * @param canx CAN register block pointer.
 * @note  This register can only be modified in reset mode (RSTM=1).
 */
static inline void ll_can_enable_sleep(can_regs_t *canx)
{
    canx->mode |= CAN_MODE_SLEEP_MASK;
}

/**
 * @brief Exit sleep mode.
 * @param canx CAN register block pointer.
 * @note  This register can only be modified in reset mode (RSTM=1).
 */
static inline void ll_can_disable_sleep(can_regs_t *canx)
{
    canx->mode &= ~CAN_MODE_SLEEP_MASK;
}

/**
 * @brief Enable RX DMA. Set to 1 to enable RX DMA mode.
 * @param canx CAN register block pointer.
 * @note  This register can only be modified in reset mode (RSTM=1).
 */
static inline void ll_can_enable_dma(can_regs_t *canx)
{
    canx->mode |= CAN_MODE_DMA_MASK;
}

/**
 * @brief Disable RX DMA.
 * @param canx CAN register block pointer.
 * @note  This register can only be modified in reset mode (RSTM=1).
 */
static inline void ll_can_disable_dma(can_regs_t *canx)
{
    canx->mode &= ~CAN_MODE_DMA_MASK;
}

/**
 * @brief Enable CAN FD mode. Set to 1 to enable FD mode, able to receive
 *        and to transmit FD frames, as well as classical CAN frames.
 * @param canx CAN register block pointer.
 * @note  This register can only be modified in reset mode (RSTM=1).
 */
static inline void ll_can_enable_fd(can_regs_t *canx)
{
    canx->mode |= CAN_MODE_FD_MASK;
}

/**
 * @brief Disable CAN FD mode.
 * @param canx CAN register block pointer.
 * @note  This register can only be modified in reset mode (RSTM=1).
 */
static inline void ll_can_disable_fd(can_regs_t *canx)
{
    canx->mode &= ~CAN_MODE_FD_MASK;
}

/**
 * @brief Set the FD tolerant mode. FDTOL=1 and FDEN=0 enable FD tolerant mode.
 *        Support of the classical CAN frame format only, but not disturbing FD frames.
 *        FDTOL=0 and FDEN=0 only support the classical CAN frame and will
 *        disturbing FD frames.
 * @param canx CAN register block pointer.
 * @param val FD tolerance value (1 bit).
 * @note  This register can only be modified in reset mode (RSTM=1).
 */
static inline void ll_can_set_fd_tol(can_regs_t *canx, uint32_t val)
{
    canx->mode = im_field_write_32(canx->mode,
                                   CAN_MODE_FD_TOL_MASK,
                                   CAN_MODE_FD_TOL_SHIFT,
                                   val);
}

/**
 * @brief Set the protocol exception option enable. PTOEXC =1 enable the
 *        protocol exception option in FD mode.
 * @param canx CAN register block pointer.
 * @param val Protocol exception value (1 bit).
 * @note  This register can only be modified in reset mode (RSTM=1).
 */
static inline void ll_can_set_protocol_exception(can_regs_t *canx, uint32_t val)
{
    canx->mode = im_field_write_32(canx->mode,
                                   CAN_MODE_PROT_EXCP_MASK,
                                   CAN_MODE_PROT_EXCP_SHIFT,
                                   val);
}

/**
 * @brief Enable error auto recovery. ERAR=1 enables automatic bus-off recovery.
 * @param canx CAN register block pointer.
 * @note  This register can only be modified in reset mode (RSTM=1).
 */
static inline void ll_can_enable_auto_recovery(can_regs_t *canx)
{
    canx->mode |= CAN_MODE_AUTO_RECOVERY_MASK;
}

/**
 * @brief Disable error auto recovery.
 * @param canx CAN register block pointer.
 * @note  This register can only be modified in reset mode (RSTM=1).
 */
static inline void ll_can_disable_auto_recovery(can_regs_t *canx)
{
    canx->mode &= ~CAN_MODE_AUTO_RECOVERY_MASK;
}

/**
 * @brief Enable self-test mode. Set to 1 to enable self-test mode.
 *        When STE=1, the only difference from normal operation mode
 *        is that all ACK errors are ignored.
 * @param canx CAN register block pointer.
 * @note  This register can only be modified in reset mode (RSTM=1).
 */
static inline void ll_can_enable_self_test(can_regs_t *canx)
{
    canx->mode |= CAN_MODE_SELF_TEST_MASK;
}

/**
 * @brief Disable self-test mode and enter normal operation mode.
 * @param canx CAN register block pointer.
 * @note  This register can only be modified in reset mode (RSTM=1).
 */
static inline void ll_can_disable_self_test(can_regs_t *canx)
{
    canx->mode &= ~CAN_MODE_SELF_TEST_MASK;
}

/**
 * @brief Enter listen-only mode. The CAN controller will only perform
 *        receiver functions and does not engage any transmission
 *        including ACK signaling.
 * @param canx CAN register block pointer.
 * @note  This register can only be modified in reset mode (RSTM=1).
 */
static inline void ll_can_enable_listen_only(can_regs_t *canx)
{
    canx->mode |= CAN_MODE_LISTEN_ONLY_MASK;
}

/**
 * @brief Disable listen-only mode and enter normal operation mode.
 * @param canx CAN register block pointer.
 * @note  This register can only be modified in reset mode (RSTM=1).
 */
static inline void ll_can_disable_listen_only(can_regs_t *canx)
{
    canx->mode &= ~CAN_MODE_LISTEN_ONLY_MASK;
}

/**
 * @brief Enter reset mode. RSTM=1 will force the CAN Controller into reset mode
 *        regardless of other setting, and will initialize all state machine.
 * @param canx CAN register block pointer.
 * @note  RSTM must be cleared to 0 to allow the controller into normal operation.
 */
static inline void ll_can_enter_reset(can_regs_t *canx)
{
    canx->mode |= CAN_MODE_RESET_MASK;
}

/**
 * @brief Exit reset mode.
 * @param canx CAN register block pointer.
 */
static inline void ll_can_exit_reset(can_regs_t *canx)
{
    canx->mode &= ~CAN_MODE_RESET_MASK;
}

/**
 * @brief Get current reset mode status.
 * @param canx CAN register block pointer.
 * @return 1 when in reset mode.
 */
static inline uint32_t ll_can_get_reset(const can_regs_t *canx)
{
    return (canx->mode & CAN_MODE_RESET_MASK) != 0U;
}

/* ==========================================================================
 * CMD Register (0x04)
 * ========================================================================== */

/**
 * @brief Clear the TX buffer. Set this bit to 1 will cancel the unexecuted
 *        Transmit Request (TR) command and release the transmit buffer for
 *        any message revision.
 * @param canx CAN register block pointer.
 */
static inline void ll_can_clear_tx_buf(can_regs_t *canx)
{
    canx->cmd = CAN_CMD_CLEAR_TX_BUF_MASK;
}

/**
 * @brief Request transmission of an overload frame. Set this bit to 1 will
 *        request transmitting an overload frame.
 * @param canx CAN register block pointer.
 */
static inline void ll_can_overload_frame_req(can_regs_t *canx)
{
    canx->cmd = CAN_CMD_OVERLOAD_REQ_MASK;
}

/**
 * @brief Trigger a self receive request. Set this bit to 1 will result a message
 *        transmitted and received simultaneously.
 * @param canx CAN register block pointer.
 */
static inline void ll_can_self_rx_req(can_regs_t *canx)
{
    canx->cmd = CAN_CMD_SELF_RX_REQ_MASK;
}

/**
 * @brief Clear the data overrun status bit.
 * @param canx CAN register block pointer.
 */
static inline void ll_can_clear_overrun(can_regs_t *canx)
{
    canx->cmd = CAN_CMD_CLEAR_OVERRUN_MASK;
}

/**
 * @brief Release the memory space in the RX-FIFO.
 * @param canx CAN register block pointer.
 */
static inline void ll_can_release_rx_buf(can_regs_t *canx)
{
    canx->cmd = CAN_CMD_RELEASE_RX_BUF_MASK;
}

/**
 * @brief Clear TX buffer and release RX buffer in one command write.
 * @param canx CAN register block pointer.
 */
static inline void ll_can_clear_tx_and_release_rx(can_regs_t *canx)
{
    canx->cmd = CAN_CMD_CLEAR_TX_BUF_MASK | CAN_CMD_RELEASE_RX_BUF_MASK;
}

/**
 * @brief Abort the current transmission. Set to 1 to abort any pending
 *        transmission request.
 * @param canx CAN register block pointer.
 */
static inline void ll_can_abort_tx(can_regs_t *canx)
{
    canx->cmd = CAN_CMD_ABORT_TX_MASK;
}

/**
 * @brief Start transmitting the message in the transmit buffer. Set to 1
 *        will start the transmit process of the message in the transmit buffer.
 * @param canx CAN register block pointer.
 */
static inline void ll_can_tx_req(can_regs_t *canx)
{
    canx->cmd = CAN_CMD_TX_REQ_MASK;
}

/* ==========================================================================
 * STAT Register (0x08)
 * ========================================================================== */

/**
 * @brief Read raw STAT register value.
 * @param canx CAN register block pointer.
 * @return Raw CANSTAT register value.
 */
static inline uint32_t ll_can_get_stat_raw(const can_regs_t *canx)
{
    return canx->stat;
}

/**
 * @brief Get TX buffer free status.
 * @param canx CAN register block pointer.
 * @return 1 indicates transmit buffer is free and a new message can be
 *         written.
 */
static inline uint32_t ll_can_get_tx_free(const can_regs_t *canx)
{
    return (canx->stat & CAN_STAT_TX_FREE_MASK) != 0U;
}

/**
 * @brief Get bus-off status.
 * @param canx CAN register block pointer.
 * @return 1 indicates the CAN controller is in the Bus Off State.
 *         0 indicates the CAN controller is involved in bus activities.
 */
static inline uint32_t ll_can_get_bus_off(const can_regs_t *canx)
{
    return (canx->stat & CAN_STAT_BUS_OFF_MASK) != 0U;
}

/**
 * @brief Get error state.
 * @param canx CAN register block pointer.
 * @return 1 indicates at least one of the error counters has reached or exceeded
 *         the warning limit defined by the CANEWLR.
 *         0 indicates warning limits are not exceeded.
 */
static inline uint32_t ll_can_get_error_state(const can_regs_t *canx)
{
    return (canx->stat & CAN_STAT_ERROR_STATE_MASK) != 0U;
}

/**
 * @brief Get controller transmit status.
 * @param canx CAN register block pointer.
 * @return 1 indicates a transmission is in progress.
 */
static inline uint32_t ll_can_get_tx_state(const can_regs_t *canx)
{
    return (canx->stat & CAN_STAT_TX_STATE_MASK) != 0U;
}

/**
 * @brief Get controller receive status.
 * @param canx CAN register block pointer.
 * @return 1 indicates a reception is in progress.
 */
static inline uint32_t ll_can_get_rx_state(const can_regs_t *canx)
{
    return (canx->stat & CAN_STAT_RX_STATE_MASK) != 0U;
}

/**
 * @brief Get TX complete status.
 * @param canx CAN register block pointer.
 * @return 1 indicates that the last transmission completed successfully.
 */
static inline uint32_t ll_can_get_tx_complete(const can_regs_t *canx)
{
    return (canx->stat & CAN_STAT_TX_COMPLETE_MASK) != 0U;
}

/**
 * @brief Get TX buffer status.
 * @param canx CAN register block pointer.
 * @return 1 indicates the TX buffer is free to write a new message.
 */
static inline uint32_t ll_can_get_tx_buffer_status(const can_regs_t *canx)
{
    return (canx->stat & CAN_STAT_TX_BUF_STATUS_MASK) != 0U;
}

/**
 * @brief Get data overrun status.
 * @param canx CAN register block pointer.
 * @return 1 indicates a received message was lost due to RX FIFO overrun.
 */
static inline uint32_t ll_can_get_overrun(const can_regs_t *canx)
{
    return (canx->stat & CAN_STAT_OVERRUN_MASK) != 0U;
}

/**
 * @brief Get RX buffer status.
 * @param canx CAN register block pointer.
 * @return 1 indicates one or more valid messages are available in the RX FIFO.
 */
static inline uint32_t ll_can_get_rx_buffer_status(const can_regs_t *canx)
{
    return (canx->stat & CAN_STAT_RX_BUF_STATUS_MASK) != 0U;
}

/* ==========================================================================
 * INT Register (0x0C)
 *
 * Layout: bits 27:16 = IRQ enable (R/W), bits 11:0 = IRQ flags (read-to-clear)
 * ========================================================================== */

/**
 * @brief Set the IRQ enable mask.
 * @param canx CAN register block pointer.
 * @param mask 12-bit IRQ enable mask. Each bit enables the corresponding
 *             interrupt source. The value is shifted to bits 27:16.
 */
static inline void ll_can_set_all_irq_en(can_regs_t *canx, uint32_t mask)
{
    canx->intr = (mask << CAN_INT_ENABLE_SHIFT) & CAN_INT_ENABLE_MASK;
}

/**
 * @brief Read raw IRQ register value and clear read-to-clear IRQ flags.
 * @param canx CAN register block pointer.
 * @return Raw CANINT register value.
 * @note CANINT flag bits are read-to-clear. Call this once at IRQ entry and
 *       decode the returned snapshot instead of reading CANINT again.
 */
static inline uint32_t ll_can_read_and_clear_irq_status(const can_regs_t *canx)
{
    return canx->intr;
}

/**
 * @brief Decode enabled pending IRQ events from a raw CANINT value.
 * @param irq_status Raw CANINT register value.
 * @return 12-bit mask of pending and enabled IRQ events.
 */
static inline uint32_t ll_can_decode_irq_events(uint32_t irq_status)
{
    return (irq_status & CAN_INT_FLAGS_MASK) &
           ((irq_status & CAN_INT_ENABLE_MASK) >> CAN_INT_ENABLE_SHIFT);
}

/* ==========================================================================
 * BTR Register (0x10) — Bit Timing (Arbitration)
 * ========================================================================== */

/**
 * @brief Read raw BTR register value.
 * @param canx CAN register block pointer.
 * @return Raw CANBTR register value.
 */
static inline uint32_t ll_can_get_btr_raw(const can_regs_t *canx)
{
    return canx->btr;
}

/**
 * @brief Set the sample method (SAW) bit. Set to 1 will use triple-sampling method.
 *        Set to 0 will use single-sampling method.
 * @param canx CAN register block pointer.
 * @param val SAW value (1 bit).
 */
static inline void ll_can_set_saw(can_regs_t *canx, uint32_t val)
{
    canx->btr = im_field_write_32(canx->btr,
                                  CAN_BTR_SAW_MASK,
                                  CAN_BTR_SAW_SHIFT,
                                  val);
}

/**
 * @brief Set TSEG2[2-0] which defines the bit time component 2.
 * @param canx CAN register block pointer.
 * @param val TSEG2 value (3 bits).
 * @note  TSEG2 = TSEG2[2-0] + 1.
 */
static inline void ll_can_set_tseg2(can_regs_t *canx, uint32_t val)
{
    canx->btr = im_field_write_32(canx->btr,
                                  CAN_BTR_TSEG2_MASK,
                                  CAN_BTR_TSEG2_SHIFT,
                                  val);
}

/**
 * @brief Set TSEG1[3-0] which defines the bit time component 1.
 * @param canx CAN register block pointer.
 * @param val TSEG1 value (4 bits).
 * @note  TSEG1 = TSEG1[3-0] + 1.
 */
static inline void ll_can_set_tseg1(can_regs_t *canx, uint32_t val)
{
    canx->btr = im_field_write_32(canx->btr,
                                  CAN_BTR_TSEG1_MASK,
                                  CAN_BTR_TSEG1_SHIFT,
                                  val);
}

/**
 * @brief Set SJW[1-0], arbitration phase synchronization jump width.
 *        SJW[1-0]+1 is used to set the maximum allowed delay segment in
 *        TQCLK period.
 * @param canx CAN register block pointer.
 * @param val SJW value (2 bits).
 */
static inline void ll_can_set_sjw(can_regs_t *canx, uint32_t val)
{
    canx->btr = im_field_write_32(canx->btr,
                                  CAN_BTR_SJW_MASK,
                                  CAN_BTR_SJW_SHIFT,
                                  val);
}

/**
 * @brief Set CANCS[5-0] which defines the CAN Controller Clock.
 * @param canx CAN register block pointer.
 * @param val Prescaler value (6 bits).
 * @note  CAN controller clock TQCLK = CANCLK/(CANCS[5-0]+1).
 */
static inline void ll_can_set_cancs(can_regs_t *canx, uint32_t val)
{
    canx->btr = im_field_write_32(canx->btr,
                                  CAN_BTR_CANCS_MASK,
                                  CAN_BTR_CANCS_SHIFT,
                                  val);
}

/* ==========================================================================
 * FDTR Register (0x14) — Bit Timing (Data Phase / FD)
 * ========================================================================== */

/**
 * @brief Set the software transmitter delay compensation(SW_SSP). Set to 0, the
 *        mechanism calculates the transceiver's loop delay time and
 *        compensate the delay time for comparing the tx_o and rx_i automatically.
 *        Set to 1, the transmitter delay compensation SSP_SEL[2-0] is according to
 *        software programmed.
 * @param canx CAN register block pointer.
 * @param val Software SSP value (1 bit).
 */
static inline void ll_can_set_fd_sw_ssp(can_regs_t *canx, uint32_t val)
{
    canx->fdtr = im_field_write_32(canx->fdtr,
                                   CAN_FDTR_SW_SSP_MASK,
                                   CAN_FDTR_SW_SSP_SHIFT,
                                   val);
}

/**
 * @brief Set the transmitter delay compensation value(SSP_SEL[2-0]). If SW_SSP=0,
 *        SSP_SEL[2-0] is a read-only register, and reading the SSP_SEL[2-0]
 *        is the transmitter delay compensation value that calculated by hardware mechanism.
 *        If SW_SSP=1, software must configure an accurate loop delay by
 *        setting this register. Details can be found in the spec book.
 * @param canx CAN register block pointer.
 * @param val SSP select value (3 bits).
 */
static inline void ll_can_set_fd_ssp_sel(can_regs_t *canx, uint32_t val)
{
    canx->fdtr = im_field_write_32(canx->fdtr,
                                   CAN_FDTR_SSP_SEL_MASK,
                                   CAN_FDTR_SSP_SEL_SHIFT,
                                   val);
}

/**
 * @brief Set data phase time segment 2 (FDTSEG2[2-0]) which defines the bit time component 2.
 * @param canx CAN register block pointer.
 * @param val FDTSEG2 value (3 bits).
 * @note  TSEG2 = FDTSEG2[2-0] + 1.
 */
static inline void ll_can_set_fdtseg2(can_regs_t *canx, uint32_t val)
{
    canx->fdtr = im_field_write_32(canx->fdtr,
                                   CAN_FDTR_FDTSEG2_MASK,
                                   CAN_FDTR_FDTSEG2_SHIFT,
                                   val);
}

/**
 * @brief Set data phase time segment 1 (FDTSEG1[3-0]) which defines the bit time component 1.
 * @param canx CAN register block pointer.
 * @param val FDTSEG1 value (4 bits).
 * @note  TSEG1 = FDTSEG1[3-0] + 1.
 */
static inline void ll_can_set_fdtseg1(can_regs_t *canx, uint32_t val)
{
    canx->fdtr = im_field_write_32(canx->fdtr,
                                   CAN_FDTR_FDTSEG1_MASK,
                                   CAN_FDTR_FDTSEG1_SHIFT,
                                   val);
}

/**
 * @brief Set data phase synchronization jump width (FDSJW[1-0]). FDSJW[1-0]+1 is
 *        used to set the maximum allowed delay segment in FDTQCLK period.
 * @param canx CAN register block pointer.
 * @param val FDSJW value (2 bits).
 */
static inline void ll_can_set_fdsjw(can_regs_t *canx, uint32_t val)
{
    canx->fdtr = im_field_write_32(canx->fdtr,
                                   CAN_FDTR_FDSJW_MASK,
                                   CAN_FDTR_FDSJW_SHIFT,
                                   val);
}

/**
 * @brief Set CANFDCS[5-0] defines the CAN Controller Clock in FD data phase.
 *        The CAN controller clock FDTQCLK = CANCLK/(CANFDCS[5-0]+1).
 * @param canx CAN register block pointer.
 * @param val Prescaler value (6 bits).
 */
static inline void ll_can_set_canfdcs(can_regs_t *canx, uint32_t val)
{
    canx->fdtr = im_field_write_32(canx->fdtr,
                                   CAN_FDTR_CANFDCS_MASK,
                                   CAN_FDTR_CANFDCS_SHIFT,
                                   val);
}

/* ==========================================================================
 * FLT Register (0x18) — Filter Control
 * ========================================================================== */

/**
 * @brief Read raw FLT register value.
 * @param canx CAN register block pointer.
 * @return Raw CANFLT register value.
 */
static inline uint32_t ll_can_get_flt_raw(const can_regs_t *canx)
{
    return canx->flt;
}

/**
 * @brief Read ALC registers, which report arbitration lost capture position.
 * @param canx CAN register block pointer.
 * @return Arbitration lost bit position (5 bits).
 */
static inline uint32_t ll_can_get_arb_lost_capture(const can_regs_t *canx)
{
    return im_field_read_32(canx->flt,
                            CAN_FLT_ARB_LOST_CAPTURE_MASK,
                            CAN_FLT_ARB_LOST_CAPTURE_SHIFT);
}

/**
 * @brief Read filter match status.
 * @param canx CAN register block pointer.
 * @return 4-bit mask indicating which filters matched the last received frame.
 */
static inline uint32_t ll_can_get_filter_match(const can_regs_t *canx)
{
    return im_field_read_32(canx->flt,
                            CAN_FLT_FILTER_MATCH_MASK,
                            CAN_FLT_FILTER_MATCH_SHIFT);
}

/**
 * @brief Set the filter status for all 4 filters.
 * @param canx CAN register block pointer.
 * @param mask 4-bit enable mask.
 */
static inline void ll_can_set_filter_en(can_regs_t *canx, uint32_t mask)
{
    canx->flt = im_field_write_32(canx->flt,
                                  CAN_FLT_FILTER_EN_MASK,
                                  CAN_FLT_FILTER_EN_SHIFT,
                                  mask);
}

/**
 * @brief Enable a specific acceptance filter.
 * @param canx CAN register block pointer.
 * @param index Filter index, MUST be in [0, 3].
 * @note Caller must ensure 0 <= index <= 3, or adjacent fields in flt
 *       (arbitration lost capture, filter match status) will be corrupted.
 */
static inline void ll_can_enable_filter(can_regs_t *canx, uint32_t index)
{
    canx->flt |= ((uint32_t)(1UL << (CAN_FLT_FILTER_EN_SHIFT + index)));
}

/**
 * @brief Disable a specific acceptance filter.
 * @param canx CAN register block pointer.
 * @param index Filter index, MUST be in [0, 3].
 * @note Caller must ensure 0 <= index <= 3, or adjacent fields in flt
 *       (arbitration lost capture, filter match status) will be corrupted.
 */
static inline void ll_can_disable_filter(can_regs_t *canx, uint32_t index)
{
    canx->flt &= ~((uint32_t)(1UL << (CAN_FLT_FILTER_EN_SHIFT + index)));
}

/* ==========================================================================
 * AF[n] Acceptance Filter
 * ========================================================================== */

/**
 * @brief Set the acceptance filter identifier.
 * @param canx CAN register block pointer.
 * @param index Filter index, MUST be in [0, 3].
 * @param id Filter id value (29 bits).
 * @note Caller must ensure 0 <= index <= 3, otherwise array out-of-bounds
 *       access (undefined behavior). The register can only be modified in the
 *       reset mode, and appear as read-only in normal operating mode.
 */
static inline void ll_can_set_filter_id(can_regs_t *canx, uint32_t index, uint32_t id)
{
    canx->af[index].id = id & CAN_AF_ID_MASK;
}

/**
 * @brief Read the acceptance filter identifier.
 * @param canx CAN register block pointer.
 * @param index Filter index, MUST be in [0, 3].
 * @return Filter id value.
 * @note Caller must ensure 0 <= index <= 3, otherwise array out-of-bounds
 *       access (undefined behavior).
 */
static inline uint32_t ll_can_get_filter_id(const can_regs_t *canx, uint32_t index)
{
    return canx->af[index].id & CAN_AF_ID_MASK;
}

/**
 * @brief Set the acceptance filter mask.
 * @param canx CAN register block pointer.
 * @param index Filter index, MUST be in [0, 3].
 * @param mask Filter mask value (29 bits).
 * @note Caller must ensure 0 <= index <= 3, otherwise array out-of-bounds
 *       access (undefined behavior). The register can only be modified in the
 *       reset mode, and appear as read-only in normal operating mode.
 */
static inline void ll_can_set_filter_mask(can_regs_t *canx, uint32_t index, uint32_t mask)
{
    canx->af[index].mk = mask & CAN_AF_MK_MASK;
}

/**
 * @brief Read the acceptance filter mask.
 * @param canx CAN register block pointer.
 * @param index Filter index, MUST be in [0, 3].
 * @return Filter mask value.
 * @note Caller must ensure 0 <= index <= 3, otherwise array out-of-bounds
 *       access (undefined behavior).
 */
static inline uint32_t ll_can_get_filter_mask(const can_regs_t *canx, uint32_t index)
{
    return canx->af[index].mk & CAN_AF_MK_MASK;
}

/* ==========================================================================
 * ERR Register (0x1C) — Error
 * ========================================================================== */

/**
 * @brief Read raw ERR register value.
 * @param canx CAN register block pointer.
 * @return Raw CANERR register value.
 */
static inline uint32_t ll_can_get_err_raw(const can_regs_t *canx)
{
    return canx->err;
}

/**
 * @brief Set the TX error counter.
 * @param canx CAN register block pointer.
 * @param val TX error counter value (8 bits).
 * @note  These bits denote transmit error count and are modifiable only in reset mode.
 *        They appear as read-only in normal operating mode.
 */
static inline void ll_can_set_tx_err_cnt(can_regs_t *canx, uint32_t val)
{
    canx->err = im_field_write_32(canx->err,
                                  CAN_ERR_TX_ERR_CNT_MASK,
                                  CAN_ERR_TX_ERR_CNT_SHIFT,
                                  val);
}

/**
 * @brief Read the TX error counter.
 * @param canx CAN register block pointer.
 * @return TX error counter value.
 */
static inline uint32_t ll_can_get_tx_err_cnt(const can_regs_t *canx)
{
    return im_field_read_32(canx->err,
                            CAN_ERR_TX_ERR_CNT_MASK,
                            CAN_ERR_TX_ERR_CNT_SHIFT);
}

/**
 * @brief Set the RX error counter.
 * @param canx CAN register block pointer.
 * @param val RX error counter value (8 bits).
 * @note  These bits denote receive error count and are modifiable only in reset mode.
 *        They appear as read-only in normal operating mode.
 */
static inline void ll_can_set_rx_err_cnt(can_regs_t *canx, uint32_t val)
{
    canx->err = im_field_write_32(canx->err,
                                  CAN_ERR_RX_ERR_CNT_MASK,
                                  CAN_ERR_RX_ERR_CNT_SHIFT,
                                  val);
}

/**
 * @brief Read the RX error counter.
 * @param canx CAN register block pointer.
 * @return RX error counter value.
 */
static inline uint32_t ll_can_get_rx_err_cnt(const can_regs_t *canx)
{
    return im_field_read_32(canx->err,
                            CAN_ERR_RX_ERR_CNT_MASK,
                            CAN_ERR_RX_ERR_CNT_SHIFT);
}

/**
 * @brief Set the error warning limit.
 * @param canx CAN register block pointer.
 * @param val Error warning limit value (8 bits).
 * @note  These bits denote error warning limit and are modifiable only in reset mode.
 *        They appear as read-only in normal operating mode.
 *        The error warning limit value is default to 0x60 after hardware reset.
 */
static inline void ll_can_set_err_limit(can_regs_t *canx, uint32_t val)
{
    canx->err = im_field_write_32(canx->err,
                                  CAN_ERR_ERR_LIMIT_MASK,
                                  CAN_ERR_ERR_LIMIT_SHIFT,
                                  val);
}

/**
 * @brief Clear TX/RX error counters and set the error warning limit.
 * @param canx CAN register block pointer.
 * @param error_limit Error warning limit value (8 bits).
 */
static inline void ll_can_reset_error_state(can_regs_t *canx, uint32_t error_limit)
{
    canx->err = (error_limit << CAN_ERR_ERR_LIMIT_SHIFT) & CAN_ERR_ERR_LIMIT_MASK;
}

/**
 * @brief Read the error warning limit.
 * @param canx CAN register block pointer.
 * @return Error warning limit value.
 */
static inline uint32_t ll_can_get_err_limit(const can_regs_t *canx)
{
    return im_field_read_32(canx->err,
                            CAN_ERR_ERR_LIMIT_MASK,
                            CAN_ERR_ERR_LIMIT_SHIFT);
}

/**
 * @brief Read the error code.
 * @param canx CAN register block pointer.
 * @return Error code (2 bits).
 */
static inline uint32_t ll_can_get_err_code(const can_regs_t *canx)
{
    return im_field_read_32(canx->err,
                            CAN_ERR_ERR_CODE_MASK,
                            CAN_ERR_ERR_CODE_SHIFT);
}

/**
 * @brief Read the error direction.
 * @param canx CAN register block pointer.
 * @return DIR=0 means error occurred during transmission,
 *         DIR=1 means error occurred during reception.
 */
static inline uint32_t ll_can_get_err_dir(const can_regs_t *canx)
{
    return im_field_read_32(canx->err,
                            CAN_ERR_ERR_DIR_MASK,
                            CAN_ERR_ERR_DIR_SHIFT);
}

/**
 * @brief Read the error segments which show error locations.
 * @param canx CAN register block pointer.
 * @return Error segment code (5 bits).
 */
static inline uint32_t ll_can_get_err_seg(const can_regs_t *canx)
{
    return im_field_read_32(canx->err,
                            CAN_ERR_ERR_SEG_MASK,
                            CAN_ERR_ERR_SEG_SHIFT);
}

/* ==========================================================================
 * TX Frame Registers — tfir (0x40), txid (0x44), txdata (0x48)
 * ========================================================================== */

/**
 * @brief Get the DMA-visible TX frame register window address.
 * @param canx CAN register block pointer.
 * @return Address of CANTFIR; CANTXID and CANTXDATA follow it contiguously.
 */
static inline uintptr_t ll_can_get_tx_frame_buffer_addr(can_regs_t *canx)
{
    return (uintptr_t)&canx->tfir;
}

/**
 * @brief Read raw TX frame information register.
 * @param canx CAN register block pointer.
 * @return Raw CANTFIR register value.
 */
static inline uint32_t ll_can_get_tx_frame_info(const can_regs_t *canx)
{
    return canx->tfir;
}

/**
 * @brief Read raw TX identifier register.
 * @param canx CAN register block pointer.
 * @return Raw CANTXID register value.
 */
static inline uint32_t ll_can_get_tx_id(const can_regs_t *canx)
{
    return canx->txid;
}

/**
 * @brief Set the TX frame format.
 * @param canx CAN register block pointer.
 * @param val 1 indicates Extended format frame, 0 for Standard format frame.
 */
static inline void ll_can_set_tx_frame_format(can_regs_t *canx, uint32_t val)
{
    canx->tfir = im_field_write_32(canx->tfir,
                                   CAN_TFIR_FRAME_FORMAT_MASK,
                                   CAN_TFIR_FRAME_FORMAT_SHIFT,
                                   val);
}

/**
 * @brief Set the TX remote frame request bit.
 * @param canx CAN register block pointer.
 * @param val 1 for remote frame, 0 for regular data frame.
 */
static inline void ll_can_set_tx_remote_frame(can_regs_t *canx, uint32_t val)
{
    canx->tfir = im_field_write_32(canx->tfir,
                                   CAN_TFIR_REMOTE_FRAME_MASK,
                                   CAN_TFIR_REMOTE_FRAME_SHIFT,
                                   val);
}

/**
 * @brief Set the TX CAN FD format bit.
 * @param canx CAN register block pointer.
 * @param val 1 for FD frame, 0 for classic CAN frame.
 */
static inline void ll_can_set_tx_fd(can_regs_t *canx, uint32_t val)
{
    canx->tfir = im_field_write_32(canx->tfir,
                                   CAN_TFIR_FD_MASK,
                                   CAN_TFIR_FD_SHIFT,
                                   val);
}

/**
 * @brief Set the TX bit rate switch bit.
 * @param canx CAN register block pointer.
 * @param val 1 shall switch to the preconfigured data bit rate of the data phase.
 *            0 keep the nominal bit rate of the arbitration phase.
 */
static inline void ll_can_set_tx_brs(can_regs_t *canx, uint32_t val)
{
    canx->tfir = im_field_write_32(canx->tfir,
                                   CAN_TFIR_BRS_MASK,
                                   CAN_TFIR_BRS_SHIFT,
                                   val);
}

/**
 * @brief Set the TX data length code.
 * @param canx CAN register block pointer.
 * @param dlc DLC value (4 bits). Detailed table in spec book.
 */
static inline void ll_can_set_tx_dlc(can_regs_t *canx, uint32_t dlc)
{
    canx->tfir = im_field_write_32(canx->tfir,
                                   CAN_TFIR_DLC_MASK,
                                   CAN_TFIR_DLC_SHIFT,
                                   dlc);
}

/**
 * @brief Set the TX identifier.
 * @param canx CAN register block pointer.
 * @param id TX identifier value (up to 29 bits).
 * @note  For SFF ID, CANTXID[10:0] = ID[10:0], CANTXID[31:11] is not used.
 *        For EFF ID, CANTXID[28:0] = ID[28:0], CANTXID[31:29] is not used.
 */
static inline void ll_can_set_tx_id(can_regs_t *canx, uint32_t id)
{
    canx->txid = id & CAN_TXID_MASK;
}

/**
 * @brief Write one word of TX data.
 * @param canx CAN register block pointer.
 * @param index TX data word index, MUST be in [0, 15].
 * @param val 32-bit data word to write.
 * @note Caller must ensure 0 <= index <= 15, otherwise array out-of-bounds
 *       access (undefined behavior). Safe to call from ISR context.
 */
static inline void ll_can_set_tx_data(can_regs_t *canx, uint32_t index, uint32_t val)
{
    canx->txdata[index] = val;
}

/* ==========================================================================
 * RX Frame Registers — rfir (0x90), rxid (0x94), rxdata (0x98)
 * ========================================================================== */

/**
 * @brief Get the DMA-visible RX frame register window address.
 * @param canx CAN register block pointer.
 * @return Address of CANRFIR; CANRXID and CANRXDATA follow it contiguously.
 */
static inline uintptr_t ll_can_get_rx_frame_buffer_addr(const can_regs_t *canx)
{
    return (uintptr_t)&canx->rfir;
}

/**
 * @brief Read the matching filter index for the received frame.
 * @param canx CAN register block pointer.
 * @return Filter match index (4 bits). 1 indicates match while 0 indicates not match.
 */
static inline uint32_t ll_can_get_rx_filter(const can_regs_t *canx)
{
    return im_field_read_32(canx->rfir,
                            CAN_RFIR_RX_FILTER_MASK,
                            CAN_RFIR_RX_FILTER_SHIFT);
}

/**
 * @brief Read raw RX frame information register.
 * @param canx CAN register block pointer.
 * @return Raw CANRFIR register value.
 */
static inline uint32_t ll_can_get_rx_frame_info(const can_regs_t *canx)
{
    return canx->rfir;
}

/**
 * @brief Read the error state indicator of the received frame.
 * @param canx CAN register block pointer.
 * @return ESI bit (0 for error-active, 1 for error-passive).
 */
static inline uint32_t ll_can_get_rx_esi(const can_regs_t *canx)
{
    return (canx->rfir & CAN_RFIR_ESI_MASK) != 0U;
}

/**
 * @brief Read the frame format of the received frame.
 * @param canx CAN register block pointer.
 * @return 1 for extended id, 0 for standard id.
 */
static inline uint32_t ll_can_get_frame_format(const can_regs_t *canx)
{
    return (canx->rfir & CAN_RFIR_FRAME_FORMAT_MASK) != 0U;
}

/**
 * @brief Read the remote frame transmission request bit.
 * @param canx CAN register block pointer.
 * @return 1 for remote frame, 0 for regular data frame.
 */
static inline uint32_t ll_can_get_remote_frame_trans_req(const can_regs_t *canx)
{
    return (canx->rfir & CAN_RFIR_REMOTE_FRAME_TRANS_REQ_MASK) != 0U;
}

/**
 * @brief Read the FD format bit of the received frame.
 * @param canx CAN register block pointer.
 * @return 1 for FD frame, 0 for classic CAN frame.
 */
static inline uint32_t ll_can_get_fd_format(const can_regs_t *canx)
{
    return (canx->rfir & CAN_RFIR_FD_FORMAT_MASK) != 0U;
}

/**
 * @brief Read the bit rate switch bit of the received frame.
 * @param canx CAN register block pointer.
 * @return 1 shall switch to the preconfigured data bit rate of the data phase.
 *         0 keep the nominal bit rate of the arbitration phase.
 */
static inline uint32_t ll_can_get_rx_brs(const can_regs_t *canx)
{
    return (canx->rfir & CAN_RFIR_BRS_MASK) != 0U;
}

/**
 * @brief Read the DLC of the received frame.
 * @param canx CAN register block pointer.
 * @return DLC value (4 bits).
 */
static inline uint32_t ll_can_get_rx_dlc(const can_regs_t *canx)
{
    return im_field_read_32(canx->rfir,
                            CAN_RFIR_DLC_MASK,
                            CAN_RFIR_DLC_SHIFT);
}

/**
 * @brief Read the received frame identifier.
 * @param canx CAN register block pointer.
 * @return RX identifier value.
 * @note   For SFF ID, CANRXID[10:0] = ID[10:0], CANRXID[31:11] is not used.
 *         For EFF ID, CANRXID[28:0] = ID[28:0], CANRXID[31:29] is not used.
 */
static inline uint32_t ll_can_get_rx_id(const can_regs_t *canx)
{
    return canx->rxid & CAN_RXID_MASK;
}

/**
 * @brief Read one word of received data.
 * @param canx CAN register block pointer.
 * @param index RX data word index, MUST be in [0, 15].
 * @return 32-bit data word.
 * @note Caller must ensure 0 <= index <= 15, otherwise array out-of-bounds
 *       access (undefined behavior). Safe to call from ISR context.
 */
static inline uint32_t ll_can_get_rx_data(const can_regs_t *canx, uint32_t index)
{
    return canx->rxdata[index];
}

/* ==========================================================================
 * SL Register (0xFC) — Self-Loop
 * ========================================================================== */

/**
 * @brief Read raw SL register value.
 * @param canx CAN register block pointer.
 * @return Raw CANSL register value.
 */
static inline uint32_t ll_can_get_sl_raw(const can_regs_t *canx)
{
    return canx->sl;
}

/**
 * @brief Set the IP reset bit.
 * @param canx CAN register block pointer.
 * @param val 1 to assert IP reset, the IP reset bit is self-cleared.
 * @note This bit can be programmed only when Self-Loop Security Key is unlocked
 *       in reset mode (RSTM=1).
 *       Asserting IP reset (val = 1) resets the entire CAN controller:
 *       all register values (baud rate, filters, interrupt enables, etc.)
 *       are lost. After de-asserting reset, the full initialization sequence
 *       must be re-applied. No CAN TX/RX activity should occur during reset.
 */
static inline void ll_can_set_ip_reset(can_regs_t *canx, uint32_t val)
{
    canx->sl = im_field_write_32(canx->sl,
                                 CAN_SL_IP_RESET_MASK,
                                 CAN_SL_IP_RESET_SHIFT,
                                 val);
}

/**
 * @brief Set the TX off bit (disable the TX path).
 * @param canx CAN register block pointer.
 * @note Can be programmed when self-Loop security key is unlocked and RSTM = 1.
 *       Set to 1 to force tx_o always output logical high to CAN transceiver.
 *       Set to 0 for normal tx_o output to CAN transceiver.
 */
static inline void ll_can_set_tx_off(can_regs_t *canx, uint32_t val)
{
    canx->sl = im_field_write_32(canx->sl,
                                 CAN_SL_TX_OFF_MASK,
                                 CAN_SL_TX_OFF_SHIFT,
                                 val);
}

/**
 * @brief Read the TX off status.
 * @param canx CAN register block pointer.
 * @return Non-zero when the TX path is disabled.
 */
static inline uint32_t ll_can_get_tx_off(const can_regs_t *canx)
{
    return (canx->sl & CAN_SL_TX_OFF_MASK) != 0U;
}

/**
 * @brief Enable self-loop mode.
 * @param canx CAN register block pointer.
 * @note  Can be programmed when self-Loop security key is unlocked and RSTM = 1.
 */
static inline void ll_can_enable_selfloop(can_regs_t *canx)
{
    canx->sl |= CAN_SL_SELFLOOP_MASK;
}

/**
 * @brief Disable self-loop mode.
 * @param canx CAN register block pointer.
 * @note  Can be programmed when self-Loop security key is unlocked and RSTM = 1.
 */
static inline void ll_can_disable_selfloop(can_regs_t *canx)
{
    canx->sl &= ~CAN_SL_SELFLOOP_MASK;
}

/**
 * @brief Set the self-loop key value which is used to protect the CANSLEN.
 * @param canx CAN register block pointer.
 * @param key sl key value (4 bits).
 * @note  Writing 0x6 into CANSLKEY[3-0] can unlock the access of CANSLEN.
 */
static inline void ll_can_set_sl_key(can_regs_t *canx, uint32_t key)
{
    canx->sl = im_field_write_32(canx->sl,
                                 CAN_SL_KEY_MASK,
                                 CAN_SL_KEY_SHIFT,
                                 key);
}

#ifdef __cplusplus
}
#endif

#endif /* LL_CAN_H */
