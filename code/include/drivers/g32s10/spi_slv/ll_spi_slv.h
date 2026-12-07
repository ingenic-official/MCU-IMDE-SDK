/**
 * @file ll_spi_slv.h
 * @brief Inline low-level helpers for the G32S10 SPI_SLV register block.
 * @note LL APIs do not validate parameters. The caller must pass a valid
 *       spi_slv_regs_t instance and values within the documented field ranges.
 */
#ifndef LL_SPI_SLV_H
#define LL_SPI_SLV_H

#include "spi_slv_regs.h"
#include "im_field.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ==========================================================================
 * SSLVCTRL Register (0x00)
 * ========================================================================== */

/**
 * @brief Toggle SPI_SLV selection once through SSLVCTRL.SEL.
 * @param spi_slvx SPI_SLV register block pointer.
 * @note SSLVCTRL.SEL is a write-1 toggle bit. The default 0 keeps the current
 *       selection, which starts at the new SPI_SLV. Writing 1 once switches to
 *       the old SPI_SLV, and writing 1 again switches back to the new SPI_SLV.
 * @note After a toggle, subsequent SSLVCTRL writes must keep SEL as 0 unless
 *       another selection toggle is intended.
 */
static inline void ll_spi_slv_toggle_select(spi_slv_regs_t *spi_slvx)
{
    spi_slvx->sslvctrl |= SSLVCTRL_SEL_MASK;
}

/**
 * @brief Keep SPI_SLV selection unchanged by clearing SSLVCTRL.SEL.
 * @param spi_slvx SPI_SLV register block pointer.
 * @note Use this before later SSLVCTRL reconfiguration if SEL had been set, so
 *       the reconfiguration does not toggle between old and new SPI_SLV again.
 */
static inline void ll_spi_slv_keep_select(spi_slv_regs_t *spi_slvx)
{
    spi_slvx->sslvctrl &= ~SSLVCTRL_SEL_MASK;
}

/**
 * @brief Read the SSLVCTRL.SEL write-1 toggle bit.
 * @param spi_slvx SPI_SLV register block pointer.
 * @return 1 when SEL is still set in SSLVCTRL, otherwise 0.
 */
static inline uint32_t ll_spi_slv_check_select(const spi_slv_regs_t *spi_slvx)
{
    return (spi_slvx->sslvctrl & SSLVCTRL_SEL_MASK) != 0U;
}

/**
 * @brief Enable loopback mode.
 * @param spi_slvx SPI_SLV register block pointer.
 * @note In non-loopback mode, it should be set to 1 before initialization
 *       and cleared to 0 after initialization.
 * @note In loopback mode, since the slave cannot generate the clock and chip select signals
         on its own, they must be provided by the master. Therefore, loopback mode still requires
         configuring the master to receive or transmit the same amount of data to provide the
         corresponding clock and chip select signals.
 */
static inline void ll_spi_slv_enable_loop(spi_slv_regs_t *spi_slvx)
{
    spi_slvx->sslvctrl |= SSLVCTRL_LOOP_MASK;
}

/**
 * @brief Disable loopback mode.
 * @param spi_slvx SPI_SLV register block pointer.
 */
static inline void ll_spi_slv_disable_loop(spi_slv_regs_t *spi_slvx)
{
    spi_slvx->sslvctrl &= ~SSLVCTRL_LOOP_MASK;
}

/**
 * @brief Read loopback mode status.
 * @param spi_slvx SPI_SLV register block pointer.
 * @return 1 when loopback mode is enabled, otherwise 0.
 */
static inline uint32_t ll_spi_slv_get_loop_status(const spi_slv_regs_t *spi_slvx)
{
    return (spi_slvx->sslvctrl & SSLVCTRL_LOOP_MASK) != 0U;
}

/**
 * @brief Read SSLVCTRL[24:13] raw status bits.
 * @param spi_slvx SPI_SLV register block pointer.
 * @return Raw status bit mask using SSLVCTRL_* status masks.
 */
static inline uint32_t ll_spi_slv_get_raw_status(const spi_slv_regs_t *spi_slvx)
{
    return spi_slvx->sslvctrl & SSLVCTRL_STATUS_MASK;
}

/**
 * @brief Read the transmit read flag.
 * @param spi_slvx SPI_SLV register block pointer.
 * @return 1 when TX_RDFLAG is set, otherwise 0.
 */
static inline uint32_t ll_spi_slv_get_tx_rdflag(const spi_slv_regs_t *spi_slvx)
{
    return (spi_slvx->sslvctrl & SSLVCTRL_TX_RDFLAG_MASK) != 0U;
}

/**
 * @brief Read the transmit write flag.
 * @param spi_slvx SPI_SLV register block pointer.
 * @return 1 when TX_WRFLAG is set, otherwise 0.
 * @note When SSLVFLR[7：0]tx_unfill_data >SSLVTXC[7：0] tx_wrthr，set SSLVCTRL[23]tx_wrflag to 1,
 *       will trigger tx_dma_req.
 */
static inline uint32_t ll_spi_slv_get_tx_wrflag(const spi_slv_regs_t *spi_slvx)
{
    return (spi_slvx->sslvctrl & SSLVCTRL_TX_WRFLAG_MASK) != 0U;
}

/**
 * @brief Read the transmit read-empty error flag.
 * @param spi_slvx SPI_SLV register block pointer.
 * @return 1 when TX_RDEMPTY_ERR is set, otherwise 0.
 */
static inline uint32_t ll_spi_slv_get_tx_rdempty_err(const spi_slv_regs_t *spi_slvx)
{
    return (spi_slvx->sslvctrl & SSLVCTRL_TX_RDEMPTY_ERR_MASK) != 0U;
}

/**
 * @brief Read the transmit write-full error flag.
 * @param spi_slvx SPI_SLV register block pointer.
 * @return 1 when TX_WRFULL_ERR is set, otherwise 0.
 */
static inline uint32_t ll_spi_slv_get_tx_wrfull_err(const spi_slv_regs_t *spi_slvx)
{
    return (spi_slvx->sslvctrl & SSLVCTRL_TX_WRFULL_ERR_MASK) != 0U;
}

/**
 * @brief Read the transmit FIFO empty status.
 * @param spi_slvx SPI_SLV register block pointer.
 * @return 1 when TX FIFO is empty, otherwise 0.
 */
static inline uint32_t ll_spi_slv_get_tx_empty(const spi_slv_regs_t *spi_slvx)
{
    return (spi_slvx->sslvctrl & SSLVCTRL_TX_EMPTY_MASK) != 0U;
}

/**
 * @brief Read the transmit FIFO full status.
 * @param spi_slvx SPI_SLV register block pointer.
 * @return 1 when TX FIFO is full, otherwise 0.
 */
static inline uint32_t ll_spi_slv_get_tx_full(const spi_slv_regs_t *spi_slvx)
{
    return (spi_slvx->sslvctrl & SSLVCTRL_TX_FULL_MASK) != 0U;
}

/**
 * @brief Read the receive read-threshold flag.
 * @param spi_slvx SPI_SLV register block pointer.
 * @return 1 when RX_RDFLAG is set, otherwise 0.
 * @note When SSLVFLR[15：8]rx_fifo_data > SSLVRXC[15：8]rx_rdthr，set SSLVCTRL[18]rx_rdflag to 1,
 *       will trigger rx_dma_req.
 */
static inline uint32_t ll_spi_slv_get_rx_rdflag(const spi_slv_regs_t *spi_slvx)
{
    return (spi_slvx->sslvctrl & SSLVCTRL_RX_RDFLAG_MASK) != 0U;
}

/**
 * @brief Read the receive write flag.
 * @param spi_slvx SPI_SLV register block pointer.
 * @return 1 when RX_WRFLAG is set, otherwise 0.
 */
static inline uint32_t ll_spi_slv_get_rx_wrflag(const spi_slv_regs_t *spi_slvx)
{
    return (spi_slvx->sslvctrl & SSLVCTRL_RX_WRFLAG_MASK) != 0U;
}

/**
 * @brief Read the receive read-empty error flag.
 * @param spi_slvx SPI_SLV register block pointer.
 * @return 1 when RX_RDEMPTY_ERR is set, otherwise 0.
 */
static inline uint32_t ll_spi_slv_get_rx_rdempty_err(const spi_slv_regs_t *spi_slvx)
{
    return (spi_slvx->sslvctrl & SSLVCTRL_RX_RDEMPTY_ERR_MASK) != 0U;
}

/**
 * @brief Read the receive write-full error flag.
 * @param spi_slvx SPI_SLV register block pointer.
 * @return 1 when RX_WRFULL_ERR is set, otherwise 0.
 */
static inline uint32_t ll_spi_slv_get_rx_wrfull_err(const spi_slv_regs_t *spi_slvx)
{
    return (spi_slvx->sslvctrl & SSLVCTRL_RX_WRFULL_ERR_MASK) != 0U;
}

/**
 * @brief Read the receive FIFO empty status.
 * @param spi_slvx SPI_SLV register block pointer.
 * @return 1 when RX FIFO is empty, otherwise 0.
 */
static inline uint32_t ll_spi_slv_get_rx_empty(const spi_slv_regs_t *spi_slvx)
{
    return (spi_slvx->sslvctrl & SSLVCTRL_RX_EMPTY_MASK) != 0U;
}

/**
 * @brief Read the receive FIFO full status.
 * @param spi_slvx SPI_SLV register block pointer.
 * @return 1 when RX FIFO is full, otherwise 0.
 */
static inline uint32_t ll_spi_slv_get_rx_full(const spi_slv_regs_t *spi_slvx)
{
    return (spi_slvx->sslvctrl & SSLVCTRL_RX_FULL_MASK) != 0U;
}

/**
 * @brief Set SSLVCTRL.RESET reset counter field.
 * @param spi_slvx SPI_SLV register block pointer.
 * @param value Reset counter field value, from 0 to 63.
 * @note The range is 0 to 63. The corresponding reset time is calculated as:
 *       Reset Time = Set Value × (1 / fclk). For example, if the reset set value is 10
 *       and the pclk frequency is 100 MHz, the reset duration would be
 *       10 × (1 / 100,000,000) = 100 ns.
 */
static inline void ll_spi_slv_set_reset(spi_slv_regs_t *spi_slvx, uint32_t value)
{
    spi_slvx->sslvctrl = im_field_write_32(spi_slvx->sslvctrl,
                                           SSLVCTRL_RESET_MASK,
                                           SSLVCTRL_RESET_SHIFT,
                                           value);
}

/**
 * @brief Read SSLVCTRL.RESET reset counter field.
 * @param spi_slvx SPI_SLV register block pointer.
 * @return RESET field value.
 */
static inline uint32_t ll_spi_slv_get_reset_value(const spi_slv_regs_t *spi_slvx)
{
    return im_field_read_32(spi_slvx->sslvctrl,
                            SSLVCTRL_RESET_MASK,
                            SSLVCTRL_RESET_SHIFT);
}

/**
 * @brief Clear the aggregate SPI_SLV IRQ flag.
 * @param spi_slvx SPI_SLV register block pointer.
 * @note This only clears SSLVCTRL.IRQ. It does not clear SSLVCTRL[24:13]
 *       independent status sources, which are documented as read-only.
 */
static inline void ll_spi_slv_clear_irq_flags(spi_slv_regs_t *spi_slvx)
{
    spi_slvx->sslvctrl &= ~SSLVCTRL_IRQ_FLAG_MASK;
}

/**
 * @brief Read the aggregate SPI_SLV IRQ flag.
 * @param spi_slvx SPI_SLV register block pointer.
 * @return 1 when aggregate IRQ is pending, otherwise 0.
 */
static inline uint32_t ll_spi_slv_get_irq_flags(const spi_slv_regs_t *spi_slvx)
{
    return (spi_slvx->sslvctrl & SSLVCTRL_IRQ_FLAG_MASK) != 0U;
}

/**
 * @brief Mask/gate the SPI_SLV clock by setting CKG_MASK.
 * @param spi_slvx SPI_SLV register block pointer.
 */
static inline void ll_spi_slv_mask_ckg(spi_slv_regs_t *spi_slvx)
{
    spi_slvx->sslvctrl |= SSLVCTRL_CKG_MASK;
}

/**
 * @brief Unmask/ungate the SPI_SLV clock by clearing CKG_MASK.
 * @param spi_slvx SPI_SLV register block pointer.
 */
static inline void ll_spi_slv_unmask_ckg(spi_slv_regs_t *spi_slvx)
{
    spi_slvx->sslvctrl &= ~SSLVCTRL_CKG_MASK;
}

/**
 * @brief Read the CKG_MASK field.
 * @param spi_slvx SPI_SLV register block pointer.
 * @return 1 when CKG_MASK is set, otherwise 0.
 */
static inline uint32_t ll_spi_slv_get_ckg_mask(const spi_slv_regs_t *spi_slvx)
{
    return (spi_slvx->sslvctrl & SSLVCTRL_CKG_MASK) != 0U;
}

/**
 * @brief Mask the aggregate SPI_SLV IRQ by setting IRQ_MASK.
 * @param spi_slvx SPI_SLV register block pointer.
 * @note IRQ_MASK is active-high: 1 means masked, 0 means unmasked.
 */
static inline void ll_spi_slv_mask_irq(spi_slv_regs_t *spi_slvx)
{
    spi_slvx->sslvctrl |= SSLVCTRL_IRQ_MASK;
}

/**
 * @brief Unmask the aggregate SPI_SLV IRQ by clearing IRQ_MASK.
 * @param spi_slvx SPI_SLV register block pointer.
 * @note IRQ_MASK is active-high: 1 means masked, 0 means unmasked.
 */
static inline void ll_spi_slv_unmask_irq(spi_slv_regs_t *spi_slvx)
{
    spi_slvx->sslvctrl &= ~SSLVCTRL_IRQ_MASK;
}

/**
 * @brief Read the aggregate SPI_SLV IRQ mask bit.
 * @param spi_slvx SPI_SLV register block pointer.
 * @return 1 when aggregate IRQ is masked, otherwise 0.
 */
static inline uint32_t ll_spi_slv_get_irq_mask(const spi_slv_regs_t *spi_slvx)
{
    return (spi_slvx->sslvctrl & SSLVCTRL_IRQ_MASK) != 0U;
}

/**
 * @brief Set the SPI clock phase bit.
 * @param spi_slvx SPI_SLV register block pointer.
 * @param value CPHA field value, 0 or 1.
 */
static inline void ll_spi_slv_set_pha(spi_slv_regs_t *spi_slvx, uint32_t value)
{
    spi_slvx->sslvctrl = im_field_write_32(spi_slvx->sslvctrl,
                                           SSLVCTRL_CPHA_MASK,
                                           SSLVCTRL_CPHA_SHIFT,
                                           value);
}

/**
 * @brief Read the SPI clock phase bit.
 * @param spi_slvx SPI_SLV register block pointer.
 * @return CPHA field value.
 */
static inline uint32_t ll_spi_slv_get_pha(const spi_slv_regs_t *spi_slvx)
{
    return im_field_read_32(spi_slvx->sslvctrl,
                            SSLVCTRL_CPHA_MASK,
                            SSLVCTRL_CPHA_SHIFT);
}

/**
 * @brief Set the SPI clock polarity bit.
 * @param spi_slvx SPI_SLV register block pointer.
 * @param value CPOL field value, 0 or 1.
 */
static inline void ll_spi_slv_set_pol(spi_slv_regs_t *spi_slvx, uint32_t value)
{
    spi_slvx->sslvctrl = im_field_write_32(spi_slvx->sslvctrl,
                                           SSLVCTRL_CPOL_MASK,
                                           SSLVCTRL_CPOL_SHIFT,
                                           value);
}

/**
 * @brief Read the SPI clock polarity bit.
 * @param spi_slvx SPI_SLV register block pointer.
 * @return CPOL field value.
 */
static inline uint32_t ll_spi_slv_get_pol(const spi_slv_regs_t *spi_slvx)
{
    return im_field_read_32(spi_slvx->sslvctrl,
                            SSLVCTRL_CPOL_MASK,
                            SSLVCTRL_CPOL_SHIFT);
}

/**
 * @brief Enable SPI_SLV transmit path.
 * @param spi_slvx SPI_SLV register block pointer.
 */
static inline void ll_spi_slv_enable_tx(spi_slv_regs_t *spi_slvx)
{
    spi_slvx->sslvctrl |= SSLVCTRL_TX_EN_MASK;
}

/**
 * @brief Disable SPI_SLV transmit path.
 * @param spi_slvx SPI_SLV register block pointer.
 */
static inline void ll_spi_slv_disable_tx(spi_slv_regs_t *spi_slvx)
{
    spi_slvx->sslvctrl &= ~SSLVCTRL_TX_EN_MASK;
}

/**
 * @brief Read SPI_SLV transmit enable status.
 * @param spi_slvx SPI_SLV register block pointer.
 * @return 1 when transmit path is enabled, otherwise 0.
 */
static inline uint32_t ll_spi_slv_get_tx_status(const spi_slv_regs_t *spi_slvx)
{
    return (spi_slvx->sslvctrl & SSLVCTRL_TX_EN_MASK) != 0U;
}

/**
 * @brief Enable SPI_SLV receive path.
 * @param spi_slvx SPI_SLV register block pointer.
 */
static inline void ll_spi_slv_enable_rx(spi_slv_regs_t *spi_slvx)
{
    spi_slvx->sslvctrl |= SSLVCTRL_RX_EN_MASK;
}

/**
 * @brief Disable SPI_SLV receive path.
 * @param spi_slvx SPI_SLV register block pointer.
 */
static inline void ll_spi_slv_disable_rx(spi_slv_regs_t *spi_slvx)
{
    spi_slvx->sslvctrl &= ~SSLVCTRL_RX_EN_MASK;
}

/**
 * @brief Read SPI_SLV receive enable status.
 * @param spi_slvx SPI_SLV register block pointer.
 * @return 1 when receive path is enabled, otherwise 0.
 */
static inline uint32_t ll_spi_slv_get_rx_status(const spi_slv_regs_t *spi_slvx)
{
    return (spi_slvx->sslvctrl & SSLVCTRL_RX_EN_MASK) != 0U;
}

/* ==========================================================================
 * SSLVRXC Register (0x04)
 * ========================================================================== */

/**
 * @brief Set RX interrupt mask bits SSLVRXC[31:26].
 * @param spi_slvx SPI_SLV register block pointer.
 * @param mask Shifted mask bits using SSLVRXC_*_IRQ_MASK constants.
 * @note These fields are active-high masks: 1 means masked, 0 means unmasked.
 */
static inline void ll_spi_slv_set_rx_irq_mask(spi_slv_regs_t *spi_slvx, uint32_t mask)
{
    spi_slvx->sslvrxc = (spi_slvx->sslvrxc & ~SSLVRXC_IRQ_MASK_ALL) |
                        (mask & SSLVRXC_IRQ_MASK_ALL);
}

/**
 * @brief Read RX interrupt mask bits SSLVRXC[31:26].
 * @param spi_slvx SPI_SLV register block pointer.
 * @return Shifted raw mask bits using SSLVRXC_*_IRQ_MASK constants.
 */
static inline uint32_t ll_spi_slv_get_rx_irq_mask(const spi_slv_regs_t *spi_slvx)
{
    return spi_slvx->sslvrxc & SSLVRXC_IRQ_MASK_ALL;
}

/**
 * @brief Set RX empty interrupt mask bit.
 * @param spi_slvx SPI_SLV register block pointer.
 * @param value RX empty interrupt mask value: 1 masked, 0 unmasked.
 */
static inline void ll_spi_slv_set_rx_empty_irq_mask(spi_slv_regs_t *spi_slvx, uint32_t value)
{
    spi_slvx->sslvrxc = im_field_write_32(spi_slvx->sslvrxc,
                                          SSLVRXC_EMPTY_IRQ_MASK,
                                          SSLVRXC_EMPTY_IRQ_MASK_SHIFT,
                                          value);
}

/**
 * @brief Read RX empty interrupt mask bit.
 * @param spi_slvx SPI_SLV register block pointer.
 * @return 1 when masked, otherwise 0.
 */
static inline uint32_t ll_spi_slv_get_rx_empty_irq_mask(const spi_slv_regs_t *spi_slvx)
{
    return (spi_slvx->sslvrxc & SSLVRXC_EMPTY_IRQ_MASK) != 0U;
}

/**
 * @brief Set RX full interrupt mask bit.
 * @param spi_slvx SPI_SLV register block pointer.
 * @param value RX full interrupt mask value: 1 masked, 0 unmasked.
 */
static inline void ll_spi_slv_set_rx_full_irq_mask(spi_slv_regs_t *spi_slvx, uint32_t value)
{
    spi_slvx->sslvrxc = im_field_write_32(spi_slvx->sslvrxc,
                                          SSLVRXC_FULL_IRQ_MASK,
                                          SSLVRXC_FULL_IRQ_MASK_SHIFT,
                                          value);
}

/**
 * @brief Read RX full interrupt mask bit.
 * @param spi_slvx SPI_SLV register block pointer.
 * @return 1 when masked, otherwise 0.
 */
static inline uint32_t ll_spi_slv_get_rx_full_irq_mask(const spi_slv_regs_t *spi_slvx)
{
    return (spi_slvx->sslvrxc & SSLVRXC_FULL_IRQ_MASK) != 0U;
}

/**
 * @brief Set RX read flag interrupt mask bit.
 * @param spi_slvx SPI_SLV register block pointer.
 * @param value RX read flag interrupt mask value: 1 masked, 0 unmasked.
 */
static inline void ll_spi_slv_set_rx_rdflag_irq_mask(spi_slv_regs_t *spi_slvx, uint32_t value)
{
    spi_slvx->sslvrxc = im_field_write_32(spi_slvx->sslvrxc,
                                          SSLVRXC_RDFLAG_IRQ_MASK,
                                          SSLVRXC_RDFLAG_IRQ_MASK_SHIFT,
                                          value);
}

/**
 * @brief Read RX read flag interrupt mask bit.
 * @param spi_slvx SPI_SLV register block pointer.
 * @return 1 when masked, otherwise 0.
 */
static inline uint32_t ll_spi_slv_get_rx_rdflag_irq_mask(const spi_slv_regs_t *spi_slvx)
{
    return (spi_slvx->sslvrxc & SSLVRXC_RDFLAG_IRQ_MASK) != 0U;
}

/**
 * @brief Set RX write-flag interrupt mask bit.
 * @param spi_slvx SPI_SLV register block pointer.
 * @param value RX write-flag interrupt mask value: 1 masked, 0 unmasked.
 */
static inline void ll_spi_slv_set_rx_wrflag_irq_mask(spi_slv_regs_t *spi_slvx, uint32_t value)
{
    spi_slvx->sslvrxc = im_field_write_32(spi_slvx->sslvrxc,
                                          SSLVRXC_WRFLAG_IRQ_MASK,
                                          SSLVRXC_WRFLAG_IRQ_MASK_SHIFT,
                                          value);
}

/**
 * @brief Read RX write-flag interrupt mask bit.
 * @param spi_slvx SPI_SLV register block pointer.
 * @return 1 when masked, otherwise 0.
 */
static inline uint32_t ll_spi_slv_get_rx_wrflag_irq_mask(const spi_slv_regs_t *spi_slvx)
{
    return (spi_slvx->sslvrxc & SSLVRXC_WRFLAG_IRQ_MASK) != 0U;
}

/**
 * @brief Set RX read-empty error interrupt mask bit.
 * @param spi_slvx SPI_SLV register block pointer.
 * @param value RX read-empty error interrupt mask value: 1 masked, 0 unmasked.
 */
static inline void ll_spi_slv_set_rx_rdempty_irq_mask(spi_slv_regs_t *spi_slvx, uint32_t value)
{
    spi_slvx->sslvrxc = im_field_write_32(spi_slvx->sslvrxc,
                                          SSLVRXC_RDEMPTY_ERR_IRQ_MASK,
                                          SSLVRXC_RDEMPTY_ERR_IRQ_MASK_SHIFT,
                                          value);
}

/**
 * @brief Read RX read-empty error interrupt mask bit.
 * @param spi_slvx SPI_SLV register block pointer.
 * @return 1 when masked, otherwise 0.
 */
static inline uint32_t ll_spi_slv_get_rx_rdempty_irq_mask(const spi_slv_regs_t *spi_slvx)
{
    return (spi_slvx->sslvrxc & SSLVRXC_RDEMPTY_ERR_IRQ_MASK) != 0U;
}

/**
 * @brief Set RX write-full error interrupt mask bit.
 * @param spi_slvx SPI_SLV register block pointer.
 * @param value RX write-full error interrupt mask value: 1 masked, 0 unmasked.
 */
static inline void ll_spi_slv_set_rx_wrfull_irq_mask(spi_slv_regs_t *spi_slvx, uint32_t value)
{
    spi_slvx->sslvrxc = im_field_write_32(spi_slvx->sslvrxc,
                                          SSLVRXC_WRFULL_ERR_IRQ_MASK,
                                          SSLVRXC_WRFULL_ERR_IRQ_MASK_SHIFT,
                                          value);
}

/**
 * @brief Read RX write-full error interrupt mask bit.
 * @param spi_slvx SPI_SLV register block pointer.
 * @return 1 when masked, otherwise 0.
 */
static inline uint32_t ll_spi_slv_get_rx_wrfull_irq_mask(const spi_slv_regs_t *spi_slvx)
{
    return (spi_slvx->sslvrxc & SSLVRXC_WRFULL_ERR_IRQ_MASK) != 0U;
}

/**
 * @brief Set RX channel field.
 * @param spi_slvx SPI_SLV register block pointer.
 * @param value RX channel field value: 0 single, 1 dual, 2 quad, 3 reserved.
 */
static inline void ll_spi_slv_set_rx_ch(spi_slv_regs_t *spi_slvx, uint32_t value)
{
    spi_slvx->sslvrxc = im_field_write_32(spi_slvx->sslvrxc,
                                          SSLVRXC_CHANNEL_MASK,
                                          SSLVRXC_CHANNEL_SHIFT,
                                          value);
}

/**
 * @brief Read RX channel field.
 * @param spi_slvx SPI_SLV register block pointer.
 * @return RX channel field value.

 */
static inline uint32_t ll_spi_slv_get_rx_ch(const spi_slv_regs_t *spi_slvx)
{
    return im_field_read_32(spi_slvx->sslvrxc,
                            SSLVRXC_CHANNEL_MASK,
                            SSLVRXC_CHANNEL_SHIFT);
}

/**
 * @brief Set RX endian field.
 * @param spi_slvx SPI_SLV register block pointer.
 * @param value RX endian field value.
 * @note 0b00: Word-level Big-Endian, Byte-level MSB-first
 *       0b01: Word-level Big-Endian, Byte-level LSB-first
 *       0b10: Word-level Little-Endian, Byte-level LSB-first
 *       0b11: Word-level Little-Endian, Byte-level MSB-first
 */
static inline void ll_spi_slv_set_rx_endian(spi_slv_regs_t *spi_slvx, uint32_t value)
{
    spi_slvx->sslvrxc = im_field_write_32(spi_slvx->sslvrxc,
                                          SSLVRXC_ENDIAN_MASK,
                                          SSLVRXC_ENDIAN_SHIFT,
                                          value);
}

/**
 * @brief Read RX endian field.
 * @param spi_slvx SPI_SLV register block pointer.
 * @return RX endian field value.
 */
static inline uint32_t ll_spi_slv_get_rx_endian(const spi_slv_regs_t *spi_slvx)
{
    return im_field_read_32(spi_slvx->sslvrxc,
                            SSLVRXC_ENDIAN_MASK,
                            SSLVRXC_ENDIAN_SHIFT);
}

/**
 * @brief Set RX bit-width field.
 * @param spi_slvx SPI_SLV register block pointer.
 * @param value RX bit-width field value. The field value is the actual bit count.
 * @note From 0 to 3 are reserved. Valid bit-width values start from 4.
 */
static inline void ll_spi_slv_set_rx_bitwidth(spi_slv_regs_t *spi_slvx, uint32_t value)
{
    spi_slvx->sslvrxc = im_field_write_32(spi_slvx->sslvrxc,
                                          SSLVRXC_BITWIDTH_MASK,
                                          SSLVRXC_BITWIDTH_SHIFT,
                                          value);
}

/**
 * @brief Read RX bit-width field.
 * @param spi_slvx SPI_SLV register block pointer.
 * @return RX bit-width field value.
 */
static inline uint32_t ll_spi_slv_get_rx_bitwidth(const spi_slv_regs_t *spi_slvx)
{
    return im_field_read_32(spi_slvx->sslvrxc,
                            SSLVRXC_BITWIDTH_MASK,
                            SSLVRXC_BITWIDTH_SHIFT);
}

/**
 * @brief Set RX read-threshold field.
 * @param spi_slvx SPI_SLV register block pointer.
 * @param value RX_RDTHR field value, 8 bits.
 * @note When SSLVFLR[15：8]rx_fifo_data > SSLVRXC[15：8]rx_rdthr, set SSLVCTRL[18]rx_rdflag to 1,
 *       will trigger rx_dma_req.
 * @note 0000_0000 - more than 0 data
 *       0000_0001 - more than 1 data
 *       0000_0010 - more than 2 data
 *       0000_0011 - more than 3 data
 *       ......
 *       111_1110 - more than 126 data
 *       111_1111 - more than 127 data
 */
static inline void ll_spi_slv_set_rx_rdthr(spi_slv_regs_t *spi_slvx, uint32_t value)
{
    spi_slvx->sslvrxc = im_field_write_32(spi_slvx->sslvrxc,
                                          SSLVRXC_RDTHR_MASK,
                                          SSLVRXC_RDTHR_SHIFT,
                                          value);
}

/**
 * @brief Read RX read-threshold field.
 * @param spi_slvx SPI_SLV register block pointer.
 * @return RX_RDTHR field value.
 */
static inline uint32_t ll_spi_slv_get_rx_rdthr(const spi_slv_regs_t *spi_slvx)
{
    return im_field_read_32(spi_slvx->sslvrxc,
                            SSLVRXC_RDTHR_MASK,
                            SSLVRXC_RDTHR_SHIFT);
}

/**
 * @brief Set RX write-threshold field.
 * @param spi_slvx SPI_SLV register block pointer.
 * @param value RX_WRTHR field value, 8 bits.
 * @note 0000_0000 - less than 0 data
 *       0000_0001 - less than 1 data
 *       0000_0010 - less than 2 data
 *       0000_0011 - less than 3 data
 *       ......
 *       111_1110 - less than 126 data
 *       111_1111 - less than 127 data
 */
static inline void ll_spi_slv_set_rx_wrthr(spi_slv_regs_t *spi_slvx, uint32_t value)
{
    spi_slvx->sslvrxc = im_field_write_32(spi_slvx->sslvrxc,
                                          SSLVRXC_WRTHR_MASK,
                                          SSLVRXC_WRTHR_SHIFT,
                                          value);
}

/**
 * @brief Read RX write-threshold field.
 * @param spi_slvx SPI_SLV register block pointer.
 * @return RX_WRTHR field value.
 */
static inline uint32_t ll_spi_slv_get_rx_wrthr(const spi_slv_regs_t *spi_slvx)
{
    return im_field_read_32(spi_slvx->sslvrxc,
                            SSLVRXC_WRTHR_MASK,
                            SSLVRXC_WRTHR_SHIFT);
}

/* ==========================================================================
 * SSLVTXC Register (0x08)
 * ========================================================================== */

/**
 * @brief Set TX interrupt mask bits SSLVTXC[31:26].
 * @param spi_slvx SPI_SLV register block pointer.
 * @param mask Shifted mask bits using SSLVTXC_*_IRQ_MASK constants.
 * @note These fields are active-high masks: 1 means masked, 0 means unmasked.
 */
static inline void ll_spi_slv_set_tx_irq_mask(spi_slv_regs_t *spi_slvx, uint32_t mask)
{
    spi_slvx->sslvtxc = (spi_slvx->sslvtxc & ~SSLVTXC_IRQ_MASK_ALL) |
                        (mask & SSLVTXC_IRQ_MASK_ALL);
}

/**
 * @brief Read TX interrupt mask bits SSLVTXC[31:26].
 * @param spi_slvx SPI_SLV register block pointer.
 * @return Shifted raw mask bits using SSLVTXC_*_IRQ_MASK constants.
 */
static inline uint32_t ll_spi_slv_get_tx_irq_mask(const spi_slv_regs_t *spi_slvx)
{
    return spi_slvx->sslvtxc & SSLVTXC_IRQ_MASK_ALL;
}

/**
 * @brief Set TX empty interrupt mask bit.
 * @param spi_slvx SPI_SLV register block pointer.
 * @param value TX empty interrupt mask value: 1 masked, 0 unmasked.
 */
static inline void ll_spi_slv_set_tx_empty_irq_mask(spi_slv_regs_t *spi_slvx, uint32_t value)
{
    spi_slvx->sslvtxc = im_field_write_32(spi_slvx->sslvtxc,
                                          SSLVTXC_EMPTY_IRQ_MASK,
                                          SSLVTXC_EMPTY_IRQ_MASK_SHIFT,
                                          value);
}

/**
 * @brief Read TX empty interrupt mask bit.
 * @param spi_slvx SPI_SLV register block pointer.
 * @return 1 when masked, otherwise 0.
 */
static inline uint32_t ll_spi_slv_get_tx_empty_irq_mask(const spi_slv_regs_t *spi_slvx)
{
    return (spi_slvx->sslvtxc & SSLVTXC_EMPTY_IRQ_MASK) != 0U;
}

/**
 * @brief Set TX full interrupt mask bit.
 * @param spi_slvx SPI_SLV register block pointer.
 * @param value TX full interrupt mask value: 1 masked, 0 unmasked.
 */
static inline void ll_spi_slv_set_tx_full_irq_mask(spi_slv_regs_t *spi_slvx, uint32_t value)
{
    spi_slvx->sslvtxc = im_field_write_32(spi_slvx->sslvtxc,
                                          SSLVTXC_FULL_IRQ_MASK,
                                          SSLVTXC_FULL_IRQ_MASK_SHIFT,
                                          value);
}

/**
 * @brief Read TX full interrupt mask bit.
 * @param spi_slvx SPI_SLV register block pointer.
 * @return 1 when masked, otherwise 0.
 */
static inline uint32_t ll_spi_slv_get_tx_full_irq_mask(const spi_slv_regs_t *spi_slvx)
{
    return (spi_slvx->sslvtxc & SSLVTXC_FULL_IRQ_MASK) != 0U;
}

/**
 * @brief Set TX read-flag interrupt mask bit.
 * @param spi_slvx SPI_SLV register block pointer.
 * @param value TX read-flag interrupt mask value: 1 masked, 0 unmasked.
 */
static inline void ll_spi_slv_set_tx_rdflag_irq_mask(spi_slv_regs_t *spi_slvx, uint32_t value)
{
    spi_slvx->sslvtxc = im_field_write_32(spi_slvx->sslvtxc,
                                          SSLVTXC_RDFLAG_IRQ_MASK,
                                          SSLVTXC_RDFLAG_IRQ_MASK_SHIFT,
                                          value);
}

/**
 * @brief Read TX read-flag interrupt mask bit.
 * @param spi_slvx SPI_SLV register block pointer.
 * @return 1 when masked, otherwise 0.
 */
static inline uint32_t ll_spi_slv_get_tx_rdflag_irq_mask(const spi_slv_regs_t *spi_slvx)
{
    return (spi_slvx->sslvtxc & SSLVTXC_RDFLAG_IRQ_MASK) != 0U;
}

/**
 * @brief Set TX write-flag interrupt mask bit.
 * @param spi_slvx SPI_SLV register block pointer.
 * @param value TX write-flag interrupt mask value: 1 masked, 0 unmasked.
 */
static inline void ll_spi_slv_set_tx_wrflag_irq_mask(spi_slv_regs_t *spi_slvx, uint32_t value)
{
    spi_slvx->sslvtxc = im_field_write_32(spi_slvx->sslvtxc,
                                          SSLVTXC_WRFLAG_IRQ_MASK,
                                          SSLVTXC_WRFLAG_IRQ_MASK_SHIFT,
                                          value);
}

/**
 * @brief Read TX write-flag interrupt mask bit.
 * @param spi_slvx SPI_SLV register block pointer.
 * @return 1 when masked, otherwise 0.
 */
static inline uint32_t ll_spi_slv_get_tx_wrflag_irq_mask(const spi_slv_regs_t *spi_slvx)
{
    return (spi_slvx->sslvtxc & SSLVTXC_WRFLAG_IRQ_MASK) != 0U;
}

/**
 * @brief Set TX read-empty error interrupt mask bit.
 * @param spi_slvx SPI_SLV register block pointer.
 * @param value TX read-empty error interrupt mask value: 1 masked, 0 unmasked.
 */
static inline void ll_spi_slv_set_tx_rdempty_irq_mask(spi_slv_regs_t *spi_slvx, uint32_t value)
{
    spi_slvx->sslvtxc = im_field_write_32(spi_slvx->sslvtxc,
                                          SSLVTXC_RDEMPTY_ERR_IRQ_MASK,
                                          SSLVTXC_RDEMPTY_ERR_IRQ_MASK_SHIFT,
                                          value);
}

/**
 * @brief Read TX read-empty error interrupt mask bit.
 * @param spi_slvx SPI_SLV register block pointer.
 * @return 1 when masked, otherwise 0.
 */
static inline uint32_t ll_spi_slv_get_tx_rdempty_irq_mask(const spi_slv_regs_t *spi_slvx)
{
    return (spi_slvx->sslvtxc & SSLVTXC_RDEMPTY_ERR_IRQ_MASK) != 0U;
}

/**
 * @brief Set TX write-full error interrupt mask bit.
 * @param spi_slvx SPI_SLV register block pointer.
 * @param value TX write-full error interrupt mask value: 1 masked, 0 unmasked.
 */
static inline void ll_spi_slv_set_tx_wrfull_irq_mask(spi_slv_regs_t *spi_slvx, uint32_t value)
{
    spi_slvx->sslvtxc = im_field_write_32(spi_slvx->sslvtxc,
                                          SSLVTXC_WRFULL_ERR_IRQ_MASK,
                                          SSLVTXC_WRFULL_ERR_IRQ_MASK_SHIFT,
                                          value);
}

/**
 * @brief Read TX write-full error interrupt mask bit.
 * @param spi_slvx SPI_SLV register block pointer.
 * @return 1 when masked, otherwise 0.
 */
static inline uint32_t ll_spi_slv_get_tx_wrfull_irq_mask(const spi_slv_regs_t *spi_slvx)
{
    return (spi_slvx->sslvtxc & SSLVTXC_WRFULL_ERR_IRQ_MASK) != 0U;
}

/**
 * @brief Set TX channel field.
 * @param spi_slvx SPI_SLV register block pointer.
 * @param value TX channel field value: 0 single, 1 dual, 2/3 reserved by the 2026 spec.
 */
static inline void ll_spi_slv_set_tx_ch(spi_slv_regs_t *spi_slvx, uint32_t value)
{
    spi_slvx->sslvtxc = im_field_write_32(spi_slvx->sslvtxc,
                                          SSLVTXC_CHANNEL_MASK,
                                          SSLVTXC_CHANNEL_SHIFT,
                                          value);
}

/**
 * @brief Read TX channel field.
 * @param spi_slvx SPI_SLV register block pointer.
 * @return TX channel field value.
 */
static inline uint32_t ll_spi_slv_get_tx_ch(const spi_slv_regs_t *spi_slvx)
{
    return im_field_read_32(spi_slvx->sslvtxc,
                            SSLVTXC_CHANNEL_MASK,
                            SSLVTXC_CHANNEL_SHIFT);
}

/**
 * @brief Set TX endian field.
 * @param spi_slvx SPI_SLV register block pointer.
 * @param value TX endian field value.
 * @note 0b00: Word-level Big-Endian, Byte-level MSB-first
 *       0b01: Word-level Big-Endian, Byte-level LSB-first
 *       0b10: Word-level Little-Endian, Byte-level LSB-first
 *       0b11: Word-level Little-Endian, Byte-level MSB-first
 */
static inline void ll_spi_slv_set_tx_endian(spi_slv_regs_t *spi_slvx, uint32_t value)
{
    spi_slvx->sslvtxc = im_field_write_32(spi_slvx->sslvtxc,
                                          SSLVTXC_ENDIAN_MASK,
                                          SSLVTXC_ENDIAN_SHIFT,
                                          value);
}

/**
 * @brief Read TX endian field.
 * @param spi_slvx SPI_SLV register block pointer.
 * @return TX endian field value.
 */
static inline uint32_t ll_spi_slv_get_tx_endian(const spi_slv_regs_t *spi_slvx)
{
    return im_field_read_32(spi_slvx->sslvtxc,
                            SSLVTXC_ENDIAN_MASK,
                            SSLVTXC_ENDIAN_SHIFT);
}

/**
 * @brief Set TX bit-width field.
 * @param spi_slvx SPI_SLV register block pointer.
 * @param value TX bit-width field value. The field value is the actual bit count.
 * @note From 0 to 3 are reserved. Valid bit-width values start from 4.
 */
static inline void ll_spi_slv_set_tx_bitwidth(spi_slv_regs_t *spi_slvx, uint32_t value)
{
    spi_slvx->sslvtxc = im_field_write_32(spi_slvx->sslvtxc,
                                          SSLVTXC_BITWIDTH_MASK,
                                          SSLVTXC_BITWIDTH_SHIFT,
                                          value);
}

/**
 * @brief Read TX bit-width field.
 * @param spi_slvx SPI_SLV register block pointer.
 * @return TX bit-width field value.
 */
static inline uint32_t ll_spi_slv_get_tx_bitwidth(const spi_slv_regs_t *spi_slvx)
{
    return im_field_read_32(spi_slvx->sslvtxc,
                            SSLVTXC_BITWIDTH_MASK,
                            SSLVTXC_BITWIDTH_SHIFT);
}

/**
 * @brief Set TX read-threshold field.
 * @param spi_slvx SPI_SLV register block pointer.
 * @param value TX_RDTHR field value, 8 bits.
 * @note 0000_0000 - more than 0 data
 *       0000_0001 - more than 1 data
 *       0000_0010 - more than 2 data
 *       0000_0011 - more than 3 data
 *       ......
 *       111_1110 - more than 126 data
 *       111_1111 - more than 127 data
 */
static inline void ll_spi_slv_set_tx_rdthr(spi_slv_regs_t *spi_slvx, uint32_t value)
{
    spi_slvx->sslvtxc = im_field_write_32(spi_slvx->sslvtxc,
                                          SSLVTXC_RDTHR_MASK,
                                          SSLVTXC_RDTHR_SHIFT,
                                          value);
}

/**
 * @brief Read TX read-threshold field.
 * @param spi_slvx SPI_SLV register block pointer.
 * @return TX_RDTHR field value.
 */
static inline uint32_t ll_spi_slv_get_tx_rdthr(const spi_slv_regs_t *spi_slvx)
{
    return im_field_read_32(spi_slvx->sslvtxc,
                            SSLVTXC_RDTHR_MASK,
                            SSLVTXC_RDTHR_SHIFT);
}

/**
 * @brief Set TX write-threshold field.
 * @param spi_slvx SPI_SLV register block pointer.
 * @param value TX_WRTHR field value, 8 bits.
 * @note When SSLVFLR[7：0]tx_unfill_data > SSLVTXC[7：0]tx_wrthr, set SSLVCTRL[23]tx_wrflag to 1,
 *       will trigger tx_dma_req.
 * @note 0000_0000 - more than 0 data
 *       0000_0001 - more than 1 data
 *       0000_0010 - more than 2 data
 *       0000_0011 - more than 3 data
 *       ......
 *       111_1110 - more than 126 data
 *       111_1111 - more than 127 data
 */
static inline void ll_spi_slv_set_tx_wrthr(spi_slv_regs_t *spi_slvx, uint32_t value)
{
    spi_slvx->sslvtxc = im_field_write_32(spi_slvx->sslvtxc,
                                          SSLVTXC_WRTHR_MASK,
                                          SSLVTXC_WRTHR_SHIFT,
                                          value);
}

/**
 * @brief Read TX write-threshold field.
 * @param spi_slvx SPI_SLV register block pointer.
 * @return TX_WRTHR field value.
 */
static inline uint32_t ll_spi_slv_get_tx_wrthr(const spi_slv_regs_t *spi_slvx)
{
    return im_field_read_32(spi_slvx->sslvtxc,
                            SSLVTXC_WRTHR_MASK,
                            SSLVTXC_WRTHR_SHIFT);
}

/* ==========================================================================
 * SSLVRXD/SSLVTXD Data Registers (0x0C/0x10)
 * ========================================================================== */

/**
 * @brief Read one 32-bit word from the receive FIFO.
 * @param spi_slvx SPI_SLV register block pointer.
 * @return 32-bit receive data word.
 * @note Reading SSLVRXD pops one FIFO word; caller must ensure RX FIFO has data.
 */
static inline uint32_t ll_spi_slv_read_data(spi_slv_regs_t *spi_slvx)
{
    return spi_slvx->sslvrxd;
}

/**
 * @brief Write one 32-bit word to the transmit FIFO.
 * @param spi_slvx SPI_SLV register block pointer.
 * @param value 32-bit transmit data word.
 * @note Caller must ensure TX FIFO has space before writing.
 */
static inline void ll_spi_slv_write_data(spi_slv_regs_t *spi_slvx, uint32_t value)
{
    spi_slvx->sslvtxd = value;
}

/* ==========================================================================
 * SSLVRXN/SSLVTXN Number Registers (0x14/0x18)
 * ========================================================================== */

/**
 * @brief Set the total receive data count.
 * @param spi_slvx SPI_SLV register block pointer.
 * @param value Receive data count.
 * @note Caller must ensure RX_EN is cleared before writing.
 */
static inline void ll_spi_slv_set_rx_num(spi_slv_regs_t *spi_slvx, uint32_t value)
{
    spi_slvx->sslvrxn = value;
}

/**
 * @brief Read the remaining receive data count.
 * @param spi_slvx SPI_SLV register block pointer.
 * @return RX_NUM register value.
 */
static inline uint32_t ll_spi_slv_get_rx_num(const spi_slv_regs_t *spi_slvx)
{
    return spi_slvx->sslvrxn;
}

/**
 * @brief Set the total transmit data count.
 * @param spi_slvx SPI_SLV register block pointer.
 * @param value Transmit data count.
 * @note Caller must ensure TX_EN is cleared before writing.
 */
static inline void ll_spi_slv_set_tx_num(spi_slv_regs_t *spi_slvx, uint32_t value)
{
    spi_slvx->sslvtxn = value;
}

/**
 * @brief Read the remaining transmit data count.
 * @param spi_slvx SPI_SLV register block pointer.
 * @return TX_NUM register value.
 */
static inline uint32_t ll_spi_slv_get_tx_num(const spi_slv_regs_t *spi_slvx)
{
    return spi_slvx->sslvtxn;
}

/* ==========================================================================
 * SSLVFLR FIFO Level Register (0x1C)
 * ========================================================================== */

/**
 * @brief Read the number of filled entries in the transmit FIFO.
 * @param spi_slvx SPI_SLV register block pointer.
 * @return TX_FILL_SPACE field value.
 */
static inline uint32_t ll_spi_slv_get_tfifo_num(const spi_slv_regs_t *spi_slvx)
{
    return im_field_read_32(spi_slvx->sslvflr,
                            SSLVFLR_TX_FILL_MASK,
                            SSLVFLR_TX_FILL_SHIFT);
}

/**
 * @brief Read the available unfilled entries in the transmit FIFO.
 * @param spi_slvx SPI_SLV register block pointer.
 * @return TX_UNFILL_SPACE field value.
 * @note Use this field directly instead of estimating available space as 128 - fill.
 */
static inline uint32_t ll_spi_slv_get_tfifo_space(const spi_slv_regs_t *spi_slvx)
{
    return im_field_read_32(spi_slvx->sslvflr,
                            SSLVFLR_TX_UNFILL_MASK,
                            SSLVFLR_TX_UNFILL_SHIFT);
}

/**
 * @brief Read the number of filled entries in the receive FIFO.
 * @param spi_slvx SPI_SLV register block pointer.
 * @return RX_FILL_SPACE field value.
 */
static inline uint32_t ll_spi_slv_get_rfifo_num(const spi_slv_regs_t *spi_slvx)
{
    return im_field_read_32(spi_slvx->sslvflr,
                            SSLVFLR_RX_FILL_MASK,
                            SSLVFLR_RX_FILL_SHIFT);
}

/**
 * @brief Read the available unfilled entries in the receive FIFO.
 * @param spi_slvx SPI_SLV register block pointer.
 * @return RX_UNFILL_SPACE field value.
 */
static inline uint32_t ll_spi_slv_get_rfifo_space(const spi_slv_regs_t *spi_slvx)
{
    return im_field_read_32(spi_slvx->sslvflr,
                            SSLVFLR_RX_UNFILL_MASK,
                            SSLVFLR_RX_UNFILL_SHIFT);
}

#ifdef __cplusplus
}
#endif

#endif /* LL_SPI_SLV_H */
