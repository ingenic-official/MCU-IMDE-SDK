/**
 * @file ll_pwma.h
 * @brief Inline low-level helpers for the G32S10 PWMA register block.
 */
#ifndef LL_PWMA_H
#define LL_PWMA_H

#include "pwma_regs.h"
#include "im_mmio.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Check whether a pointer refers to a supported PWMA controller.
 * @param pwmax PWMA register block pointer.
 * @return true when @p pwmax is a known PWMA instance, otherwise false.
 */
static inline bool ll_pwma_is_instance(const pwma_regs_t *pwmax)
{
    return pwmax == PWMA;
}

/**
 * @brief Clear internal FIFO data and terminate the current waveform.
 * @param pwmax PWMA register block pointer.
 */
static inline void ll_pwma_clear_fifo(pwma_regs_t *pwmax)
{
    pwmax->audio_con |= PWMA_AUDIO_CON_CLR_MASK;
}

/**
 * @brief Enable PWMA waveform counter/output.
 * @param pwmax PWMA register block pointer.
 */
static inline void ll_pwma_enable_output(pwma_regs_t *pwmax)
{
    pwmax->audio_con |= PWMA_AUDIO_CON_CNT_EN_MASK;
}

/**
 * @brief Disable PWMA waveform counter/output.
 * @param pwmax PWMA register block pointer.
 */
static inline void ll_pwma_disable_output(pwma_regs_t *pwmax)
{
    pwmax->audio_con &= ~PWMA_AUDIO_CON_CNT_EN_MASK;
}

/**
 * @brief Check whether PWMA waveform counter/output is enabled.
 * @param pwmax PWMA register block pointer.
 * @return true when AUDIO_CON.CNT_EN is set, otherwise false.
 */
static inline bool ll_pwma_is_output_enabled(const pwma_regs_t *pwmax)
{
    return im_mmio_read_bit_32((uintptr_t)&pwmax->audio_con,
                               PWMA_AUDIO_CON_CNT_EN_SHIFT) != 0U;
}

/**
 * @brief Enable PWMA-side DMA input request.
 * @param pwmax PWMA register block pointer.
 * @note This bit only enables the PWMA DMA request path; it does not start PDMA.
 */
static inline void ll_pwma_enable_dma(pwma_regs_t *pwmax)
{
    pwmax->audio_con |= PWMA_AUDIO_CON_DMA_EN_MASK;
}

/**
 * @brief Disable PWMA-side DMA input request.
 * @param pwmax PWMA register block pointer.
 * @note This bit only disables the PWMA DMA request path; it does not stop PDMA.
 */
static inline void ll_pwma_disable_dma(pwma_regs_t *pwmax)
{
    pwmax->audio_con &= ~PWMA_AUDIO_CON_DMA_EN_MASK;
}

/**
 * @brief Check whether PWMA-side DMA input request is enabled.
 * @param pwmax PWMA register block pointer.
 * @return true when AUDIO_CON.DMA_EN is set, otherwise false.
 */
static inline bool ll_pwma_is_dma_enabled(const pwma_regs_t *pwmax)
{
    return im_mmio_read_bit_32((uintptr_t)&pwmax->audio_con,
                               PWMA_AUDIO_CON_DMA_EN_SHIFT) != 0U;
}

/**
 * @brief Set PWMA data signedness bit.
 * @param pwmax PWMA register block pointer.
 * @param data_type DATA_TYPE value: 0 for unsigned, 1 for signed.
 */
static inline void ll_pwma_set_data_type(pwma_regs_t *pwmax,
                                         uint8_t data_type)
{
    im_mmio_field_write_32((uintptr_t)&pwmax->audio_con,
                           PWMA_AUDIO_CON_DATA_TYPE_MASK,
                           PWMA_AUDIO_CON_DATA_TYPE_SHIFT,
                           data_type);
}

/**
 * @brief Get PWMA data signedness bit.
 * @param pwmax PWMA register block pointer.
 * @return DATA_TYPE value: 0 for unsigned, 1 for signed.
 */
static inline uint32_t ll_pwma_get_data_type(const pwma_regs_t *pwmax)
{
    return im_mmio_read_bit_32((uintptr_t)&pwmax->audio_con,
                               PWMA_AUDIO_CON_DATA_TYPE_SHIFT);
}

/**
 * @brief Set PWMA DMA transfer data endian mode bit.
 * @param pwmax PWMA register block pointer.
 * @param endian ENDIAN value: 0 for little-endian, 1 for big-endian.
 */
static inline void ll_pwma_set_endian(pwma_regs_t *pwmax, uint8_t endian)
{
    im_mmio_field_write_32((uintptr_t)&pwmax->audio_con,
                           PWMA_AUDIO_CON_ENDIAN_MASK,
                           PWMA_AUDIO_CON_ENDIAN_SHIFT,
                           endian);
}

/**
 * @brief Get PWMA DMA transfer data endian mode bit.
 * @param pwmax PWMA register block pointer.
 * @return ENDIAN value: 0 for little-endian, 1 for big-endian.
 */
static inline uint32_t ll_pwma_get_endian(const pwma_regs_t *pwmax)
{
    return im_mmio_read_bit_32((uintptr_t)&pwmax->audio_con,
                               PWMA_AUDIO_CON_ENDIAN_SHIFT);
}

/**
 * @brief Set PWMA initial output level bit.
 * @param pwmax PWMA register block pointer.
 * @param level INIT_LEVEL value: 0 for low level, 1 for high level.
 */
static inline void ll_pwma_set_init_level(pwma_regs_t *pwmax, uint8_t level)
{
    im_mmio_field_write_32((uintptr_t)&pwmax->audio_con,
                           PWMA_AUDIO_CON_INIT_LEVEL_MASK,
                           PWMA_AUDIO_CON_INIT_LEVEL_SHIFT,
                           level);
}

/**
 * @brief Get PWMA initial output level bit.
 * @param pwmax PWMA register block pointer.
 * @return INIT_LEVEL value: 0 for low level, 1 for high level.
 */
static inline uint32_t ll_pwma_get_init_level(const pwma_regs_t *pwmax)
{
    return im_mmio_read_bit_32((uintptr_t)&pwmax->audio_con,
                               PWMA_AUDIO_CON_INIT_LEVEL_SHIFT);
}

/**
 * @brief Set PWMA idle output level bit.
 * @param pwmax PWMA register block pointer.
 * @param level IDLE_LEVEL value: 0 for low level, 1 for high level.
 */
static inline void ll_pwma_set_idle_level(pwma_regs_t *pwmax, uint8_t level)
{
    im_mmio_field_write_32((uintptr_t)&pwmax->audio_con,
                           PWMA_AUDIO_CON_IDLE_LEVEL_MASK,
                           PWMA_AUDIO_CON_IDLE_LEVEL_SHIFT,
                           level);
}

/**
 * @brief Get PWMA idle output level bit.
 * @param pwmax PWMA register block pointer.
 * @return IDLE_LEVEL value: 0 for low level, 1 for high level.
 */
static inline uint32_t ll_pwma_get_idle_level(const pwma_regs_t *pwmax)
{
    return im_mmio_read_bit_32((uintptr_t)&pwmax->audio_con,
                               PWMA_AUDIO_CON_IDLE_LEVEL_SHIFT);
}

/**
 * @brief Set PWMA data precision bit.
 * @param pwmax PWMA register block pointer.
 * @param precision PRECISION value: 0 for 8-bit input, 1 for 16-bit input.
 */
static inline void ll_pwma_set_precision(pwma_regs_t *pwmax, uint8_t precision)
{
    im_mmio_field_write_32((uintptr_t)&pwmax->audio_con,
                           PWMA_AUDIO_CON_PRECISION_MASK,
                           PWMA_AUDIO_CON_PRECISION_SHIFT,
                           precision);
}

/**
 * @brief Get PWMA data precision bit.
 * @param pwmax PWMA register block pointer.
 * @return PRECISION value: 0 for 8-bit input, 1 for 16-bit input.
 */
static inline uint32_t ll_pwma_get_precision(const pwma_regs_t *pwmax)
{
    return im_mmio_read_bit_32((uintptr_t)&pwmax->audio_con,
                               PWMA_AUDIO_CON_PRECISION_SHIFT);
}

/**
 * @brief Set PWMA hardware sample format field.
 * @param pwmax PWMA register block pointer.
 * @param format FORMAT value: 0 for 8 kHz, 1 for 16 kHz, 2 for 32 kHz,
 *        3 for 44.1 kHz, 4 for 48 kHz.
 */
static inline void ll_pwma_set_format(pwma_regs_t *pwmax, uint8_t format)
{
    im_mmio_field_write_32((uintptr_t)&pwmax->audio_con,
                           PWMA_AUDIO_CON_FORMAT_MASK,
                           PWMA_AUDIO_CON_FORMAT_SHIFT,
                           format);
}

/**
 * @brief Get PWMA hardware sample format field.
 * @param pwmax PWMA register block pointer.
 * @return FORMAT value: 0 for 8 kHz, 1 for 16 kHz, 2 for 32 kHz,
 *         3 for 44.1 kHz, 4 for 48 kHz.
 */
static inline uint32_t ll_pwma_get_format(const pwma_regs_t *pwmax)
{
    return im_mmio_field_read_32((uintptr_t)&pwmax->audio_con,
                                 PWMA_AUDIO_CON_FORMAT_MASK,
                                 PWMA_AUDIO_CON_FORMAT_SHIFT);
}

/**
 * @brief Set PWMA clock prescaler.
 * @param pwmax PWMA register block pointer.
 * @param prescaler Raw prescaler field value.
 * @note Hardware interprets 0-255 as 1-256 division.
 */
static inline void ll_pwma_set_prescaler(pwma_regs_t *pwmax, uint8_t prescaler)
{
    im_mmio_field_write_32((uintptr_t)&pwmax->audio_con,
                           PWMA_AUDIO_CON_PRESCALE_MASK,
                           PWMA_AUDIO_CON_PRESCALE_SHIFT,
                           prescaler);
}

/**
 * @brief Get PWMA clock prescaler.
 * @param pwmax PWMA register block pointer.
 * @return Raw prescaler field value.
 */
static inline uint32_t ll_pwma_get_prescaler(const pwma_regs_t *pwmax)
{
    return im_mmio_field_read_32((uintptr_t)&pwmax->audio_con,
                                 PWMA_AUDIO_CON_PRESCALE_MASK,
                                 PWMA_AUDIO_CON_PRESCALE_SHIFT);
}

/**
 * @brief Trigger PWMA software update.
 * @param pwmax PWMA register block pointer.
 * @note Call this after writing the next CPU mode waveform parameter value.
 *       Poll ll_pwma_is_busy() until it returns false before writing the next
 *       AUDIO_HIGH shadow value. Software update does not resample or convert
 *       quantization width.
 */
static inline void ll_pwma_apply_update(pwma_regs_t *pwmax)
{
    pwmax->audio_update = PWMA_AUDIO_UPDATE_UPDATE_MASK;
}

/**
 * @brief Check whether PWMA is outputting waveform.
 * @param pwmax PWMA register block pointer.
 * @return true when AUDIO_ST.AUDIO_WORK is set, otherwise false.
 */
static inline bool ll_pwma_is_audio_working(const pwma_regs_t *pwmax)
{
    return im_mmio_read_bit_32((uintptr_t)&pwmax->audio_st,
                               PWMA_AUDIO_ST_AUDIO_WORK_SHIFT) != 0U;
}

/**
 * @brief Check whether PWMA DMA FIFO is empty.
 * @param pwmax PWMA register block pointer.
 * @return true when AUDIO_ST.DMA_FE is set, otherwise false.
 */
static inline bool ll_pwma_is_dma_fifo_empty(const pwma_regs_t *pwmax)
{
    return im_mmio_read_bit_32((uintptr_t)&pwmax->audio_st,
                               PWMA_AUDIO_ST_DMA_FE_SHIFT) != 0U;
}

/**
 * @brief Check whether PWMA first-wave flag is set.
 * @param pwmax PWMA register block pointer.
 * @return true when AUDIO_ST.FST_WAVE is set, otherwise false.
 */
static inline bool ll_pwma_is_first_wave(const pwma_regs_t *pwmax)
{
    return im_mmio_read_bit_32((uintptr_t)&pwmax->audio_st,
                               PWMA_AUDIO_ST_FST_WAVE_SHIFT) != 0U;
}

/**
 * @brief Clear PWMA first-wave flag.
 * @param pwmax PWMA register block pointer.
 */
static inline void ll_pwma_clear_first_wave(pwma_regs_t *pwmax)
{
    pwmax->audio_st = PWMA_AUDIO_ST_FST_WAVE_MASK;
}

/**
 * @brief Check whether PWMA software update is busy.
 * @param pwmax PWMA register block pointer.
 * @return true when hardware is waiting for the previous waveform to complete,
 *         otherwise false when the last update has taken effect.
 */
static inline bool ll_pwma_is_busy(const pwma_regs_t *pwmax)
{
    return im_mmio_read_bit_32((uintptr_t)&pwmax->audio_st,
                               PWMA_AUDIO_ST_BUSY_SHIFT) != 0U;
}

/**
 * @brief Mask PWMA DMA FIFO empty interrupt.
 * @param pwmax PWMA register block pointer.
 */
static inline void ll_pwma_mask_dma_fifo_empty_interrupt(pwma_regs_t *pwmax)
{
    pwmax->audio_int_mask |= PWMA_AUDIO_INT_EMPTY_MASK;
}

/**
 * @brief Unmask PWMA DMA FIFO empty interrupt.
 * @param pwmax PWMA register block pointer.
 */
static inline void ll_pwma_unmask_dma_fifo_empty_interrupt(pwma_regs_t *pwmax)
{
    pwmax->audio_int_mask &= ~PWMA_AUDIO_INT_EMPTY_MASK;
}

/**
 * @brief Check whether PWMA DMA FIFO empty interrupt is masked.
 * @param pwmax PWMA register block pointer.
 * @return true when the interrupt is masked, otherwise false.
 */
static inline bool ll_pwma_is_dma_fifo_empty_interrupt_masked(
    const pwma_regs_t *pwmax)
{
    return im_mmio_read_bit_32((uintptr_t)&pwmax->audio_int_mask,
                               PWMA_AUDIO_INT_EMPTY_SHIFT) != 0U;
}

/**
 * @brief Mask PWMA first-wave interrupt.
 * @param pwmax PWMA register block pointer.
 */
static inline void ll_pwma_mask_first_wave_interrupt(pwma_regs_t *pwmax)
{
    pwmax->audio_int_mask |= PWMA_AUDIO_INT_FST_WAVE_MASK;
}

/**
 * @brief Unmask PWMA first-wave interrupt.
 * @param pwmax PWMA register block pointer.
 */
static inline void ll_pwma_unmask_first_wave_interrupt(pwma_regs_t *pwmax)
{
    pwmax->audio_int_mask &= ~PWMA_AUDIO_INT_FST_WAVE_MASK;
}

/**
 * @brief Check whether PWMA first-wave interrupt is masked.
 * @param pwmax PWMA register block pointer.
 * @return true when the interrupt is masked, otherwise false.
 */
static inline bool ll_pwma_is_first_wave_interrupt_masked(
    const pwma_regs_t *pwmax)
{
    return im_mmio_read_bit_32((uintptr_t)&pwmax->audio_int_mask,
                               PWMA_AUDIO_INT_FST_WAVE_SHIFT) != 0U;
}

/**
 * @brief Set PWMA waveform period count threshold.
 * @param pwmax PWMA register block pointer.
 * @param period_threshold Raw AUDIO_TH field value.
 * @note The counter visits 0 through AUDIO_TH - 1, giving AUDIO_TH divided
 *       clock cycles per carrier period.
 */
static inline void ll_pwma_set_period_threshold(pwma_regs_t *pwmax,
                                                uint32_t period_threshold)
{
    im_mmio_field_write_32((uintptr_t)&pwmax->audio_th,
                           PWMA_AUDIO_TH_MASK,
                           PWMA_AUDIO_TH_SHIFT,
                           period_threshold);
}

/**
 * @brief Get PWMA waveform period count threshold.
 * @param pwmax PWMA register block pointer.
 * @return Raw AUDIO_TH field value.
 */
static inline uint32_t ll_pwma_get_period_threshold(const pwma_regs_t *pwmax)
{
    return im_mmio_field_read_32((uintptr_t)&pwmax->audio_th,
                                 PWMA_AUDIO_TH_MASK,
                                 PWMA_AUDIO_TH_SHIFT);
}

/**
 * @brief Set PWMA CPU mode high level count threshold.
 * @param pwmax PWMA register block pointer.
 * @param high_threshold Raw AUDIO_HIGH field value.
 * @note In CPU mode, this value forms the output duty cycle
 *       with AUDIO_TH. In DMA mode, hardware derives each high level count
 *       from DMA sample data and AUDIO_TH.
 */
static inline void ll_pwma_set_high_threshold(pwma_regs_t *pwmax,
                                              uint32_t high_threshold)
{
    im_mmio_field_write_32((uintptr_t)&pwmax->audio_high,
                           PWMA_AUDIO_HIGH_MASK,
                           PWMA_AUDIO_HIGH_SHIFT,
                           high_threshold);
}

/**
 * @brief Get PWMA AUDIO_HIGH register value.
 * @param pwmax PWMA register block pointer.
 * @return CPU mode high level count threshold from AUDIO_HIGH.
 * @note In DMA mode, this is not the high level count derived from sample data.
 */
static inline uint32_t ll_pwma_get_high_threshold(const pwma_regs_t *pwmax)
{
    return im_mmio_field_read_32((uintptr_t)&pwmax->audio_high,
                                 PWMA_AUDIO_HIGH_MASK,
                                 PWMA_AUDIO_HIGH_SHIFT);
}

/**
 * @brief Get PWMA DMA data register address.
 * @param pwmax PWMA register block pointer.
 * @return Address of the DMA_DATA register.
 */
static inline void *ll_pwma_get_dma_data_addr(const pwma_regs_t *pwmax)
{
    return (void *)&pwmax->dma_data;
}

/**
 * @brief Set PWMA volume direction to volume down.
 * @param pwmax PWMA register block pointer.
 */
static inline void ll_pwma_set_volume_down(pwma_regs_t *pwmax)
{
    pwmax->audio_volume |= PWMA_AUDIO_VOLUME_DOWN_MASK;
}

/**
 * @brief Set PWMA volume direction to volume up.
 * @param pwmax PWMA register block pointer.
 */
static inline void ll_pwma_set_volume_up(pwma_regs_t *pwmax)
{
    pwmax->audio_volume &= ~PWMA_AUDIO_VOLUME_DOWN_MASK;
}

/**
 * @brief Check whether PWMA volume direction is volume down.
 * @param pwmax PWMA register block pointer.
 * @return true when VOLUME_DOWN is set, otherwise false.
 */
static inline bool ll_pwma_is_volume_down(const pwma_regs_t *pwmax)
{
    return im_mmio_read_bit_32((uintptr_t)&pwmax->audio_volume,
                               PWMA_AUDIO_VOLUME_DOWN_SHIFT) != 0U;
}

/**
 * @brief Set PWMA volume gain.
 * @param pwmax PWMA register block pointer.
 * @param gain VOLUME_GAIN value: 0x00-0xFF. Bits [7:4] are coarse gain in
 *        about 6.02 dB steps; bits [3:0] are fine gain in about 0.5 dB steps.
 * @note Use ll_pwma_set_volume_up/down() to select gain direction.
 */
static inline void ll_pwma_set_volume_gain(pwma_regs_t *pwmax, uint8_t gain)
{
    im_mmio_field_write_32((uintptr_t)&pwmax->audio_volume,
                           PWMA_AUDIO_VOLUME_GAIN_MASK,
                           PWMA_AUDIO_VOLUME_GAIN_SHIFT,
                           gain);
}

/**
 * @brief Get PWMA volume gain.
 * @param pwmax PWMA register block pointer.
 * @return VOLUME_GAIN value: 0x00-0xFF. Bits [7:4] are coarse gain in about
 *         6.02 dB steps; bits [3:0] are fine gain in about 0.5 dB steps.
 */
static inline uint32_t ll_pwma_get_volume_gain(const pwma_regs_t *pwmax)
{
    return im_mmio_field_read_32((uintptr_t)&pwmax->audio_volume,
                                 PWMA_AUDIO_VOLUME_GAIN_MASK,
                                 PWMA_AUDIO_VOLUME_GAIN_SHIFT);
}

/**
 * @brief Trigger PWMA low-active software reset.
 * @param pwmax PWMA register block pointer.
 * @note SOFT_RESET resets at 1. Writing 0 triggers a software reset.
 */
static inline void ll_pwma_trigger_soft_reset(pwma_regs_t *pwmax)
{
    pwmax->soft_reset &= ~PWMA_SOFT_RESET_MASK;
}

/**
 * @brief Deassert PWMA software reset control bit.
 * @param pwmax PWMA register block pointer.
 * @note Use this to restore SOFT_RESET bit 0 to its inactive value.
 */
static inline void ll_pwma_release_soft_reset(pwma_regs_t *pwmax)
{
    pwmax->soft_reset |= PWMA_SOFT_RESET_MASK;
}

/**
 * @brief Check whether PWMA software reset status is asserted.
 * @param pwmax PWMA register block pointer.
 * @return true when SOFT_RESET_STATUS bit 0 reads 0, otherwise false.
 */
static inline bool ll_pwma_is_soft_reset_asserted(const pwma_regs_t *pwmax)
{
    return im_mmio_read_bit_32((uintptr_t)&pwmax->soft_reset_status,
                               PWMA_SOFT_RESET_STATUS_SHIFT) == 0U;
}

/**
 * @brief Clear PWMA software reset status flag.
 * @param pwmax PWMA register block pointer.
 * @note SOFT_RESET_STATUS is cleared by writing 1.
 */
static inline void ll_pwma_clear_soft_reset_status(pwma_regs_t *pwmax)
{
    pwmax->soft_reset_status = PWMA_SOFT_RESET_STATUS_MASK;
}

#ifdef __cplusplus
}
#endif

#endif /* LL_PWMA_H */
