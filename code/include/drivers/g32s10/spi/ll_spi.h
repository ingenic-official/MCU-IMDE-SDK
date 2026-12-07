/**
 * @file ll_spi.h
 * @brief Inline low-level helpers for the G32S10 SPI register block.
 */
#ifndef LL_SPI_H
#define LL_SPI_H

#include "im_types.h"
#include "im_field.h"
#include "spi_regs.h"
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ==========================================================================
 * SSIDR — Data Register (0x0000)
 * ========================================================================== */

/**
 * @brief Write a 32-bit word to the TX FIFO.
 * @param spix SPI register block pointer.
 * @param value Data word to write.
 */
static inline void ll_spi_write_data(spi_regs_t *spix, uint32_t value)
{
    spix->ssidr = value;
}

/**
 * @brief Read a 32-bit word from the RX FIFO.
 * @param spix SPI register block pointer.
 * @return Data word read.
 */
static inline uint32_t ll_spi_read_data(const spi_regs_t *spix)
{
    return spix->ssidr;
}

/* ==========================================================================
 * SSICR0 — Control Register 0 (0x0004)
 * ========================================================================== */

/**
 * @brief Enable transfer-end (XFI) interrupt.
 * @param spix SPI register block pointer.
 */
static inline void ll_spi_enable_end_intr(spi_regs_t *spix)
{
    spix->ssicr0 |= SSICR0_FIE_MASK;
}

/**
 * @brief Disable transfer-end (XFI) interrupt.
 * @param spix SPI register block pointer.
 */
static inline void ll_spi_disable_end_intr(spi_regs_t *spix)
{
    spix->ssicr0 &= ~SSICR0_FIE_MASK;
}

/**
 * @brief Read transfer-end interrupt enable status.
 * @param spix SPI register block pointer.
 * @return Non-zero when enabled.
 */
static inline uint32_t ll_spi_get_end_intr_status(const spi_regs_t *spix)
{
    return (spix->ssicr0 & SSICR0_FIE_MASK) != 0U;
}

/**
 * @brief Set TX endian mode.
 * @param spix SPI register block pointer.
 * @param value Endian value (2 bits).
 * @note 0b00: Word-level Big-Endian, Byte-level MSB-first
 *       0b01: Word-level Big-Endian, Byte-level LSB-first
 *       0b10: Word-level Little-Endian, Byte-level LSB-first
 *       0b11: Word-level Little-Endian, Byte-level MSB-first
 */
static inline void ll_spi_set_txendian(spi_regs_t *spix, uint32_t value)
{
    spix->ssicr0 = im_field_write_32(spix->ssicr0,
                                     SSICR0_TENDIAN_MASK,
                                     SSICR0_TENDIAN_SHIFT,
                                     value);
}

/**
 * @brief Read TX endian mode.
 * @param spix SPI register block pointer.
 * @return TX endian value, refer to the description of ll_spi_set_txendian for details.
 */
static inline uint32_t ll_spi_get_txendian(const spi_regs_t *spix)
{
    return im_field_read_32(spix->ssicr0,
                            SSICR0_TENDIAN_MASK,
                            SSICR0_TENDIAN_SHIFT);
}

/**
 * @brief Set RX endian mode.
 * @param spix SPI register block pointer.
 * @param value Endian value (2 bits), refer to description of ll_spi_set_txendian for details.
 */
static inline void ll_spi_set_rxendian(spi_regs_t *spix, uint32_t value)
{
    spix->ssicr0 = im_field_write_32(spix->ssicr0,
                                     SSICR0_RENDIAN_MASK,
                                     SSICR0_RENDIAN_SHIFT,
                                     value);
}

/**
 * @brief Read RX endian mode.
 * @param spix SPI register block pointer.
 * @return RX endian value, refer to the description of ll_spi_set_txendian for details.
 */
static inline uint32_t ll_spi_get_rxendian(const spi_regs_t *spix)
{
    return im_field_read_32(spix->ssicr0,
                            SSICR0_RENDIAN_MASK,
                            SSICR0_RENDIAN_SHIFT);
}

/**
 * @brief Enable the SPI module.
 * @param spix SPI register block pointer.
 */
static inline void ll_spi_enable(spi_regs_t *spix)
{
    spix->ssicr0 |= SSICR0_SPIE_MASK;
}

/**
 * @brief Disable the SPI module.
 * @param spix SPI register block pointer.
 */
static inline void ll_spi_disable(spi_regs_t *spix)
{
    spix->ssicr0 &= ~SSICR0_SPIE_MASK;
}

/**
 * @brief Read SPI module enable status.
 * @param spix SPI register block pointer.
 * @return Non-zero when enabled.
 */
static inline bool ll_spi_is_enabled(const spi_regs_t *spix)
{
    return (spix->ssicr0 & SSICR0_SPIE_MASK) != 0U;
}

/**
 * @brief Enable TX threshold interrupt or DMA TX request.
 * @param spix SPI register block pointer.
 * @note TXI interrupt and DMA TX request can't work at the same time.
 */
static inline void ll_spi_enable_tie(spi_regs_t *spix)
{
    spix->ssicr0 |= SSICR0_TIE_MASK;
}

/**
 * @brief Disable TX threshold interrupt or DMA TX request.
 * @param spix SPI register block pointer.
 * @note TXI interrupt and DMA TX request can't work at the same time.
 */
static inline void ll_spi_disable_tie(spi_regs_t *spix)
{
    spix->ssicr0 &= ~SSICR0_TIE_MASK;
}

/**
 * @brief Read TIE status.
 * @param spix SPI register block pointer.
 * @return Non-zero when enabled.
 */
static inline bool ll_spi_tie_is_enabled(const spi_regs_t *spix)
{
    return (spix->ssicr0 & SSICR0_TIE_MASK) != 0U;
}

/**
 * @brief Enable RX threshold interrupt or DMA RX request.
 * @param spix SPI register block pointer.
 * @note RXI interrupt and DMA RX request can't work at the same time.
 */
static inline void ll_spi_enable_rie(spi_regs_t *spix)
{
    spix->ssicr0 |= SSICR0_RIE_MASK;
}

/**
 * @brief Disable RX threshold interrupt or DMA RX request.
 * @param spix SPI register block pointer.
 * @note RXI interrupt and DMA RX request can't work at the same time.
 */
static inline void ll_spi_disable_rie(spi_regs_t *spix)
{
    spix->ssicr0 &= ~SSICR0_RIE_MASK;
}

/**
 * @brief Read RIE status.
 * @param spix SPI register block pointer.
 * @return Non-zero when enabled.
 */
static inline bool ll_spi_rie_is_enabled(const spi_regs_t *spix)
{
    return (spix->ssicr0 & SSICR0_RIE_MASK) != 0U;
}

/**
 * @brief Enable TX error (underrun) interrupt.
 * @param spix SPI register block pointer.
 */
static inline void ll_spi_enable_teie(spi_regs_t *spix)
{
    spix->ssicr0 |= SSICR0_TEIE_MASK;
}

/**
 * @brief Disable TX error (underrun) interrupt.
 * @param spix SPI register block pointer.
 */
static inline void ll_spi_disable_teie(spi_regs_t *spix)
{
    spix->ssicr0 &= ~SSICR0_TEIE_MASK;
}

/**
 * @brief Read TEIE status.
 * @param spix SPI register block pointer.
 * @return Non-zero when enabled.
 */
static inline bool ll_spi_teie_is_enabled(const spi_regs_t *spix)
{
    return (spix->ssicr0 & SSICR0_TEIE_MASK) != 0U;
}

/**
 * @brief Enable RX error (overrun) interrupt.
 * @param spix SPI register block pointer.
 */
static inline void ll_spi_enable_reie(spi_regs_t *spix)
{
    spix->ssicr0 |= SSICR0_REIE_MASK;
}

/**
 * @brief Disable RX error (overrun) interrupt.
 * @param spix SPI register block pointer.
 */
static inline void ll_spi_disable_reie(spi_regs_t *spix)
{
    spix->ssicr0 &= ~SSICR0_REIE_MASK;
}

/**
 * @brief Read REIE status.
 * @param spix SPI register block pointer.
 * @return Non-zero when enabled.
 */
static inline bool ll_spi_reie_is_enabled(const spi_regs_t *spix)
{
    return (spix->ssicr0 & SSICR0_REIE_MASK) != 0U;
}

/**
 * @brief Enable loopback test mode.
 * @param spix SPI register block pointer.
 */
static inline void ll_spi_enable_loop(spi_regs_t *spix)
{
    spix->ssicr0 |= SSICR0_LOOP_MASK;
}

/**
 * @brief Disable loopback test mode.
 * @param spix SPI register block pointer.
 */
static inline void ll_spi_disable_loop(spi_regs_t *spix)
{
    spix->ssicr0 &= ~SSICR0_LOOP_MASK;
}

/**
 * @brief Read LOOP status.
 * @param spix SPI register block pointer.
 * @return 0 for normal SPI mode. 1 for loopback test mode.
 */
static inline uint32_t ll_spi_get_loop_status(const spi_regs_t *spix)
{
    return (spix->ssicr0 & SSICR0_LOOP_MASK) != 0U;
}

/**
 * @brief Enable receive-finish control (RFINE).
 * @param spix SPI register block pointer.
 * @note RFINE should be disabled when SSICR1.FMAT = B’010.
 */
static inline void ll_spi_enable_rfine(spi_regs_t *spix)
{
    spix->ssicr0 |= SSICR0_RFINE_MASK;
}

/**
 * @brief Disable receive-finish control (RFINE).
 * @param spix SPI register block pointer.
 * @note RFINE should be disabled when SSICR1.FMAT = B’010.
 */
static inline void ll_spi_disable_rfine(spi_regs_t *spix)
{
    spix->ssicr0 &= ~SSICR0_RFINE_MASK;
}

/**
 * @brief Read RFINE status.
 * @param spix SPI register block pointer.
 * @return Non-zero when enabled.
 */
static inline bool ll_spi_rfine_is_enabled(const spi_regs_t *spix)
{
    return (spix->ssicr0 & SSICR0_RFINE_MASK) != 0U;
}

/**
 * @brief Set receive continue (RFINC = 0).
 * @param spix SPI register block pointer.
 */
static inline void ll_spi_enable_rfinc(spi_regs_t *spix)
{
    spix->ssicr0 &= ~SSICR0_RFINC_MASK;
}

/**
 * @brief Set receive finish (RFINC = 1).
 * @param spix SPI register block pointer.
 */
static inline void ll_spi_disable_rfinc(spi_regs_t *spix)
{
    spix->ssicr0 |= SSICR0_RFINC_MASK;
}

/**
 * @brief Read RFINC status.
 * @param spix SPI register block pointer.
 * @return 0 means receive continue while 1 means receive finished.
 */
static inline uint32_t ll_spi_get_rfinc_status(const spi_regs_t *spix)
{
    return (spix->ssicr0 & SSICR0_RFINC_MASK) != 0U;
}

/**
 * @brief Read receive-finish condition (RFINE and RFINC combined).
 * @param spix SPI register block pointer.
 * @return Combined RFINE (bit1) and RFINC (bit0) value.
 */
static inline uint32_t ll_spi_get_receive_finish_condition(const spi_regs_t *spix)
{
    return (spix->ssicr0 & (SSICR0_RFINE_MASK | SSICR0_RFINC_MASK)) >> SSICR0_RFINC_SHIFT;
}

/**
 * @brief Enable auto-clear underrun when T-FIFO is not empty.
 * @param spix SPI register block pointer.
 */
static inline void ll_spi_enable_eaclrun(spi_regs_t *spix)
{
    spix->ssicr0 |= SSICR0_EACLRUN_MASK;
}

/**
 * @brief Disable auto-clear underrun.
 * @param spix SPI register block pointer.
 */
static inline void ll_spi_disable_eaclrun(spi_regs_t *spix)
{
    spix->ssicr0 &= ~SSICR0_EACLRUN_MASK;
}

/**
 * @brief Read EACLRUN status.
 * @param spix SPI register block pointer.
 * @return Non-zero when enabled.
 */
static inline bool ll_spi_eaclrun_is_enabled(const spi_regs_t *spix)
{
    return (spix->ssicr0 & SSICR0_EACLRUN_MASK) != 0U;
}

/**
 * @brief Select frame signal (SPI_FRM1 or SPI_CE2_IO2).
 *        0 means select SPI_FRM1, 1 means select SPI_CE2_IO2.
 * @param spix SPI register block pointer.
 * @param value Frame select value (1 bit).
 * @note SPI_CE2_IO2 is only for SPI0
 */
static inline void ll_spi_set_fsel(spi_regs_t *spix, uint32_t value)
{
    spix->ssicr0 = im_field_write_32(spix->ssicr0,
                                     SSICR0_FSEL_MASK,
                                     SSICR0_FSEL_SHIFT,
                                     value);
}

/**
 * @brief Read selected frame signal.
 * @param spix SPI register block pointer.
 * @return 0 means select SPI_FRM1, 1 means select SPI_CE2_IO2.
 * @note SPI_CE2_IO2 is only for SPI0
 */
static inline uint32_t ll_spi_get_fsel_selection(const spi_regs_t *spix)
{
    return (spix->ssicr0 & SSICR0_FSEL_MASK) != 0U;
}

/**
 * @brief Enable receive count (SSIRCNT.RCNT).
 * @param spix SPI register block pointer.
 */
static inline void ll_spi_enable_rcnt(spi_regs_t *spix)
{
    spix->ssicr0 |= SSICR0_VRCNT_MASK;
}

/**
 * @brief Disable receive count.
 * @param spix SPI register block pointer.
 */
static inline void ll_spi_disable_rcnt(spi_regs_t *spix)
{
    spix->ssicr0 &= ~SSICR0_VRCNT_MASK;
}

/**
 * @brief Read VRCNT status.
 * @param spix SPI register block pointer.
 * @return 1 means SSIRCNT.RCNT is used while 0 means SSIRCNT.RCNT is ignored.
 */
static inline bool ll_spi_rcnt_is_enabled(const spi_regs_t *spix)
{
    return (spix->ssicr0 & SSICR0_VRCNT_MASK) != 0U;
}

/**
 * @brief Select new T-FIFO empty mode judgement method (Gray code, recommended).
 * @param spix SPI register block pointer.
 */
static inline void ll_spi_set_new_tfmode(spi_regs_t *spix)
{
    spix->ssicr0 &= ~SSICR0_TFMODE_MASK;
}

/**
 * @brief Select old T-FIFO empty mode judgement method (not recommended).
 * @param spix SPI register block pointer.
 */
static inline void ll_spi_set_old_tfmode(spi_regs_t *spix)
{
    spix->ssicr0 |= SSICR0_TFMODE_MASK;
}

/**
 * @brief Read TFMODE status.
 * @param spix SPI register block pointer.
 * @return 0 for new T-FIFO empty mode judgement method, while 1 for the old one.
 */
static inline uint32_t ll_spi_get_tfmode_status(const spi_regs_t *spix)
{
    return (spix->ssicr0 & SSICR0_TFMODE_MASK) != 0U;
}

/**
 * @brief Flush TX FIFO.
 * @param spix SPI register block pointer.
 * @note Hardware auto-clears this bit after one PCLK cycle.
 */
static inline void ll_spi_set_tflush(spi_regs_t *spix)
{
    spix->ssicr0 |= SSICR0_TFLUSH_MASK;
}

/**
 * @brief Flush RX FIFO.
 * @param spix SPI register block pointer.
 * @note Hardware auto-clears this bit after one PCLK cycle.
 */
static inline void ll_spi_set_rflush(spi_regs_t *spix)
{
    spix->ssicr0 |= SSICR0_RFLUSH_MASK;
}

/**
 * @brief Enable receive operation.
 * @param spix SPI register block pointer.
 */
static inline void ll_spi_enable_receive(spi_regs_t *spix)
{
    spix->ssicr0 &= ~SSICR0_DISREV_MASK;
}

/**
 * @brief Disable receive operation.
 * @param spix SPI register block pointer.
 */
static inline void ll_spi_disable_receive(spi_regs_t *spix)
{
    spix->ssicr0 |= SSICR0_DISREV_MASK;
}

/**
 * @brief Read receive operation (DISREV) status.
 * @param spix SPI register block pointer.
 * @return 0 means enabled while 1 means disabled.
 */
static inline uint32_t ll_spi_get_receive_status(const spi_regs_t *spix)
{
    return (spix->ssicr0 & SSICR0_DISREV_MASK) != 0U;
}

/* ==========================================================================
 * SSICR1 — Control Register 1 (0x0008)
 * ========================================================================== */

/**
 * @brief Set frame valid level (FRMHL).
 * @param spix SPI register block pointer.
 * @param value Frame valid level value (2 bits).
 * @note SPI_CE2_IO2 is only for SPI0
 */
static inline void ll_spi_set_frmhl(spi_regs_t *spix, uint32_t value)
{
    spix->ssicr1 = im_field_write_32(spix->ssicr1,
                                     SSICR1_FRMHL_MASK,
                                     SSICR1_FRMHL_SHIFT,
                                     value);
}

/**
 * @brief Read FRMHL value.
 * @param spix SPI register block pointer.
 * @return Frame valid level value.
 */
static inline uint32_t ll_spi_get_frmhl(const spi_regs_t *spix)
{
    return im_field_read_32(spix->ssicr1,
                            SSICR1_FRMHL_MASK,
                            SSICR1_FRMHL_SHIFT);
}

/**
 * @brief Set the delay from chip-select valid to clock-start (TFVCK).
 * @param spix SPI register block pointer.
 * @param value TFVCK value (2 bits).
 */
static inline void ll_spi_set_tfvck(spi_regs_t *spix, uint32_t value)
{
    spix->ssicr1 = im_field_write_32(spix->ssicr1,
                                     SSICR1_TFVCK_MASK,
                                     SSICR1_TFVCK_SHIFT,
                                     value);
}

/**
 * @brief Read TFVCK value.
 * @param spix SPI register block pointer.
 * @return TFVCK value.
 */
static inline uint32_t ll_spi_get_tfvck(const spi_regs_t *spix)
{
    return im_field_read_32(spix->ssicr1,
                            SSICR1_TFVCK_MASK,
                            SSICR1_TFVCK_SHIFT);
}

/**
 * @brief Set the delay from clock-stop to chip-select deassert (TCKFI).
 * @param spix SPI register block pointer.
 * @param value TCKFI value (2 bits).
 */
static inline void ll_spi_set_tckfi(spi_regs_t *spix, uint32_t value)
{
    spix->ssicr1 = im_field_write_32(spix->ssicr1,
                                     SSICR1_TCKFI_MASK,
                                     SSICR1_TCKFI_SHIFT,
                                     value);
}

/**
 * @brief Read TCKFI value.
 * @param spix SPI register block pointer.
 * @return TCKFI value.
 */
static inline uint32_t ll_spi_get_tckfi(const spi_regs_t *spix)
{
    return im_field_read_32(spix->ssicr1,
                            SSICR1_TCKFI_MASK,
                            SSICR1_TCKFI_SHIFT);
}

/**
 * @brief Enable GPC special mode.
 * @param spix SPI register block pointer.
 */
static inline void ll_spi_set_gpc_special(spi_regs_t *spix)
{
    spix->ssicr1 |= SSICR1_GPCMD_MASK;
}

/**
 * @brief Disable GPC special mode (normal mode).
 * @param spix SPI register block pointer.
 */
static inline void ll_spi_set_gpc_normal(spi_regs_t *spix)
{
    spix->ssicr1 &= ~SSICR1_GPCMD_MASK;
}

/**
 * @brief Read GPCMD status.
 * @param spix SPI register block pointer.
 * @return 0 for normal mode and 1 for special mode.
 */
static inline uint32_t ll_spi_get_gpc_status(const spi_regs_t *spix)
{
    return (spix->ssicr1 & SSICR1_GPCMD_MASK) != 0U;
}

/**
 * @brief Keep frame asserted during interval mode.
 * @param spix SPI register block pointer.
 * @note Is only available in interval mode, will be ignored in normal mode.
 */
static inline void ll_spi_enable_itfrm(spi_regs_t *spix)
{
    spix->ssicr1 |= SSICR1_ITFRM_MASK;
}

/**
 * @brief Deassert frame during interval mode.
 * @param spix SPI register block pointer.
 * @note Is only available in interval mode, will be ignored in normal mode.
 */
static inline void ll_spi_disable_itfrm(spi_regs_t *spix)
{
    spix->ssicr1 &= ~SSICR1_ITFRM_MASK;
}

/**
 * @brief Read ITFRM status.
 * @param spix SPI register block pointer.
 * @return Non-zero when frame is asserted during interval.
 */
static inline uint32_t ll_spi_get_itfrm_status(const spi_regs_t *spix)
{
    return (spix->ssicr1 & SSICR1_ITFRM_MASK) != 0U;
}

/**
 * @brief Enable unfinished transfer (T-FIFO empty does not end transfer).
 * @param spix SPI register block pointer.
 */
static inline void ll_spi_enable_unfin(spi_regs_t *spix)
{
    spix->ssicr1 |= SSICR1_UNFIN_MASK;
}

/**
 * @brief Disable unfinished transfer (T-FIFO empty ends transfer).
 * @param spix SPI register block pointer.
 */
static inline void ll_spi_disable_unfin(spi_regs_t *spix)
{
    spix->ssicr1 &= ~SSICR1_UNFIN_MASK;
}

/**
 * @brief Read UNFIN status.
 * @param spix SPI register block pointer.
 * @return Non-zero when unfinished transfer is enabled.
 */
static inline uint32_t ll_spi_get_unfin_status(const spi_regs_t *spix)
{
    return (spix->ssicr1 & SSICR1_UNFIN_MASK) != 0U;
}

/**
 * @brief Set transfer format (SPI / SSP / NM1 / NM2).
 * @param spix SPI register block pointer.
 * @param value Format value (3 bits).
 */
static inline void ll_spi_set_fmat(spi_regs_t *spix, uint32_t value)
{
    spix->ssicr1 = im_field_write_32(spix->ssicr1,
                                     SSICR1_FMAT_MASK,
                                     SSICR1_FMAT_SHIFT,
                                     value);
}

/**
 * @brief Read transfer format.
 * @param spix SPI register block pointer.
 * @return Format value.
 */
static inline uint32_t ll_spi_get_fmat(const spi_regs_t *spix)
{
    return im_field_read_32(spix->ssicr1,
                            SSICR1_FMAT_MASK,
                            SSICR1_FMAT_SHIFT);
}

/**
 * @brief Set TX FIFO half-empty threshold (TTRG).
 * @param spix SPI register block pointer.
 * @param value TTRG value (4 bits).
 * @note It's not recommended to set TTRG to 0 for normal use.
 */
static inline void ll_spi_set_ttrg(spi_regs_t *spix, uint32_t value)
{
    spix->ssicr1 = im_field_write_32(spix->ssicr1,
                                     SSICR1_TTRG_MASK,
                                     SSICR1_TTRG_SHIFT,
                                     value);
}

/**
 * @brief Read TTRG value.
 * @param spix SPI register block pointer.
 * @return TTRG value.
 */
static inline uint32_t ll_spi_get_ttrg(const spi_regs_t *spix)
{
    return im_field_read_32(spix->ssicr1,
                            SSICR1_TTRG_MASK,
                            SSICR1_TTRG_SHIFT);
}

/**
 * @brief Set Microwire command frame length (MCOM).
 * @param spix SPI register block pointer.
 * @param value MCOM value (4 bits). Actual length = value + 1.
 * @note Valid in NM1 | NM2 mode only, where SSICR1.FMAT = b’010 or b’011.
 */
static inline void ll_spi_set_mcom(spi_regs_t *spix, uint32_t value)
{
    spix->ssicr1 = im_field_write_32(spix->ssicr1,
                                     SSICR1_MCOM_MASK,
                                     SSICR1_MCOM_SHIFT,
                                     value);
}

/**
 * @brief Read MCOM value.
 * @param spix SPI register block pointer.
 * @return MCOM value.
 */
static inline uint32_t ll_spi_get_mcom(const spi_regs_t *spix)
{
    return im_field_read_32(spix->ssicr1,
                            SSICR1_MCOM_MASK,
                            SSICR1_MCOM_SHIFT);
}

/**
 * @brief Set RX FIFO half-full threshold (RTRG).
 * @param spix SPI register block pointer.
 * @param value RTRG value (4 bits).
 * @note It's not recommended to set RTRG to 0 for normal use.
 */
static inline void ll_spi_set_rtrg(spi_regs_t *spix, uint32_t value)
{
    spix->ssicr1 = im_field_write_32(spix->ssicr1,
                                     SSICR1_RTRG_MASK,
                                     SSICR1_RTRG_SHIFT,
                                     value);
}

/**
 * @brief Read RTRG value.
 * @param spix SPI register block pointer.
 * @return RTRG value.
 */
static inline uint32_t ll_spi_get_rtrg(const spi_regs_t *spix)
{
    return im_field_read_32(spix->ssicr1,
                            SSICR1_RTRG_MASK,
                            SSICR1_RTRG_SHIFT);
}

/**
 * @brief Set frame length (FLEN).
 * @param spix SPI register block pointer.
 * @param value FLEN value (5 bits). Actual data frame length = value + 2.
 * @note The length of data frame in DSPI mode should be a multiple of 2 or 4.
 */
static inline void ll_spi_set_flen(spi_regs_t *spix, uint32_t value)
{
    spix->ssicr1 = im_field_write_32(spix->ssicr1,
                                     SSICR1_FLEN_MASK,
                                     SSICR1_FLEN_SHIFT,
                                     value);
}

/**
 * @brief Read FLEN value.
 * @param spix SPI register block pointer.
 * @return FLEN value.
 */
static inline uint32_t ll_spi_get_flen(const spi_regs_t *spix)
{
    return im_field_read_32(spix->ssicr1,
                            SSICR1_FLEN_MASK,
                            SSICR1_FLEN_SHIFT);
}

/**
 * @brief Set GPC output high in special mode.
 * @param spix SPI register block pointer.
 * @note Valid only when GPCMD is set to 1.
 */
static inline void ll_spi_set_gpc_high(spi_regs_t *spix)
{
    spix->ssicr1 |= SSICR1_GPCHL_MASK;
}

/**
 * @brief Set GPC output low in special mode.
 * @param spix SPI register block pointer.
 * @note Valid only when GPCMD is set to 1.
 */
static inline void ll_spi_set_gpc_low(spi_regs_t *spix)
{
    spix->ssicr1 &= ~SSICR1_GPCHL_MASK;
}

/**
 * @brief Read GPCHL level.
 * @param spix SPI register block pointer.
 * @return Non-zero when high.
 */
static inline uint32_t ll_spi_get_gpc_level(const spi_regs_t *spix)
{
    return (spix->ssicr1 & SSICR1_GPCHL_MASK) != 0U;
}

/**
 * @brief Set SPI clock phase (PHA).
 * @param spix SPI register block pointer.
 * @param value Phase value (1 bit).
 * @note 0: After the slave enable signal SPI_FRM1 / SPI_CE2_IO2 is asserted,
 *       the first toggle edge of SPI_CLK is used to sample data on RXD.
 *       1: After the slave enable signal SPI_FRM1 / SPI_CE2_IO2 is asserted,
 *       the first toggle edge of SPI_CLK is used to drive data onto TXD.
 * @note Valid only for SPI format.
 */
static inline void ll_spi_set_pha_value(spi_regs_t *spix, uint32_t value)
{
    spix->ssicr1 = im_field_write_32(spix->ssicr1,
                                     SSICR1_PHA_MASK,
                                     SSICR1_PHA_SHIFT,
                                     value);
}

/**
 * @brief Read PHA value.
 * @param spix SPI register block pointer.
 * @return Phase value, refer to the description of ll_spi_set_pha_value for details.
 */
static inline uint32_t ll_spi_get_pha_value(const spi_regs_t *spix)
{
    return (spix->ssicr1 & SSICR1_PHA_MASK) != 0U;
}

/**
 * @brief Set SPI clock polarity (POL).
 * @param spix SPI register block pointer.
 * @param value Polarity value (1 bit).
 * @note 0: The idle state of SPI_CLK is low.
 *       1: The idle state of SPI_CLK is high.
 * @note Valid only for SPI format.
 */
static inline void ll_spi_set_pol_value(spi_regs_t *spix, uint32_t value)
{
    spix->ssicr1 = im_field_write_32(spix->ssicr1,
                                     SSICR1_POL_MASK,
                                     SSICR1_POL_SHIFT,
                                     value);
}

/**
 * @brief Read POL value.
 * @param spix SPI register block pointer.
 * @return Polarity value, refer to the description of ll_spi_set_pol_value for details.
 */
static inline uint32_t ll_spi_get_pol_value(const spi_regs_t *spix)
{
    return (spix->ssicr1 & SSICR1_POL_MASK) != 0U;
}

/* ==========================================================================
 * SSISR — Status Register (0x000C)
 * ========================================================================== */

/**
 * @brief Clear transfer-end flag (END).
 * @param spix SPI register block pointer.
 * @note Write 0 to clear.
 */
static inline void ll_spi_clear_end(spi_regs_t *spix)
{
    spix->ssisr = ~SSISR_END_CLEAR_MASK;
}

/**
 * @brief Read DMA TX request status when T-FIFO is half empty.
 * @param spix SPI register block pointer.
 * @return 0 when DMA TX request is active.
 */
static inline uint32_t ll_spi_get_treqn_dma_status(const spi_regs_t *spix)
{
    return (spix->ssisr & SSISR_TREQN_DMA_MASK) != 0U;
}

/**
 * @brief Read TREQN status.
 * @param spix SPI register block pointer.
 * @return TREQN value.
 */
static inline uint32_t ll_spi_get_treqn_status(const spi_regs_t *spix)
{
    return (spix->ssisr & SSISR_TREQN_MASK) != 0U;
}

/**
 * @brief Read TX FIFO surplus status.
 * @param spix SPI register block pointer.
 * @return Non-zero when in surplus mode.
 */
static inline uint32_t ll_spi_get_tsurplus_status(const spi_regs_t *spix)
{
    return (spix->ssisr & SSISR_TSURPLUS_MASK) != 0U;
}

/**
 * @brief Read DMA RX request status when R-FIFO is half full.
 * @param spix SPI register block pointer.
 * @return 0 when DMA RX request is active.
 */
static inline uint32_t ll_spi_get_rreqn_dma_status(const spi_regs_t *spix)
{
    return (spix->ssisr & SSISR_RREQN_DMA_MASK) != 0U;
}

/**
 * @brief Read RREQN status.
 * @param spix SPI register block pointer.
 * @return RREQN value.
 */
static inline uint32_t ll_spi_get_rreqn_status(const spi_regs_t *spix)
{
    return (spix->ssisr & SSISR_RREQN_MASK) != 0U;
}

/**
 * @brief Read RX FIFO surplus status.
 * @param spix SPI register block pointer.
 * @return Non-zero when in surplus mode.
 */
static inline uint32_t ll_spi_get_rsurplus_status(const spi_regs_t *spix)
{
    return (spix->ssisr & SSISR_RSURPLUS_MASK) != 0U;
}

/**
 * @brief Read TX FIFO data amount.
 * @param spix SPI register block pointer.
 * @return Number of words in TX FIFO.
 */
static inline uint32_t ll_spi_get_tfifo_num(const spi_regs_t *spix)
{
    return im_field_read_32(spix->ssisr,
                            SSISR_TFIFO_NUM_MASK,
                            SSISR_TFIFO_NUM_SHIFT);
}

/**
 * @brief Read RX FIFO data amount.
 * @param spix SPI register block pointer.
 * @return Number of words in RX FIFO.
 */
static inline uint32_t ll_spi_get_rfifo_num(const spi_regs_t *spix)
{
    return im_field_read_32(spix->ssisr,
                            SSISR_RFIFO_NUM_MASK,
                            SSISR_RFIFO_NUM_SHIFT);
}

/**
 * @brief Read transfer-end flag.
 * @param spix SPI register block pointer.
 * @return Non-zero when transfer has ended.
 */
static inline uint32_t ll_spi_get_end_flag(const spi_regs_t *spix)
{
    return (spix->ssisr & SSISR_END_MASK) != 0U;
}

/**
 * @brief Get raw SSISR register value.
 * @param spix SPI register block pointer.
 * @return Raw SSISR register value.
 */
static inline uint32_t ll_spi_status_raw_get(const spi_regs_t *spix)
{
    return spix->ssisr;
}

/**
 * @brief Check if SPI is busy.
 * @param spix SPI register block pointer.
 * @return Non-zero when busy.
 */
static inline bool ll_spi_is_busy(const spi_regs_t *spix)
{
    return (spix->ssisr & SSISR_BUSY_MASK) != 0U;
}

/**
 * @brief Check if TX FIFO is full.
 * @param spix SPI register block pointer.
 * @return Non-zero when full.
 */
static inline bool ll_spi_is_tx_fifo_full(const spi_regs_t *spix)
{
    return (spix->ssisr & SSISR_TFF_MASK) != 0U;
}

/**
 * @brief Check if RX FIFO is empty.
 * @param spix SPI register block pointer.
 * @return Non-zero when empty.
 */
static inline bool ll_spi_is_rx_fifo_empty(const spi_regs_t *spix)
{
    return (spix->ssisr & SSISR_RFE_MASK) != 0U;
}

/**
 * @brief Check if TX FIFO is at or below threshold (TFHE).
 * @param spix SPI register block pointer.
 * @return 0 means data amount in T-FIFO is above the value set in TTRG.
 *         1 means data amount in T-FIFO is at or below the value set in TTRG.
 */
static inline bool ll_spi_is_tfhe(const spi_regs_t *spix)
{
    return (spix->ssisr & SSISR_TFHE_MASK) != 0U;
}

/**
 * @brief Check if RX FIFO is at or above threshold (RFHF).
 * @param spix SPI register block pointer.
 * @return 0 means data amount in R-FIFO is below the value set in RTRG.
 *         1 means data amount in R-FIFO is at or above the value set in RTRG.
 */
static inline bool ll_spi_is_rfhf(const spi_regs_t *spix)
{
    return (spix->ssisr & SSISR_RFHF_MASK) != 0U;
}

/**
 * @brief Check if TX FIFO underrun occurred.
 * @param spix SPI register block pointer.
 * @return Non-zero when underrun occurred.
 */
static inline bool ll_spi_is_tundr(const spi_regs_t *spix)
{
    return (spix->ssisr & SSISR_TUNDR_MASK) != 0U;
}

/**
 * @brief Clear TX FIFO underrun flag.
 * @param spix SPI register block pointer.
 * @note Write 0 to clear. Write 1 has no effect.
 */
static inline void ll_spi_clear_tundr(spi_regs_t *spix)
{
    spix->ssisr &= ~SSISR_TUNDR_MASK;
}

/**
 * @brief Check if RX FIFO overrun occurred.
 * @param spix SPI register block pointer.
 * @return Non-zero when overrun occurred.
 */
static inline bool ll_spi_is_rover(const spi_regs_t *spix)
{
    return (spix->ssisr & SSISR_ROVER_MASK) != 0U;
}

/**
 * @brief Clear RX FIFO overrun flag.
 * @param spix SPI register block pointer.
 * @note Write 0 to clear. Write 1 has no effect.
 */
static inline void ll_spi_clear_rover(spi_regs_t *spix)
{
    spix->ssisr &= ~SSISR_ROVER_MASK;
}

/* ==========================================================================
 * SSIITR — Interval Time Control Register (0x0010)
 * ========================================================================== */

/**
 * @brief Set interval counter clock source (CNTCLK).
 * @param spix SPI register block pointer.
 * @param value 0 for SPI_CLK, 1 for external 32K clock.
 */
static inline void ll_spi_set_cntclk(spi_regs_t *spix, uint32_t value)
{
    spix->ssiitr = im_field_write_32(spix->ssiitr,
                                     SSIITR_CNTCLK_MASK,
                                     SSIITR_CNTCLK_SHIFT,
                                     value);
}

/**
 * @brief Read interval counter clock selection.
 * @param spix SPI register block pointer.
 * @return 0 for SPI_CLK, 1 for external 32K clock.
 */
static inline uint32_t ll_spi_get_cntclk_selection(const spi_regs_t *spix)
{
    return (spix->ssiitr & SSIITR_CNTCLK_MASK) != 0U;
}

/**
 * @brief Set interval time (IVLTM).
 * @param spix SPI register block pointer.
 * @param value Interval time value (15 bits). 0 = normal mode without interval.
 */
static inline void ll_spi_set_ivltm(spi_regs_t *spix, uint32_t value)
{
    spix->ssiitr = im_field_write_32(spix->ssiitr,
                                     SSIITR_IVLTM_MASK,
                                     SSIITR_IVLTM_SHIFT,
                                     value);
}

/**
 * @brief Read IVLTM value.
 * @param spix SPI register block pointer.
 * @return Interval time value.
 */
static inline uint32_t ll_spi_get_ivltm(const spi_regs_t *spix)
{
    return im_field_read_32(spix->ssiitr,
                            SSIITR_IVLTM_MASK,
                            SSIITR_IVLTM_SHIFT);
}

/* ==========================================================================
 * SSIICR — Interval Frame Count Register (0x0014)
 * ========================================================================== */

/**
 * @brief Set interval frame count (ICC).
 * @param spix SPI register block pointer.
 * @param value ICC value (3 bits). Actual frame count = value + 1.
 * @note Only valid under SPI frame format (SSICR1.FMAT != B'000').
 */
static inline void ll_spi_set_icc(spi_regs_t *spix, uint32_t value)
{
    spix->ssiicr = im_field_write_32(spix->ssiicr,
                                     SSIICR_ICC_MASK,
                                     SSIICR_ICC_SHIFT,
                                     value);
}

/**
 * @brief Read ICC value.
 * @param spix SPI register block pointer.
 * @return ICC value.
 */
static inline uint32_t ll_spi_get_icc(const spi_regs_t *spix)
{
    return im_field_read_32(spix->ssiicr,
                            SSIICR_ICC_MASK,
                            SSIICR_ICC_SHIFT);
}

/* ==========================================================================
 * SSIGR — Clock Divider Register (0x0018)
 * ========================================================================== */

/**
 * @brief Set clock divider (CGV).
 * @param spix SPI register block pointer.
 * @param value CGV value (8 bits).
 */
static inline void ll_spi_set_cgv(spi_regs_t *spix, uint32_t value)
{
    spix->ssigr = im_field_write_32(spix->ssigr,
                                    SSIGR_CGV_MASK,
                                    SSIGR_CGV_SHIFT,
                                    value);
}

/**
 * @brief Read CGV value.
 * @param spix SPI register block pointer.
 * @return CGV value.
 */
static inline uint32_t ll_spi_get_cgv(const spi_regs_t *spix)
{
    return im_field_read_32(spix->ssigr,
                            SSIGR_CGV_MASK,
                            SSIGR_CGV_SHIFT);
}

/* ==========================================================================
 * SSIRCNT — Receive Count Register (0x001C)
 * ========================================================================== */

/**
 * @brief Set receive count (RCNT).
 * @param spix SPI register block pointer.
 * @param value RCNT value (16 bits).
 */
static inline void ll_spi_set_rcnt(spi_regs_t *spix, uint32_t value)
{
    spix->ssircnt = im_field_write_32(spix->ssircnt,
                                      SSIRCNT_RCNT_MASK,
                                      SSIRCNT_RCNT_SHIFT,
                                      value);
}

/**
 * @brief Read RCNT value.
 * @param spix SPI register block pointer.
 * @return RCNT value.
 */
static inline uint32_t ll_spi_get_rcnt(const spi_regs_t *spix)
{
    return im_field_read_32(spix->ssircnt,
                            SSIRCNT_RCNT_MASK,
                            SSIRCNT_RCNT_SHIFT);
}

/* ==========================================================================
 * SSITEN — Surplus Enable Register (0x0020)
 * ========================================================================== */

/**
 * @brief Enable RX FIFO surplus processing.
 * @param spix SPI register block pointer.
 */
static inline void ll_spi_enable_sen_rff(spi_regs_t *spix)
{
    spix->ssiten |= SSITEN_SEN_RFF_MASK;
}

/**
 * @brief Disable RX FIFO surplus processing.
 * @param spix SPI register block pointer.
 */
static inline void ll_spi_disable_sen_rff(spi_regs_t *spix)
{
    spix->ssiten &= ~SSITEN_SEN_RFF_MASK;
}

/**
 * @brief Read SEN_RFF status.
 * @param spix SPI register block pointer.
 * @return true when enabled.
 */
static inline bool ll_spi_sen_rff_is_enabled(const spi_regs_t *spix)
{
    return (spix->ssiten & SSITEN_SEN_RFF_MASK) != 0U;
}

/**
 * @brief Enable TX FIFO surplus processing.
 * @param spix SPI register block pointer.
 */
static inline void ll_spi_enable_sen_tff(spi_regs_t *spix)
{
    spix->ssiten |= SSITEN_SEN_TFF_MASK;
}

/**
 * @brief Disable TX FIFO surplus processing.
 * @param spix SPI register block pointer.
 */
static inline void ll_spi_disable_sen_tff(spi_regs_t *spix)
{
    spix->ssiten &= ~SSITEN_SEN_TFF_MASK;
}

/**
 * @brief Read SEN_TFF status.
 * @param spix SPI register block pointer.
 * @return true when enabled.
 */
static inline bool ll_spi_sen_tff_is_enabled(const spi_regs_t *spix)
{
    return (spix->ssiten & SSITEN_SEN_TFF_MASK) != 0U;
}

/* ==========================================================================
 * SSITLOAD — Surplus Load Register (0x0024)
 * ========================================================================== */

/**
 * @brief Reset RX FIFO surplus counter.
 * @param spix SPI register block pointer.
 */
static inline void ll_spi_reset_sld_rff(spi_regs_t *spix)
{
    spix->ssitload = SSITLOAD_SLD_RFF_MASK;
}

/**
 * @brief Reset TX FIFO surplus counter.
 * @param spix SPI register block pointer.
 */
static inline void ll_spi_reset_sld_tff(spi_regs_t *spix)
{
    spix->ssitload = SSITLOAD_SLD_TFF_MASK;
}

/* ==========================================================================
 * SSITCNT — Surplus Count Register (0x0028)
 * ========================================================================== */

/**
 * @brief Set remaining data count (SNUM).
 * @param spix SPI register block pointer.
 * @param value SNUM value (16 bits).
 */
static inline void ll_spi_set_snum(spi_regs_t *spix, uint32_t value)
{
    spix->ssitcnt = im_field_write_32(spix->ssitcnt,
                                      SSITCNT_SNUM_MASK,
                                      SSITCNT_SNUM_SHIFT,
                                      value);
}

/**
 * @brief Read SNUM value.
 * @param spix SPI register block pointer.
 * @return SNUM value.
 */
static inline uint32_t ll_spi_get_snum(const spi_regs_t *spix)
{
    return im_field_read_32(spix->ssitcnt,
                            SSITCNT_SNUM_MASK,
                            SSITCNT_SNUM_SHIFT);
}

/**
 * @brief Set total data count which needs to be transmitted (TNUM).
 * @param spix SPI register block pointer.
 * @param value TNUM value (16 bits).
 */
static inline void ll_spi_set_tnum(spi_regs_t *spix, uint32_t value)
{
    spix->ssitcnt = im_field_write_32(spix->ssitcnt,
                                      SSITCNT_TNUM_MASK,
                                      SSITCNT_TNUM_SHIFT,
                                      value);
}

/**
 * @brief Read TNUM value.
 * @param spix SPI register block pointer.
 * @return TNUM value.
 */
static inline uint32_t ll_spi_get_tnum(const spi_regs_t *spix)
{
    return im_field_read_32(spix->ssitcnt,
                            SSITCNT_TNUM_MASK,
                            SSITCNT_TNUM_SHIFT);
}

#ifdef __cplusplus
}
#endif

#endif /* LL_SPI_H */
