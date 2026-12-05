/**
 * @file ll_aic.h
 * @brief Inline low-level helpers for the G32S10 AIC register block.
 * @note LL APIs do not validate parameters. The caller must pass a valid
 *       aic_regs_t instance and values within the ranges documented in each
 *       parameter description.
 */
#ifndef LL_AIC_H
#define LL_AIC_H

#include "aic_regs.h"
#include "im_mmio.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief AICSR write-zero-to-clear error flags. */
#define LL_AIC_SR_W0C_MASK (AIC_SR_ROR_MASK | AIC_SR_TUR_MASK | AIC_SR_TFLOR_MASK)

/** @brief AICCR playback, capture, and loop stream enable bits. */
#define LL_AIC_CR_STREAM_ENABLE_MASK (AIC_CR_ETFL_MASK | \
                                      AIC_CR_ERPL_MASK | \
                                      AIC_CR_EREC_MASK)

/** @brief AICCR TX, RX, and loop DMA request enable bits. */
#define LL_AIC_CR_DMA_REQUEST_ENABLE_MASK (AIC_CR_TLDMS_MASK | \
                                           AIC_CR_RDMS_MASK |  \
                                           AIC_CR_TDMS_MASK)

/** @brief AICCR FIFO service and FIFO error interrupt enable bits. */
#define LL_AIC_CR_INTERRUPT_ENABLE_MASK (AIC_CR_ETFLOR_MASK | \
                                         AIC_CR_ETFLS_MASK |  \
                                         AIC_CR_EROR_MASK |   \
                                         AIC_CR_ETUR_MASK |   \
                                         AIC_CR_ERFS_MASK |   \
                                         AIC_CR_ETFS_MASK)

/**
 * @brief AICCR runtime control bits that can be disabled without changing
 *        stream format, channel, or data-conversion configuration.
 */
#define LL_AIC_CR_RUNTIME_ENABLE_MASK (LL_AIC_CR_STREAM_ENABLE_MASK |      \
                                       LL_AIC_CR_DMA_REQUEST_ENABLE_MASK | \
                                       LL_AIC_CR_INTERRUPT_ENABLE_MASK |   \
                                       AIC_CR_ENLBF_MASK)

/**
 * @brief Check whether a pointer refers to a supported AIC instance.
 * @param aicx AIC register block pointer.
 * @return true when @p aicx is a known AIC instance, otherwise false.
 */
static inline bool ll_aic_is_instance(const aic_regs_t *aicx)
{
    return aicx == AIC;
}

/* ---- AICFR (0x00) ---- */

/** @brief Read the full AICFR register value. */
static inline uint32_t ll_aic_get_fr(const aic_regs_t *aicx)
{
    return aicx->aicfr;
}

/** @brief Write the full AICFR register value. */
static inline void ll_aic_set_fr(aic_regs_t *aicx,
                                 uint32_t value)
{
    aicx->aicfr = value;
}

/**
 * @brief Assert the internal codec reset via AIC (bit 31).
 */
static inline void ll_aic_internal_codec_reset_assert(aic_regs_t *aicx)
{
    aicx->aicfr |= AIC_FR_CODEC_SRST_MASK;
}

/**
 * @brief Deassert the internal codec reset via AIC (bit 31).
 */
static inline void ll_aic_internal_codec_reset_deassert(aic_regs_t *aicx)
{
    aicx->aicfr &= ~AIC_FR_CODEC_SRST_MASK;
}

/**
 * @brief Route ADC data directly to DAC, with RX clock synchronised to TX (bit 29).
 */
static inline void ll_aic_set_adc_to_dac_loop(aic_regs_t *aicx)
{
    aicx->aicfr |= AIC_FR_AD2DA_LOOP_MASK;
}

/**
 * @brief Restore normal independent ADC and DAC operation (bit 29).
 */
static inline void ll_aic_set_normal_operation(aic_regs_t *aicx)
{
    aicx->aicfr &= ~AIC_FR_AD2DA_LOOP_MASK;
}

/**
 * @brief Set the RX FIFO trigger threshold (bits 28:24).
 * @param threshold RFTH field value (0–31); actual threshold = (RFTH + 1) * 2.
 * @note Performs a read-modify-write on AICFR. Not safe to call from an ISR
 *       that may access other fields in the same register.
 */
static inline void ll_aic_set_rx_fifo_threshold(aic_regs_t *aicx,
                                                uint32_t threshold)
{
    im_mmio_field_write_32((uintptr_t)&aicx->aicfr,
                           AIC_FR_RFTH_MASK,
                           AIC_FR_RFTH_SHIFT,
                           threshold);
}

/**
 * @brief Set the TX FIFO trigger threshold (bits 20:16).
 * @param threshold TFTH field value (0–31); actual threshold = TFTH * 2.
 * @note Performs a read-modify-write on AICFR. Not safe to call from an ISR
 *       that may access other fields in the same register.
 */
static inline void ll_aic_set_tx_fifo_threshold(aic_regs_t *aicx,
                                                uint32_t threshold)
{
    im_mmio_field_write_32((uintptr_t)&aicx->aicfr,
                           AIC_FR_TFTH_MASK,
                           AIC_FR_TFTH_SHIFT,
                           threshold);
}

/**
 * @brief Read the TX FIFO reset status (bit 14).
 * @return true while the TX FIFO reset is in progress.
 * @note After calling ll_aic_reset_assert(), poll this bit until it returns false.
 */
static inline bool ll_aic_get_tx_fifo_reset_status(const aic_regs_t *aicx)
{
    return im_mmio_read_bit_32((uintptr_t)&aicx->aicfr,
                               AIC_FR_RST_O_STATUS_SHIFT) != 0U;
}

/**
 * @brief Read the RX FIFO reset status (bit 13).
 * @return true while the RX FIFO reset is in progress.
 * @note After calling ll_aic_reset_assert(), poll this bit until it returns false.
 */
static inline bool ll_aic_get_rx_fifo_reset_status(const aic_regs_t *aicx)
{
    return im_mmio_read_bit_32((uintptr_t)&aicx->aicfr,
                               AIC_FR_RST_I_STATUS_SHIFT) != 0U;
}

/**
 * @brief Select big-endian format for capture data (bit 12).
 */
static inline void ll_aic_set_big_endian(aic_regs_t *aicx)
{
    aicx->aicfr |= AIC_FR_MSB_MASK;
}

/**
 * @brief Select little-endian format for capture data (bit 12).
 */
static inline void ll_aic_set_little_endian(aic_regs_t *aicx)
{
    aicx->aicfr &= ~AIC_FR_MSB_MASK;
}

/**
 * @brief Select 6-wire mode — independent TX and RX clocks (bit 8).
 * @note Only valid when using an external codec.
 */
static inline void ll_aic_set_six_wire_mode(aic_regs_t *aicx)
{
    aicx->aicfr |= AIC_FR_DMODE_MASK;
}

/**
 * @brief Select 4-wire mode — shared TX/RX clock (bit 8).
 */
static inline void ll_aic_set_four_wire_mode(aic_regs_t *aicx)
{
    aicx->aicfr &= ~AIC_FR_DMODE_MASK;
}

/**
 * @brief Select the internal codec for the TX playback path (bit 7).
 */
static inline void ll_aic_select_internal_codec_tx(aic_regs_t *aicx)
{
    aicx->aicfr |= AIC_FR_ICDC_T_MASK;
}

/**
 * @brief Select the external I2S codec for the TX playback path (bit 7).
 */
static inline void ll_aic_select_external_codec_tx(aic_regs_t *aicx)
{
    aicx->aicfr &= ~AIC_FR_ICDC_T_MASK;
}

/**
 * @brief Replay the last sample on TX FIFO underrun (bit 6).
 */
static inline void ll_aic_set_underrun_last_sample(aic_regs_t *aicx)
{
    aicx->aicfr |= AIC_FR_LSMP_MASK;
}

/**
 * @brief Output zero on TX FIFO underrun (bit 6).
 */
static inline void ll_aic_set_underrun_zero(aic_regs_t *aicx)
{
    aicx->aicfr &= ~AIC_FR_LSMP_MASK;
}

/**
 * @brief Select the internal codec for the RX capture path (bit 5).
 */
static inline void ll_aic_select_internal_codec_rx(aic_regs_t *aicx)
{
    aicx->aicfr |= AIC_FR_ICDC_R_MASK;
}

/**
 * @brief Select the external I2S codec for the RX capture path (bit 5).
 */
static inline void ll_aic_select_external_codec_rx(aic_regs_t *aicx)
{
    aicx->aicfr &= ~AIC_FR_ICDC_R_MASK;
}

/**
 * @brief Select the audio unit — I2S/MSB-justified format (bit 4).
 * @note 0 is reserved per spec. Change only when BIT_CLK is stopped.
 */
static inline void ll_aic_select_audio_unit(aic_regs_t *aicx)
{
    aicx->aicfr |= AIC_FR_AUSEL_MASK;
}

/**
 * @brief Assert the AIC core reset (bit 3, write-only — always reads 0).
 * @note Write 1 to trigger reset. The reset completes automatically;
 *       poll ll_aic_get_tx_fifo_reset_status / ll_aic_get_rx_fifo_reset_status
 *       until they return false. Writing 0 has no effect.
 */
static inline void ll_aic_reset_assert(aic_regs_t *aicx)
{
    aicx->aicfr |= AIC_FR_RST_MASK;
}

/**
 * @brief Set AIC as the TX bit-clock master (bit 2).
 */
static inline void ll_aic_set_tx_master(aic_regs_t *aicx)
{
    aicx->aicfr |= AIC_FR_TMASTER_MASK;
}

/**
 * @brief Set AIC as the TX bit-clock slave (bit 2).
 */
static inline void ll_aic_set_tx_slave(aic_regs_t *aicx)
{
    aicx->aicfr &= ~AIC_FR_TMASTER_MASK;
}

/**
 * @brief Set AIC as the RX bit-clock master (bit 1).
 */
static inline void ll_aic_set_rx_master(aic_regs_t *aicx)
{
    aicx->aicfr |= AIC_FR_RMASTER_MASK;
}

/**
 * @brief Set AIC as the RX bit-clock slave (bit 1).
 */
static inline void ll_aic_set_rx_slave(aic_regs_t *aicx)
{
    aicx->aicfr &= ~AIC_FR_RMASTER_MASK;
}

/**
 * @brief Enable the AIC module (bit 0).
 */
static inline void ll_aic_enable(aic_regs_t *aicx)
{
    aicx->aicfr |= AIC_FR_ENB_MASK;
}

/**
 * @brief Disable the AIC module (bit 0).
 */
static inline void ll_aic_disable(aic_regs_t *aicx)
{
    aicx->aicfr &= ~AIC_FR_ENB_MASK;
}

/**
 * @brief Check whether the AIC module is enabled (bit 0).
 * @return true when ENB is set, otherwise false.
 */
static inline bool ll_aic_is_enabled(const aic_regs_t *aicx)
{
    return im_mmio_read_bit_32((uintptr_t)&aicx->aicfr, AIC_FR_ENB_SHIFT) != 0U;
}

/**
 * @brief Check whether the AIC drives the TX bit clock (bit 2).
 * @return true when TX is master, otherwise false.
 */
static inline bool ll_aic_is_tx_master(const aic_regs_t *aicx)
{
    return im_mmio_read_bit_32((uintptr_t)&aicx->aicfr,
                               AIC_FR_TMASTER_SHIFT) != 0U;
}

/**
 * @brief Check whether the AIC drives the RX bit clock (bit 1).
 * @return true when RX is master, otherwise false.
 */
static inline bool ll_aic_is_rx_master(const aic_regs_t *aicx)
{
    return im_mmio_read_bit_32((uintptr_t)&aicx->aicfr,
                               AIC_FR_RMASTER_SHIFT) != 0U;
}

/* ---- AICCR (0x04) ---- */

/** @brief Read the full AICCR register value. */
static inline uint32_t ll_aic_get_cr(const aic_regs_t *aicx)
{
    return aicx->aiccr;
}

/** @brief Write the full AICCR register value. */
static inline void ll_aic_set_cr(aic_regs_t *aicx,
                                 uint32_t value)
{
    aicx->aiccr = value;
}

/**
 * @brief Disable all AICCR runtime controls in one read-modify-write.
 * @note This disables playback, capture, loop capture, DMA requests, FIFO
 *       interrupts, and ENLBF internal self-loop. It preserves format and
 *       channel configuration and does not change AICFR.ENB.
 */
static inline void ll_aic_disable_runtime_controls(aic_regs_t *aicx)
{
    aicx->aiccr &= ~LL_AIC_CR_RUNTIME_ENABLE_MASK;
}

/**
 * @brief Enable loop FIFO overrun interrupt (bit 31).
 */
static inline void ll_aic_enable_loop_fifo_overrun_irq(aic_regs_t *aicx)
{
    aicx->aiccr |= AIC_CR_ETFLOR_MASK;
}

/**
 * @brief Disable loop FIFO overrun interrupt (bit 31).
 */
static inline void ll_aic_disable_loop_fifo_overrun_irq(aic_regs_t *aicx)
{
    aicx->aiccr &= ~AIC_CR_ETFLOR_MASK;
}

/**
 * @brief Enable loop FIFO service interrupt (bit 30).
 */
static inline void ll_aic_enable_loop_fifo_service_irq(aic_regs_t *aicx)
{
    aicx->aiccr |= AIC_CR_ETFLS_MASK;
}

/**
 * @brief Disable loop FIFO service interrupt (bit 30).
 */
static inline void ll_aic_disable_loop_fifo_service_irq(aic_regs_t *aicx)
{
    aicx->aiccr &= ~AIC_CR_ETFLS_MASK;
}

/**
 * @brief Read the en2old bit (bit 29).
 * @return true when set, false for normal operation.
 */
static inline bool ll_aic_get_en2old(const aic_regs_t *aicx)
{
    return (aicx->aiccr & AIC_CR_EN2OLD_MASK) != 0U;
}

/**
 * @brief Clear the en2old bit (bit 29).
 */
static inline void ll_aic_clear_en2old(aic_regs_t *aicx)
{
    aicx->aiccr &= ~AIC_CR_EN2OLD_MASK;
}

/**
 * @brief Select packed mode — two 16-bit samples per 32-bit word (bit 28).
 * @note Only valid for 16-bit sample size.
 */
static inline void ll_aic_set_packed_mode(aic_regs_t *aicx)
{
    aicx->aiccr |= AIC_CR_PACK16_MASK;
}

/**
 * @brief Select unpacked mode — one 16-bit sample per word, LSB-aligned (bit 28).
 */
static inline void ll_aic_set_unpacked_mode(aic_regs_t *aicx)
{
    aicx->aiccr &= ~AIC_CR_PACK16_MASK;
}

/**
 * @brief Enable echo cancellation mode — record left channel only (bit 27).
 */
static inline void ll_aic_enable_echo_cancellation(aic_regs_t *aicx)
{
    aicx->aiccr |= AIC_CR_EXCODEC_MASK;
}

/**
 * @brief Disable echo cancellation mode (bit 27).
 */
static inline void ll_aic_disable_echo_cancellation(aic_regs_t *aicx)
{
    aicx->aiccr &= ~AIC_CR_EXCODEC_MASK;
}

/**
 * @brief Set the output channel count (bits 26:24).
 * @param channels 0 = 1 channel (mono), 1 = 2 channels (stereo); others reserved.
 * @note Performs a read-modify-write on AICCR. Not ISR-safe.
 */
static inline void ll_aic_set_channel_count(aic_regs_t *aicx,
                                            uint32_t channels)
{
    im_mmio_field_write_32((uintptr_t)&aicx->aiccr,
                           AIC_CR_CHANNEL_MASK,
                           AIC_CR_CHANNEL_SHIFT,
                           channels);
}

/**
 * @brief Enable TX FIFO loopback trigger (bit 23).
 */
static inline void ll_aic_enable_tx_fifo_loopback(aic_regs_t *aicx)
{
    aicx->aiccr |= AIC_CR_ETFL_MASK;
}

/**
 * @brief Disable TX FIFO loopback trigger (bit 23).
 */
static inline void ll_aic_disable_tx_fifo_loopback(aic_regs_t *aicx)
{
    aicx->aiccr &= ~AIC_CR_ETFL_MASK;
}

/**
 * @brief Enable TX DMA gating via loop FIFO threshold (bit 22).
 */
static inline void ll_aic_enable_tx_loopback_dma(aic_regs_t *aicx)
{
    aicx->aiccr |= AIC_CR_TLDMS_MASK;
}

/**
 * @brief Disable TX DMA gating via loop FIFO threshold (bit 22).
 */
static inline void ll_aic_disable_tx_loopback_dma(aic_regs_t *aicx)
{
    aicx->aiccr &= ~AIC_CR_TLDMS_MASK;
}

/**
 * @brief Set the output sample size encoding for playback (bits 21:19).
 * @param oss Output sample size (0 = 8-bit, 1 = 16-bit, 2 = 18-bit, 3 = 20-bit, 4 = 24-bit).
 * @note Performs a read-modify-write on AICCR. Not ISR-safe.
 */
static inline void ll_aic_set_output_sample_size(aic_regs_t *aicx,
                                                 uint32_t oss)
{
    im_mmio_field_write_32((uintptr_t)&aicx->aiccr,
                           AIC_CR_OSS_MASK,
                           AIC_CR_OSS_SHIFT,
                           oss);
}

/**
 * @brief Set the input sample size encoding for capture (bits 18:16).
 * @param iss Input sample size (0 = 8-bit, 1 = 16-bit, 2 = 18-bit, 3 = 20-bit, 4 = 24-bit).
 * @note Performs a read-modify-write on AICCR. Not ISR-safe.
 */
static inline void ll_aic_set_input_sample_size(aic_regs_t *aicx,
                                                uint32_t iss)
{
    im_mmio_field_write_32((uintptr_t)&aicx->aiccr,
                           AIC_CR_ISS_MASK,
                           AIC_CR_ISS_SHIFT,
                           iss);
}

/**
 * @brief Enable RX DMA request generation (bit 15).
 */
static inline void ll_aic_enable_rx_dma(aic_regs_t *aicx)
{
    aicx->aiccr |= AIC_CR_RDMS_MASK;
}

/**
 * @brief Disable RX DMA request generation (bit 15).
 */
static inline void ll_aic_disable_rx_dma(aic_regs_t *aicx)
{
    aicx->aiccr &= ~AIC_CR_RDMS_MASK;
}

/**
 * @brief Enable TX DMA request generation (bit 14).
 */
static inline void ll_aic_enable_tx_dma(aic_regs_t *aicx)
{
    aicx->aiccr |= AIC_CR_TDMS_MASK;
}

/**
 * @brief Disable TX DMA request generation (bit 14).
 */
static inline void ll_aic_disable_tx_dma(aic_regs_t *aicx)
{
    aicx->aiccr &= ~AIC_CR_TDMS_MASK;
}

/**
 * @brief Set the mono channel selection for capture (bits 13:12).
 * @param mono_ctr 0 = stereo, 1 = right only, 2 = left only; 3 reserved.
 * @note Performs a read-modify-write on AICCR. Not ISR-safe.
 */
static inline void ll_aic_set_mono_capture(aic_regs_t *aicx,
                                           uint32_t mono_ctr)
{
    im_mmio_field_write_32((uintptr_t)&aicx->aiccr,
                           AIC_CR_MONOCTR_MASK,
                           AIC_CR_MONOCTR_SHIFT,
                           mono_ctr);
}

/**
 * @brief Enable mono-to-stereo expansion on the playback path (bit 11).
 * @note Only valid in stereo mode. Takes effect immediately; configure before playback starts.
 */
static inline void ll_aic_enable_mono_to_stereo(aic_regs_t *aicx)
{
    aicx->aiccr |= AIC_CR_M2S_MASK;
}

/**
 * @brief Disable mono-to-stereo expansion (bit 11).
 */
static inline void ll_aic_disable_mono_to_stereo(aic_regs_t *aicx)
{
    aicx->aiccr &= ~AIC_CR_M2S_MASK;
}

/**
 * @brief Enable endian conversion — swap high/low bytes of 16-bit samples (bit 10).
 */
static inline void ll_aic_enable_endian_swap(aic_regs_t *aicx)
{
    aicx->aiccr |= AIC_CR_ENDSW_MASK;
}

/**
 * @brief Disable endian conversion (bit 10).
 */
static inline void ll_aic_disable_endian_swap(aic_regs_t *aicx)
{
    aicx->aiccr &= ~AIC_CR_ENDSW_MASK;
}

/**
 * @brief Enable signed/unsigned format conversion (bit 9).
 * @note When enabled, the MSB of each sample is inverted.
 */
static inline void ll_aic_enable_sign_convert(aic_regs_t *aicx)
{
    aicx->aiccr |= AIC_CR_ASVTSU_MASK;
}

/**
 * @brief Disable signed/unsigned format conversion (bit 9).
 */
static inline void ll_aic_disable_sign_convert(aic_regs_t *aicx)
{
    aicx->aiccr &= ~AIC_CR_ASVTSU_MASK;
}

/**
 * @brief Flush the TX FIFO (bit 8, write-only — always reads 0).
 */
static inline void ll_aic_flush_tx_fifo(aic_regs_t *aicx)
{
    aicx->aiccr |= AIC_CR_TFLUSH_MASK;
}

/**
 * @brief Flush the RX FIFO (bit 7, write-only — always reads 0).
 */
static inline void ll_aic_flush_rx_fifo(aic_regs_t *aicx)
{
    aicx->aiccr |= AIC_CR_RFLUSH_MASK;
}

/**
 * @brief Enable RX overrun interrupt (bit 6).
 */
static inline void ll_aic_enable_rx_overrun_irq(aic_regs_t *aicx)
{
    aicx->aiccr |= AIC_CR_EROR_MASK;
}

/**
 * @brief Disable RX overrun interrupt (bit 6).
 */
static inline void ll_aic_disable_rx_overrun_irq(aic_regs_t *aicx)
{
    aicx->aiccr &= ~AIC_CR_EROR_MASK;
}

/**
 * @brief Enable TX underrun interrupt (bit 5).
 */
static inline void ll_aic_enable_tx_underrun_irq(aic_regs_t *aicx)
{
    aicx->aiccr |= AIC_CR_ETUR_MASK;
}

/**
 * @brief Disable TX underrun interrupt (bit 5).
 */
static inline void ll_aic_disable_tx_underrun_irq(aic_regs_t *aicx)
{
    aicx->aiccr &= ~AIC_CR_ETUR_MASK;
}

/**
 * @brief Enable RX FIFO service request interrupt (bit 4).
 */
static inline void ll_aic_enable_rx_fifo_service_irq(aic_regs_t *aicx)
{
    aicx->aiccr |= AIC_CR_ERFS_MASK;
}

/**
 * @brief Disable RX FIFO service request interrupt (bit 4).
 */
static inline void ll_aic_disable_rx_fifo_service_irq(aic_regs_t *aicx)
{
    aicx->aiccr &= ~AIC_CR_ERFS_MASK;
}

/**
 * @brief Enable TX FIFO service request interrupt (bit 3).
 */
static inline void ll_aic_enable_tx_fifo_service_irq(aic_regs_t *aicx)
{
    aicx->aiccr |= AIC_CR_ETFS_MASK;
}

/**
 * @brief Disable TX FIFO service request interrupt (bit 3).
 */
static inline void ll_aic_disable_tx_fifo_service_irq(aic_regs_t *aicx)
{
    aicx->aiccr &= ~AIC_CR_ETFS_MASK;
}

/**
 * @brief Enable AIC internal loopback for testing (bit 2).
 * @note Regular playback and capture are disabled when loopback is enabled.
 */
static inline void ll_aic_enable_loopback(aic_regs_t *aicx)
{
    aicx->aiccr |= AIC_CR_ENLBF_MASK;
}

/**
 * @brief Disable AIC internal loopback (bit 2).
 */
static inline void ll_aic_disable_loopback(aic_regs_t *aicx)
{
    aicx->aiccr &= ~AIC_CR_ENLBF_MASK;
}

/**
 * @brief Enable playback — allow audio samples to be sent (bit 1).
 */
static inline void ll_aic_enable_playback(aic_regs_t *aicx)
{
    aicx->aiccr |= AIC_CR_ERPL_MASK;
}

/**
 * @brief Disable playback (bit 1).
 */
static inline void ll_aic_disable_playback(aic_regs_t *aicx)
{
    aicx->aiccr &= ~AIC_CR_ERPL_MASK;
}

/**
 * @brief Enable capture — allow audio samples to be received (bit 0).
 */
static inline void ll_aic_enable_capture(aic_regs_t *aicx)
{
    aicx->aiccr |= AIC_CR_EREC_MASK;
}

/**
 * @brief Disable capture (bit 0).
 */
static inline void ll_aic_disable_capture(aic_regs_t *aicx)
{
    aicx->aiccr &= ~AIC_CR_EREC_MASK;
}

/* ---- I2SCR (0x10) — only valid when AICFR.AUSEL = 1 ---- */

/** @brief Read the full I2SCR register value. */
static inline uint32_t ll_aic_get_i2s_cr(const aic_regs_t *aicx)
{
    return aicx->i2scr;
}

/** @brief Write the full I2SCR register value. */
static inline void ll_aic_set_i2s_cr(aic_regs_t *aicx,
                                     uint32_t value)
{
    aicx->i2scr = value;
}

/**
 * @brief Read whether the left channel is being recorded (bit 31, read-only).
 * @return true for left channel, false for right channel.
 */
static inline bool ll_aic_get_i2s_first_channel_left(const aic_regs_t *aicx)
{
    return (aicx->i2scr & AIC_I2S_CR_FIRSTCHN_LEFT_MASK) != 0U;
}

/**
 * @brief Mark the recorded first channel as left (bit 31).
 */
static inline void ll_aic_set_i2s_first_channel_left(aic_regs_t *aicx)
{
    aicx->i2scr |= AIC_I2S_CR_FIRSTCHN_LEFT_MASK;
}

/**
 * @brief Set right-channel-first frame order — RL mode (bit 17).
 * @note Only valid in stereo mode. Takes effect immediately; configure before playback starts.
 */
static inline void ll_aic_set_i2s_right_first(aic_regs_t *aicx)
{
    aicx->i2scr |= AIC_I2S_CR_RFIRST_MASK;
}

/**
 * @brief Set left-channel-first frame order — LR mode (bit 17).
 * @note Only valid in stereo mode. Takes effect immediately; configure before playback starts.
 */
static inline void ll_aic_set_i2s_left_first(aic_regs_t *aicx)
{
    aicx->i2scr &= ~AIC_I2S_CR_RFIRST_MASK;
}

/**
 * @brief Swap left/right channels in 16-bit packed stereo mode (bit 16).
 * @note Only valid when PACK16 = 1 and CHANNEL = stereo.
 */
static inline void ll_aic_enable_i2s_lr_swap(aic_regs_t *aicx)
{
    aicx->i2scr |= AIC_I2S_CR_SWLH_MASK;
}

/**
 * @brief Restore normal left/right channel order (bit 16).
 */
static inline void ll_aic_disable_i2s_lr_swap(aic_regs_t *aicx)
{
    aicx->i2scr &= ~AIC_I2S_CR_SWLH_MASK;
}

/**
 * @brief Select standard I2S operation mode (bit 0).
 */
static inline void ll_aic_set_i2s_mode(aic_regs_t *aicx)
{
    aicx->i2scr &= ~AIC_I2S_CR_AMSL_MASK;
}

/**
 * @brief Select MSB-justified operation mode (bit 0).
 */
static inline void ll_aic_set_msb_justified_mode(aic_regs_t *aicx)
{
    aicx->i2scr |= AIC_I2S_CR_AMSL_MASK;
}

/* ---- AICSR (0x14) ---- */

/** @brief Read the full AICSR register value. */
static inline uint32_t ll_aic_get_sr(const aic_regs_t *aicx)
{
    return aicx->aicsr;
}

/**
 * @brief Read the RX FIFO level — number of occupied entries (bits 30:24).
 * @return RX FIFO level value (0–64 valid; 65–127 reserved).
 */
static inline uint32_t ll_aic_get_rx_fifo_level(const aic_regs_t *aicx)
{
    return (aicx->aicsr & AIC_SR_RFL_MASK) >> AIC_SR_RFL_SHIFT;
}

/**
 * @brief Read the loopback FIFO level — number of occupied entries (bits 20:15).
 * @return Loop FIFO level value (0–32).
 */
static inline uint32_t ll_aic_get_loop_fifo_level(const aic_regs_t *aicx)
{
    return (aicx->aicsr & AIC_SR_TFLL_MASK) >> AIC_SR_TFLL_SHIFT;
}

/**
 * @brief Read the TX FIFO level — number of occupied entries (bits 14:8).
 * @return TX FIFO level value (0–64 valid; 65–127 reserved).
 */
static inline uint32_t ll_aic_get_tx_fifo_level(const aic_regs_t *aicx)
{
    return (aicx->aicsr & AIC_SR_TFL_MASK) >> AIC_SR_TFL_SHIFT;
}

/**
 * @brief Read the RX overrun flag (bit 6).
 * @return true when an RX overrun has occurred.
 */
static inline bool ll_aic_get_rx_overrun(const aic_regs_t *aicx)
{
    return (aicx->aicsr & AIC_SR_ROR_MASK) != 0U;
}

/**
 * @brief Clear the RX overrun flag (bit 6, write-0-to-clear).
 */
static inline void ll_aic_clear_rx_overrun(aic_regs_t *aicx)
{
    aicx->aicsr = LL_AIC_SR_W0C_MASK & ~AIC_SR_ROR_MASK;
}

/**
 * @brief Read the TX underrun flag (bit 5).
 * @return true when a TX underrun has occurred.
 */
static inline bool ll_aic_get_tx_underrun(const aic_regs_t *aicx)
{
    return (aicx->aicsr & AIC_SR_TUR_MASK) != 0U;
}

/**
 * @brief Clear the TX underrun flag (bit 5, write-0-to-clear).
 */
static inline void ll_aic_clear_tx_underrun(aic_regs_t *aicx)
{
    aicx->aicsr = LL_AIC_SR_W0C_MASK & ~AIC_SR_TUR_MASK;
}

/**
 * @brief Read the RX FIFO service request flag (bit 4, read-only).
 * @return true when RX FIFO level >= RFTH threshold.
 */
static inline bool ll_aic_get_rx_fifo_service(const aic_regs_t *aicx)
{
    return (aicx->aicsr & AIC_SR_RFS_MASK) != 0U;
}

/**
 * @brief Read the TX FIFO service request flag (bit 3, read-only).
 * @return true when TX FIFO level <= TFTH threshold.
 */
static inline bool ll_aic_get_tx_fifo_service(const aic_regs_t *aicx)
{
    return (aicx->aicsr & AIC_SR_TFS_MASK) != 0U;
}

/**
 * @brief Read the loopback FIFO overrun flag (bit 2).
 * @return true when a loop FIFO overrun has occurred.
 */
static inline bool ll_aic_get_loop_fifo_overrun(const aic_regs_t *aicx)
{
    return (aicx->aicsr & AIC_SR_TFLOR_MASK) != 0U;
}

/**
 * @brief Clear the loopback FIFO overrun flag (bit 2, write-0-to-clear).
 */
static inline void ll_aic_clear_loop_fifo_overrun(aic_regs_t *aicx)
{
    aicx->aicsr = LL_AIC_SR_W0C_MASK & ~AIC_SR_TFLOR_MASK;
}

/**
 * @brief Read the loopback FIFO service request flag (bit 1, read-only).
 * @return true when loop FIFO level >= TFLTH threshold.
 */
static inline bool ll_aic_get_loop_fifo_service(const aic_regs_t *aicx)
{
    return (aicx->aicsr & AIC_SR_TFLS_MASK) != 0U;
}

/* ---- I2SSR (0x1C) ---- */

/** @brief Read the full I2SSR register value. */
static inline uint32_t ll_aic_get_i2s_sr(const aic_regs_t *aicx)
{
    return aicx->i2ssr;
}

/**
 * @brief Check whether the I2S controller is simultaneously transmitting and receiving
 *        (bit 5, read-only).
 * @return true when both TX and RX are active.
 */
static inline bool ll_aic_get_i2s_channel_busy(const aic_regs_t *aicx)
{
    return (aicx->i2ssr & AIC_I2S_SR_CHBSY_MASK) != 0U;
}

/**
 * @brief Check whether the I2S transmitter is busy (bit 4, read-only).
 * @return true when the TX path is sending a frame.
 */
static inline bool ll_aic_get_i2s_tx_busy(const aic_regs_t *aicx)
{
    return (aicx->i2ssr & AIC_I2S_SR_TBSY_MASK) != 0U;
}

/**
 * @brief Check whether the I2S receiver is busy (bit 3, read-only).
 * @return true when the RX path is receiving a frame.
 */
static inline bool ll_aic_get_i2s_rx_busy(const aic_regs_t *aicx)
{
    return (aicx->i2ssr & AIC_I2S_SR_RBSY_MASK) != 0U;
}

/**
 * @brief Check whether the I2S controller is busy (bit 2, read-only).
 * @return true when the controller is sending or receiving a frame.
 */
static inline bool ll_aic_get_i2s_busy(const aic_regs_t *aicx)
{
    return (aicx->i2ssr & AIC_I2S_SR_BSY_MASK) != 0U;
}

/* ---- I2SDIV (0x30) ---- */

/** @brief Read the full I2SDIV register value. */
static inline uint32_t ll_aic_get_i2s_div(const aic_regs_t *aicx)
{
    return aicx->i2sdiv;
}

/** @brief Write the full I2SDIV register value. */
static inline void ll_aic_set_i2s_div(aic_regs_t *aicx,
                                      uint32_t value)
{
    aicx->i2sdiv = value;
}

/**
 * @brief Set the I2S internal bit-clock divider (bits 24:17).
 * @param div IDV field value = divider - 1.
 * @note Performs a read-modify-write on I2SDIV. Not ISR-safe.
 */
static inline void ll_aic_set_i2s_idv(aic_regs_t *aicx,
                                      uint32_t div)
{
    im_mmio_field_write_32((uintptr_t)&aicx->i2sdiv,
                           AIC_I2S_DIV_IDV_MASK,
                           AIC_I2S_DIV_IDV_SHIFT,
                           div);
}

/**
 * @brief Set the I2S bit-clock divider (bits 8:1).
 * @param div DV field value = divider - 1.
 * @note Performs a read-modify-write on I2SDIV. Not ISR-safe.
 */
static inline void ll_aic_set_i2s_dv(aic_regs_t *aicx,
                                     uint32_t div)
{
    im_mmio_field_write_32((uintptr_t)&aicx->i2sdiv,
                           AIC_I2S_DIV_DV_MASK,
                           AIC_I2S_DIV_DV_SHIFT,
                           div);
}

/* ---- Data & FIFO registers ---- */

/**
 * @brief Write one audio FIFO word to the TX FIFO via AICDR.
 * @param data Audio FIFO word. In 16-bit packed mode, this carries two samples.
 * @note Safe to call from ISR context (single register write).
 */
static inline void ll_aic_write_data(aic_regs_t *aicx,
                                     uint32_t data)
{
    aicx->aicdr = data;
}

/**
 * @brief Read one audio sample from the RX FIFO via AICDR.
 * @return 24-bit audio sample value.
 * @note Safe to call from ISR context (single register read).
 */
static inline uint32_t ll_aic_read_data(const aic_regs_t *aicx)
{
    return aicx->aicdr & AIC_DR_DATA_MASK;
}

/**
 * @brief Read one audio sample from the loopback FIFO via AICLR.
 * @return 24-bit audio sample value.
 * @note Safe to call from ISR context (single register read).
 */
static inline uint32_t ll_aic_read_loop_data(const aic_regs_t *aicx)
{
    return aicx->aiclr & AIC_LR_LOOP_DATA_MASK;
}

/**
 * @brief Set the loopback FIFO trigger threshold via AICTFLR.
 * @param threshold TFLTH field value (0–15); actual threshold = (TFLTH + 1) * 2.
 */
static inline void ll_aic_set_loop_fifo_threshold(aic_regs_t *aicx,
                                                  uint32_t threshold)
{
    aicx->aictflr = threshold & AIC_TFLR_TFLTH_MASK;
}

#ifdef __cplusplus
}
#endif

#endif /* LL_AIC_H */
