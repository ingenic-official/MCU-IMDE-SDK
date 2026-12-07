/**
 * @file ll_icodec.h
 * @brief Inline low-level helpers for the G32S10 internal codec ADC path.
 */
#ifndef LL_ICODEC_H
#define LL_ICODEC_H

#include "icodec_regs.h"
#include "im_mmio.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ---- CDGR (0x000): codec digital global ---- */

/** @brief Read the full CDGR register value. */
static inline uint32_t ll_icodec_get_cdgr(void)
{
    return ICODEC->cdgr;
}

/** @brief Write the full CDGR register value. */
static inline void ll_icodec_set_cdgr(uint32_t value)
{
    ICODEC->cdgr = value;
}

/** @brief Assert the ADC digital core reset. CDGR.ADC_RST_N is active low. */
static inline void ll_icodec_assert_adc_reset(void)
{
    ICODEC->cdgr &= ~ICODEC_CDGR_ADC_RST_N_MASK;
}

/** @brief Release the ADC digital core reset. CDGR.ADC_RST_N is active low. */
static inline void ll_icodec_release_adc_reset(void)
{
    ICODEC->cdgr |= ICODEC_CDGR_ADC_RST_N_MASK;
}

/** @brief Enable codec BIST control. */
static inline void ll_icodec_enable_bist(void)
{
    ICODEC->cdgr |= ICODEC_CDGR_REG_BIST_EN_MASK;
}

/** @brief Disable codec BIST control. */
static inline void ll_icodec_disable_bist(void)
{
    ICODEC->cdgr &= ~ICODEC_CDGR_REG_BIST_EN_MASK;
}

/** @brief Assert the codec system reset. CDGR.SYS_RST_N is active low. */
static inline void ll_icodec_assert_system_reset(void)
{
    ICODEC->cdgr &= ~ICODEC_CDGR_SYS_RST_N_MASK;
}

/** @brief Release the codec system reset. CDGR.SYS_RST_N is active low. */
static inline void ll_icodec_release_system_reset(void)
{
    ICODEC->cdgr |= ICODEC_CDGR_SYS_RST_N_MASK;
}

/* ---- CDADCR1 (0x024): digital ADC I2S data format ---- */

/** @brief Read the full CDADCR1 register value. */
static inline uint32_t ll_icodec_get_cdadcr1(void)
{
    return ICODEC->cdadcr1;
}

/** @brief Write the full CDADCR1 register value. */
static inline void ll_icodec_set_cdadcr1(uint32_t value)
{
    ICODEC->cdadcr1 = value;
}

/**
 * @brief Set ADC I2S data routing selection.
 * @param data_select CDADCR1.ADC_I2S_DAT_SEL value, 0 through 3.
 */
static inline void ll_icodec_set_adc_i2s_data_select(uint8_t data_select)
{
    im_mmio_field_write_32((uintptr_t)&ICODEC->cdadcr1,
                           ICODEC_CDADCR1_ADC_I2S_DAT_SEL_MASK,
                           ICODEC_CDADCR1_ADC_I2S_DAT_SEL_SHIFT,
                           data_select);
}

/** @brief Get ADC I2S data routing selection. */
static inline uint32_t ll_icodec_get_adc_i2s_data_select(void)
{
    return im_mmio_field_read_32((uintptr_t)&ICODEC->cdadcr1,
                                 ICODEC_CDADCR1_ADC_I2S_DAT_SEL_MASK,
                                 ICODEC_CDADCR1_ADC_I2S_DAT_SEL_SHIFT);
}

/**
 * @brief Set ADC I2S word length.
 * @param word_length CDADCR1.ADC_I2S_WL value: 0=16-bit, 1=20-bit,
 *        2=24-bit, 3=32-bit.
 */
static inline void ll_icodec_set_adc_i2s_word_length(uint8_t word_length)
{
    im_mmio_field_write_32((uintptr_t)&ICODEC->cdadcr1,
                           ICODEC_CDADCR1_ADC_I2S_WL_MASK,
                           ICODEC_CDADCR1_ADC_I2S_WL_SHIFT,
                           word_length);
}

/** @brief Get ADC I2S word length field value. */
static inline uint32_t ll_icodec_get_adc_i2s_word_length(void)
{
    return im_mmio_field_read_32((uintptr_t)&ICODEC->cdadcr1,
                                 ICODEC_CDADCR1_ADC_I2S_WL_MASK,
                                 ICODEC_CDADCR1_ADC_I2S_WL_SHIFT);
}

/**
 * @brief Set ADC I2S serial format.
 * @param format CDADCR1.ADC_I2S_FMT value: 1=left-justified, 2=I2S.
 */
static inline void ll_icodec_set_adc_i2s_format(uint8_t format)
{
    im_mmio_field_write_32((uintptr_t)&ICODEC->cdadcr1,
                           ICODEC_CDADCR1_ADC_I2S_FMT_MASK,
                           ICODEC_CDADCR1_ADC_I2S_FMT_SHIFT,
                           format);
}

/** @brief Get ADC I2S serial format field value. */
static inline uint32_t ll_icodec_get_adc_i2s_format(void)
{
    return im_mmio_field_read_32((uintptr_t)&ICODEC->cdadcr1,
                                 ICODEC_CDADCR1_ADC_I2S_FMT_MASK,
                                 ICODEC_CDADCR1_ADC_I2S_FMT_SHIFT);
}

/* ---- CDADCR2 (0x028): digital ADC I2S clock/control ---- */

/** @brief Read the full CDADCR2 register value. */
static inline uint32_t ll_icodec_get_cdadcr2(void)
{
    return ICODEC->cdadcr2;
}

/** @brief Write the full CDADCR2 register value. */
static inline void ll_icodec_set_cdadcr2(uint32_t value)
{
    ICODEC->cdadcr2 = value;
}

/** @brief Set ADC I2S LR clock polarity to reverse. */
static inline void ll_icodec_set_adc_i2s_lr_polarity_reverse(void)
{
    ICODEC->cdadcr2 |= ICODEC_CDADCR2_ADC_I2S_LRP_MASK;
}

/** @brief Set ADC I2S LR clock polarity to forward. */
static inline void ll_icodec_set_adc_i2s_lr_polarity_forward(void)
{
    ICODEC->cdadcr2 &= ~ICODEC_CDADCR2_ADC_I2S_LRP_MASK;
}

/** @brief Set ADC I2S function side to master mode. */
static inline void ll_icodec_set_adc_i2s_func_master(void)
{
    ICODEC->cdadcr2 |= ICODEC_CDADCR2_ADC_I2S_MST_EN_FUNC_MASK;
}

/** @brief Set ADC I2S function side to slave mode. */
static inline void ll_icodec_set_adc_i2s_func_slave(void)
{
    ICODEC->cdadcr2 &= ~ICODEC_CDADCR2_ADC_I2S_MST_EN_FUNC_MASK;
}

/** @brief Set ADC I2S IO pin side to master mode. */
static inline void ll_icodec_set_adc_i2s_pin_master(void)
{
    ICODEC->cdadcr2 |= ICODEC_CDADCR2_ADC_I2S_MST_EN_PIN_MASK;
}

/** @brief Set ADC I2S IO pin side to slave mode. */
static inline void ll_icodec_set_adc_i2s_pin_slave(void)
{
    ICODEC->cdadcr2 &= ~ICODEC_CDADCR2_ADC_I2S_MST_EN_PIN_MASK;
}

/** @brief Set the ADC module clock polarity to reverse. */
static inline void ll_icodec_set_adc_clock_reverse(void)
{
    ICODEC->cdadcr2 |= ICODEC_CDADCR2_ADC_CLK_INV_MASK;
}

/** @brief Set the ADC module clock polarity to forward. */
static inline void ll_icodec_set_adc_clock_forward(void)
{
    ICODEC->cdadcr2 &= ~ICODEC_CDADCR2_ADC_CLK_INV_MASK;
}

/** @brief Set the ADC I2S bit clock polarity to reverse. */
static inline void ll_icodec_set_adc_i2s_sck_reverse(void)
{
    ICODEC->cdadcr2 |= ICODEC_CDADCR2_ADC_I2S_SCK_INV_MASK;
}

/** @brief Set the ADC I2S bit clock polarity to forward. */
static inline void ll_icodec_set_adc_i2s_sck_forward(void)
{
    ICODEC->cdadcr2 &= ~ICODEC_CDADCR2_ADC_I2S_SCK_INV_MASK;
}

/** @brief Assert the ADC I2S reset. CDADCR2.ADC_I2S_RST_N is active low. */
static inline void ll_icodec_assert_adc_i2s_reset(void)
{
    ICODEC->cdadcr2 &= ~ICODEC_CDADCR2_ADC_I2S_RST_N_MASK;
}

/** @brief Release the ADC I2S reset. CDADCR2.ADC_I2S_RST_N is active low. */
static inline void ll_icodec_release_adc_i2s_reset(void)
{
    ICODEC->cdadcr2 |= ICODEC_CDADCR2_ADC_I2S_RST_N_MASK;
}

/* ---- CDADCR3 (0x02C): digital ADC filter/polarity ---- */

/** @brief Read the full CDADCR3 register value. */
static inline uint32_t ll_icodec_get_cdadcr3(void)
{
    return ICODEC->cdadcr3;
}

/** @brief Write the full CDADCR3 register value. */
static inline void ll_icodec_set_cdadcr3(uint32_t value)
{
    ICODEC->cdadcr3 = value;
}

/**
 * @brief Set ADC high-pass filter mode.
 * @param mode CDADCR3.ADC_HPF_MODE value: 0=off, 1=DC-only, 3=0-50Hz at 16kHz.
 */
static inline void ll_icodec_set_adc_hpf_mode(uint8_t mode)
{
    im_mmio_field_write_32((uintptr_t)&ICODEC->cdadcr3,
                           ICODEC_CDADCR3_ADC_HPF_MODE_MASK,
                           ICODEC_CDADCR3_ADC_HPF_MODE_SHIFT,
                           mode);
}

/** @brief Get ADC high-pass filter mode field value. */
static inline uint32_t ll_icodec_get_adc_hpf_mode(void)
{
    return im_mmio_field_read_32((uintptr_t)&ICODEC->cdadcr3,
                                 ICODEC_CDADCR3_ADC_HPF_MODE_MASK,
                                 ICODEC_CDADCR3_ADC_HPF_MODE_SHIFT);
}

/**
 * @brief Set ADC output polarity field.
 * @param polarity Raw CDADCR3.ADC_POL value. Current spec defines
 *        0=forward and 1=reverse; the full 2-bit field is written.
 */
static inline void ll_icodec_set_adc_polarity(uint8_t polarity)
{
    im_mmio_field_write_32((uintptr_t)&ICODEC->cdadcr3,
                           ICODEC_CDADCR3_ADC_POL_MASK,
                           ICODEC_CDADCR3_ADC_POL_SHIFT,
                           polarity);
}

/** @brief Get ADC output polarity field value. */
static inline uint32_t ll_icodec_get_adc_polarity(void)
{
    return im_mmio_field_read_32((uintptr_t)&ICODEC->cdadcr3,
                                 ICODEC_CDADCR3_ADC_POL_MASK,
                                 ICODEC_CDADCR3_ADC_POL_SHIFT);
}

/* ---- CDADCR4 (0x030): digital ADC BIST/PGA-control selection ---- */

/** @brief Read the full CDADCR4 register value. */
static inline uint32_t ll_icodec_get_cdadcr4(void)
{
    return ICODEC->cdadcr4;
}

/** @brief Write the full CDADCR4 register value. */
static inline void ll_icodec_set_cdadcr4(uint32_t value)
{
    ICODEC->cdadcr4 = value;
}

/**
 * @brief Set ADC left-channel BIST source selection.
 * @param bist_select CDADCR4.ADC_BIST_SEL_L value, 0 through 3.
 */
static inline void ll_icodec_set_adc_bist_select_left(uint8_t bist_select)
{
    im_mmio_field_write_32((uintptr_t)&ICODEC->cdadcr4,
                           ICODEC_CDADCR4_ADC_BIST_SEL_L_MASK,
                           ICODEC_CDADCR4_ADC_BIST_SEL_L_SHIFT,
                           bist_select);
}

/** @brief Get ADC left-channel BIST source selection. */
static inline uint32_t ll_icodec_get_adc_bist_select_left(void)
{
    return im_mmio_field_read_32((uintptr_t)&ICODEC->cdadcr4,
                                 ICODEC_CDADCR4_ADC_BIST_SEL_L_MASK,
                                 ICODEC_CDADCR4_ADC_BIST_SEL_L_SHIFT);
}

/** @brief Let ALCL control the left input PGA gain. */
static inline void ll_icodec_select_alc_left_for_pga_gain(void)
{
    ICODEC->cdadcr4 |= ICODEC_CDADCR4_ADC_PGA_GAIN_EN_L_MASK;
}

/** @brief Let CAADCR3.GAIN_ALCL control the left input PGA gain. */
static inline void ll_icodec_select_register_for_pga_gain(void)
{
    ICODEC->cdadcr4 &= ~ICODEC_CDADCR4_ADC_PGA_GAIN_EN_L_MASK;
}

/* ---- CDADCR5 (0x034): digital ADC gain ---- */

/** @brief Read the full CDADCR5 register value. */
static inline uint32_t ll_icodec_get_cdadcr5(void)
{
    return ICODEC->cdadcr5;
}

/** @brief Write the full CDADCR5 register value. */
static inline void ll_icodec_set_cdadcr5(uint32_t value)
{
    ICODEC->cdadcr5 = value;
}

/**
 * @brief Set ADC left-channel digital gain.
 * @param gain CDADCR5.ADC_DIG_GAIN_L value; 0=mute, 1=-97dB,
 *        255=30dB, 0.5dB step.
 */
static inline void ll_icodec_set_adc_digital_gain_left(uint8_t gain)
{
    im_mmio_field_write_32((uintptr_t)&ICODEC->cdadcr5,
                           ICODEC_CDADCR5_ADC_DIG_GAIN_L_MASK,
                           ICODEC_CDADCR5_ADC_DIG_GAIN_L_SHIFT,
                           gain);
}

/** @brief Get ADC left-channel digital gain field value. */
static inline uint32_t ll_icodec_get_adc_digital_gain_left(void)
{
    return im_mmio_field_read_32((uintptr_t)&ICODEC->cdadcr5,
                                 ICODEC_CDADCR5_ADC_DIG_GAIN_L_MASK,
                                 ICODEC_CDADCR5_ADC_DIG_GAIN_L_SHIFT);
}

/* ---- CAGR1 (0x080): analog global VREF/MICBIAS/ADC bias ---- */

/** @brief Read the full CAGR1 register value. */
static inline uint32_t ll_icodec_get_cagr1(void)
{
    return ICODEC->cagr1;
}

/** @brief Write the full CAGR1 register value. */
static inline void ll_icodec_set_cagr1(uint32_t value)
{
    ICODEC->cagr1 = value;
}

/**
 * @brief Set MICBIAS output level control.
 * @param gain CAGR1.GAIN_MICBIAS value, 0 through 7.
 */
static inline void ll_icodec_set_micbias_gain(uint8_t gain)
{
    im_mmio_field_write_32((uintptr_t)&ICODEC->cagr1,
                           ICODEC_CAGR1_GAIN_MICBIAS_MASK,
                           ICODEC_CAGR1_GAIN_MICBIAS_SHIFT,
                           gain);
}

/** @brief Get MICBIAS output level control. */
static inline uint32_t ll_icodec_get_micbias_gain(void)
{
    return im_mmio_field_read_32((uintptr_t)&ICODEC->cagr1,
                                 ICODEC_CAGR1_GAIN_MICBIAS_MASK,
                                 ICODEC_CAGR1_GAIN_MICBIAS_SHIFT);
}

/** @brief Enable the MICBIAS buffer. */
static inline void ll_icodec_enable_micbias(void)
{
    ICODEC->cagr1 |= ICODEC_CAGR1_EN_MICBIAS_MASK;
}

/** @brief Disable the MICBIAS buffer. */
static inline void ll_icodec_disable_micbias(void)
{
    ICODEC->cagr1 &= ~ICODEC_CAGR1_EN_MICBIAS_MASK;
}

/** @brief Enable the ADC bias current source. */
static inline void ll_icodec_enable_adc_bias(void)
{
    ICODEC->cagr1 |= ICODEC_CAGR1_EN_IBIAS_ADC_MASK;
}

/** @brief Disable the ADC bias current source. */
static inline void ll_icodec_disable_adc_bias(void)
{
    ICODEC->cagr1 &= ~ICODEC_CAGR1_EN_IBIAS_ADC_MASK;
}

/** @brief Enable the analog reference voltage generator. */
static inline void ll_icodec_enable_vref(void)
{
    ICODEC->cagr1 |= ICODEC_CAGR1_EN_VREF_MASK;
}

/** @brief Disable the analog reference voltage generator. */
static inline void ll_icodec_disable_vref(void)
{
    ICODEC->cagr1 &= ~ICODEC_CAGR1_EN_VREF_MASK;
}

/* ---- CAGR2 (0x084): analog VREF current selection ---- */

/** @brief Read the full CAGR2 register value. */
static inline uint32_t ll_icodec_get_cagr2(void)
{
    return ICODEC->cagr2;
}

/** @brief Write the full CAGR2 register value. */
static inline void ll_icodec_set_cagr2(uint32_t value)
{
    ICODEC->cagr2 = value;
}

/**
 * @brief Set VREF pre-charge/discharge current selection bitmap.
 * @param select CAGR2.SEL_VREF value, 0 through 255.
 */
static inline void ll_icodec_set_vref_select(uint8_t select)
{
    im_mmio_field_write_32((uintptr_t)&ICODEC->cagr2,
                           ICODEC_CAGR2_SEL_VREF_MASK,
                           ICODEC_CAGR2_SEL_VREF_SHIFT,
                           select);
}

/** @brief Get VREF current selection bitmap. */
static inline uint32_t ll_icodec_get_vref_select(void)
{
    return im_mmio_field_read_32((uintptr_t)&ICODEC->cagr2,
                                 ICODEC_CAGR2_SEL_VREF_MASK,
                                 ICODEC_CAGR2_SEL_VREF_SHIFT);
}

/* ---- CAGR3 (0x088): analog ADC bias current selection ---- */

/** @brief Read the full CAGR3 register value. */
static inline uint32_t ll_icodec_get_cagr3(void)
{
    return ICODEC->cagr3;
}

/** @brief Write the full CAGR3 register value. */
static inline void ll_icodec_set_cagr3(uint32_t value)
{
    ICODEC->cagr3 = value;
}

/**
 * @brief Set ADC bias current trim.
 * @param select CAGR3.SEL_IBIAS_ADC value, 0 through 15.
 */
static inline void ll_icodec_set_adc_bias_select(uint8_t select)
{
    im_mmio_field_write_32((uintptr_t)&ICODEC->cagr3,
                           ICODEC_CAGR3_SEL_IBIAS_ADC_MASK,
                           ICODEC_CAGR3_SEL_IBIAS_ADC_SHIFT,
                           select);
}

/** @brief Get ADC bias current trim field value. */
static inline uint32_t ll_icodec_get_adc_bias_select(void)
{
    return im_mmio_field_read_32((uintptr_t)&ICODEC->cagr3,
                                 ICODEC_CAGR3_SEL_IBIAS_ADC_MASK,
                                 ICODEC_CAGR3_SEL_IBIAS_ADC_SHIFT);
}

/* ---- CAADCR1 (0x0C0): analog ADC left channel ---- */

/** @brief Read the full CAADCR1 register value. */
static inline uint32_t ll_icodec_get_caadcr1(void)
{
    return ICODEC->caadcr1;
}

/** @brief Write the full CAADCR1 register value. */
static inline void ll_icodec_set_caadcr1(uint32_t value)
{
    ICODEC->caadcr1 = value;
}

/**
 * @brief Set ADCL input source.
 * @param input_select CAADCR1.SEL_ADCL value: 0=single-ended MIC,
 *        1=differential MIC, 2=single-ended DAC output, 3=unused.
 */
static inline void ll_icodec_set_adcl_input_select(uint8_t input_select)
{
    im_mmio_field_write_32((uintptr_t)&ICODEC->caadcr1,
                           ICODEC_CAADCR1_SEL_ADCL_MASK,
                           ICODEC_CAADCR1_SEL_ADCL_SHIFT,
                           input_select);
}

/** @brief Get ADCL input source field value. */
static inline uint32_t ll_icodec_get_adcl_input_select(void)
{
    return im_mmio_field_read_32((uintptr_t)&ICODEC->caadcr1,
                                 ICODEC_CAADCR1_SEL_ADCL_MASK,
                                 ICODEC_CAADCR1_SEL_ADCL_SHIFT);
}

/** @brief Release ADCL initialization and enter normal operation. */
static inline void ll_icodec_release_adcl_initial(void)
{
    ICODEC->caadcr1 |= ICODEC_CAADCR1_INITIAL_ADCL_MASK;
}

/** @brief Put ADCL into initialization state. */
static inline void ll_icodec_assert_adcl_initial(void)
{
    ICODEC->caadcr1 &= ~ICODEC_CAADCR1_INITIAL_ADCL_MASK;
}

/** @brief Enable ADCL zero-cross detection. */
static inline void ll_icodec_enable_adcl_zero_detect(void)
{
    ICODEC->caadcr1 |= ICODEC_CAADCR1_EN_ZERO_DET_ADCL_MASK;
}

/** @brief Disable ADCL zero-cross detection. */
static inline void ll_icodec_disable_adcl_zero_detect(void)
{
    ICODEC->caadcr1 &= ~ICODEC_CAADCR1_EN_ZERO_DET_ADCL_MASK;
}

/** @brief Enable the ADCL reference buffer. */
static inline void ll_icodec_enable_adcl_buffer(void)
{
    ICODEC->caadcr1 |= ICODEC_CAADCR1_EN_BUF_ADCL_MASK;
}

/** @brief Disable the ADCL reference buffer. */
static inline void ll_icodec_disable_adcl_buffer(void)
{
    ICODEC->caadcr1 &= ~ICODEC_CAADCR1_EN_BUF_ADCL_MASK;
}

/** @brief Enable the ADCL clock. */
static inline void ll_icodec_enable_adcl_clock(void)
{
    ICODEC->caadcr1 |= ICODEC_CAADCR1_EN_CLK_ADCL_MASK;
}

/** @brief Disable the ADCL clock. */
static inline void ll_icodec_disable_adcl_clock(void)
{
    ICODEC->caadcr1 &= ~ICODEC_CAADCR1_EN_CLK_ADCL_MASK;
}

/** @brief Enable the ADCL ADC module. */
static inline void ll_icodec_enable_adcl(void)
{
    ICODEC->caadcr1 |= ICODEC_CAADCR1_EN_ADCL_MASK;
}

/** @brief Disable the ADCL ADC module. */
static inline void ll_icodec_disable_adcl(void)
{
    ICODEC->caadcr1 &= ~ICODEC_CAADCR1_EN_ADCL_MASK;
}

/* ---- CAADCR2 (0x0C4): analog MIC/ALC left channel ---- */

/** @brief Read the full CAADCR2 register value. */
static inline uint32_t ll_icodec_get_caadcr2(void)
{
    return ICODEC->caadcr2;
}

/** @brief Write the full CAADCR2 register value. */
static inline void ll_icodec_set_caadcr2(uint32_t value)
{
    ICODEC->caadcr2 = value;
}

/** @brief Unmute the left MIC path. */
static inline void ll_icodec_unmute_mic_left(void)
{
    ICODEC->caadcr2 |= ICODEC_CAADCR2_MUTE_MICL_MASK;
}

/** @brief Mute the left MIC path. */
static inline void ll_icodec_mute_mic_left(void)
{
    ICODEC->caadcr2 &= ~ICODEC_CAADCR2_MUTE_MICL_MASK;
}

/** @brief Release MICL initialization and enter normal operation. */
static inline void ll_icodec_release_mic_left_initial(void)
{
    ICODEC->caadcr2 |= ICODEC_CAADCR2_INITIAL_MICL_MASK;
}

/** @brief Put MICL into initialization state. */
static inline void ll_icodec_assert_mic_left_initial(void)
{
    ICODEC->caadcr2 &= ~ICODEC_CAADCR2_INITIAL_MICL_MASK;
}

/** @brief Release ALCL initialization and enter normal operation. */
static inline void ll_icodec_release_alc_left_initial(void)
{
    ICODEC->caadcr2 |= ICODEC_CAADCR2_INITIAL_ALCL_MASK;
}

/** @brief Put ALCL into initialization state. */
static inline void ll_icodec_assert_alc_left_initial(void)
{
    ICODEC->caadcr2 &= ~ICODEC_CAADCR2_INITIAL_ALCL_MASK;
}

/** @brief Enable the left MIC module. */
static inline void ll_icodec_enable_mic_left(void)
{
    ICODEC->caadcr2 |= ICODEC_CAADCR2_EN_MICL_MASK;
}

/** @brief Disable the left MIC module. */
static inline void ll_icodec_disable_mic_left(void)
{
    ICODEC->caadcr2 &= ~ICODEC_CAADCR2_EN_MICL_MASK;
}

/** @brief Enable the left ALC module. */
static inline void ll_icodec_enable_alc_left(void)
{
    ICODEC->caadcr2 |= ICODEC_CAADCR2_EN_ALCL_MASK;
}

/** @brief Disable the left ALC module. */
static inline void ll_icodec_disable_alc_left(void)
{
    ICODEC->caadcr2 &= ~ICODEC_CAADCR2_EN_ALCL_MASK;
}

/* ---- CAADCR3 (0x0C8): analog ALC left gain ---- */

/** @brief Read the full CAADCR3 register value. */
static inline uint32_t ll_icodec_get_caadcr3(void)
{
    return ICODEC->caadcr3;
}

/** @brief Write the full CAADCR3 register value. */
static inline void ll_icodec_set_caadcr3(uint32_t value)
{
    ICODEC->caadcr3 = value;
}

/**
 * @brief Set ALCL gain when register-controlled PGA gain is selected.
 * @param gain CAADCR3.GAIN_ALCL value, 0 through 31.
 */
static inline void ll_icodec_set_alc_left_gain(uint8_t gain)
{
    im_mmio_field_write_32((uintptr_t)&ICODEC->caadcr3,
                           ICODEC_CAADCR3_GAIN_ALCL_MASK,
                           ICODEC_CAADCR3_GAIN_ALCL_SHIFT,
                           gain);
}

/** @brief Get ALCL gain field value. */
static inline uint32_t ll_icodec_get_alc_left_gain(void)
{
    return im_mmio_field_read_32((uintptr_t)&ICODEC->caadcr3,
                                 ICODEC_CAADCR3_GAIN_ALCL_MASK,
                                 ICODEC_CAADCR3_GAIN_ALCL_SHIFT);
}

/* ---- CAADCR4 (0x0CC): analog MIC left gain ---- */

/** @brief Read the full CAADCR4 register value. */
static inline uint32_t ll_icodec_get_caadcr4(void)
{
    return ICODEC->caadcr4;
}

/** @brief Write the full CAADCR4 register value. */
static inline void ll_icodec_set_caadcr4(uint32_t value)
{
    ICODEC->caadcr4 = value;
}

/**
 * @brief Set MICL gain.
 * @param gain CAADCR4.GAIN_MICL value, 0 through 3.
 */
static inline void ll_icodec_set_mic_left_gain(uint8_t gain)
{
    im_mmio_field_write_32((uintptr_t)&ICODEC->caadcr4,
                           ICODEC_CAADCR4_GAIN_MICL_MASK,
                           ICODEC_CAADCR4_GAIN_MICL_SHIFT,
                           gain);
}

/** @brief Get MICL gain field value. */
static inline uint32_t ll_icodec_get_mic_left_gain(void)
{
    return im_mmio_field_read_32((uintptr_t)&ICODEC->caadcr4,
                                 ICODEC_CAADCR4_GAIN_MICL_MASK,
                                 ICODEC_CAADCR4_GAIN_MICL_SHIFT);
}

/* ---- CAGCR1-CAGCR14 (0x100-0x138): ALC/AGC ---- */

/** @brief Read the full CAGCR1 register value. */
static inline uint32_t ll_icodec_get_cagcr1(void)
{
    return ICODEC->cagcr1;
}

/** @brief Write the full CAGCR1 register value. */
static inline void ll_icodec_set_cagcr1(uint32_t value)
{
    ICODEC->cagcr1 = value;
}

/** @brief Read the full CAGCR2 register value. */
static inline uint32_t ll_icodec_get_cagcr2(void)
{
    return ICODEC->cagcr2;
}

/** @brief Write the full CAGCR2 register value. */
static inline void ll_icodec_set_cagcr2(uint32_t value)
{
    ICODEC->cagcr2 = value;
}

/** @brief Read the full CAGCR3 register value. */
static inline uint32_t ll_icodec_get_cagcr3(void)
{
    return ICODEC->cagcr3;
}

/** @brief Write the full CAGCR3 register value. */
static inline void ll_icodec_set_cagcr3(uint32_t value)
{
    ICODEC->cagcr3 = value;
}

/** @brief Read the full CAGCR4 register value. */
static inline uint32_t ll_icodec_get_cagcr4(void)
{
    return ICODEC->cagcr4;
}

/** @brief Write the full CAGCR4 register value. */
static inline void ll_icodec_set_cagcr4(uint32_t value)
{
    ICODEC->cagcr4 = value;
}

/** @brief Read the full CAGCR5 register value. */
static inline uint32_t ll_icodec_get_cagcr5(void)
{
    return ICODEC->cagcr5;
}

/** @brief Write the full CAGCR5 register value. */
static inline void ll_icodec_set_cagcr5(uint32_t value)
{
    ICODEC->cagcr5 = value;
}

/** @brief Read the full CAGCR6 register value. */
static inline uint32_t ll_icodec_get_cagcr6(void)
{
    return ICODEC->cagcr6;
}

/** @brief Write the full CAGCR6 register value. */
static inline void ll_icodec_set_cagcr6(uint32_t value)
{
    ICODEC->cagcr6 = value;
}

/** @brief Read the full CAGCR7 register value. */
static inline uint32_t ll_icodec_get_cagcr7(void)
{
    return ICODEC->cagcr7;
}

/** @brief Write the full CAGCR7 register value. */
static inline void ll_icodec_set_cagcr7(uint32_t value)
{
    ICODEC->cagcr7 = value;
}

/** @brief Read the full CAGCR8 register value. */
static inline uint32_t ll_icodec_get_cagcr8(void)
{
    return ICODEC->cagcr8;
}

/** @brief Write the full CAGCR8 register value. */
static inline void ll_icodec_set_cagcr8(uint32_t value)
{
    ICODEC->cagcr8 = value;
}

/** @brief Read the full CAGCR9 register value. */
static inline uint32_t ll_icodec_get_cagcr9(void)
{
    return ICODEC->cagcr9;
}

/** @brief Write the full CAGCR9 register value. */
static inline void ll_icodec_set_cagcr9(uint32_t value)
{
    ICODEC->cagcr9 = value;
}

/** @brief Read the full CAGCR10 register value. */
static inline uint32_t ll_icodec_get_cagcr10(void)
{
    return ICODEC->cagcr10;
}

/** @brief Write the full CAGCR10 register value. */
static inline void ll_icodec_set_cagcr10(uint32_t value)
{
    ICODEC->cagcr10 = value;
}

/** @brief Read the full CAGCR11 register value. */
static inline uint32_t ll_icodec_get_cagcr11(void)
{
    return ICODEC->cagcr11;
}

/** @brief Write the full CAGCR11 register value. */
static inline void ll_icodec_set_cagcr11(uint32_t value)
{
    ICODEC->cagcr11 = value;
}

/** @brief Read the full CAGCR12 register value. */
static inline uint32_t ll_icodec_get_cagcr12(void)
{
    return ICODEC->cagcr12;
}

/** @brief Write the full CAGCR12 register value. */
static inline void ll_icodec_set_cagcr12(uint32_t value)
{
    ICODEC->cagcr12 = value;
}

/** @brief Read the full CAGCR13 register value. */
static inline uint32_t ll_icodec_get_cagcr13(void)
{
    return ICODEC->cagcr13;
}

/** @brief Write the full CAGCR13 register value. */
static inline void ll_icodec_set_cagcr13(uint32_t value)
{
    ICODEC->cagcr13 = value;
}

/** @brief Read the full read-only CAGCR14 register value. */
static inline uint32_t ll_icodec_get_cagcr14(void)
{
    return ICODEC->cagcr14;
}

/** @brief Set AGC hold time. */
static inline void ll_icodec_set_agc_hold_time(uint8_t hold_time)
{
    im_mmio_field_write_32((uintptr_t)&ICODEC->cagcr1,
                           ICODEC_CAGCR1_AGC_HOLD_TIME_MASK,
                           ICODEC_CAGCR1_AGC_HOLD_TIME_SHIFT,
                           hold_time);
}

/** @brief Get AGC hold time. */
static inline uint32_t ll_icodec_get_agc_hold_time(void)
{
    return im_mmio_field_read_32((uintptr_t)&ICODEC->cagcr1,
                                 ICODEC_CAGCR1_AGC_HOLD_TIME_MASK,
                                 ICODEC_CAGCR1_AGC_HOLD_TIME_SHIFT);
}

/** @brief Set AGC decay time. */
static inline void ll_icodec_set_agc_decay_time(uint8_t decay_time)
{
    im_mmio_field_write_32((uintptr_t)&ICODEC->cagcr2,
                           ICODEC_CAGCR2_AGC_DECAY_TIME_MASK,
                           ICODEC_CAGCR2_AGC_DECAY_TIME_SHIFT,
                           decay_time);
}

/** @brief Get AGC decay time. */
static inline uint32_t ll_icodec_get_agc_decay_time(void)
{
    return im_mmio_field_read_32((uintptr_t)&ICODEC->cagcr2,
                                 ICODEC_CAGCR2_AGC_DECAY_TIME_MASK,
                                 ICODEC_CAGCR2_AGC_DECAY_TIME_SHIFT);
}

/** @brief Set AGC attack time. */
static inline void ll_icodec_set_agc_attack_time(uint8_t attack_time)
{
    im_mmio_field_write_32((uintptr_t)&ICODEC->cagcr2,
                           ICODEC_CAGCR2_AGC_ATTACK_TIME_MASK,
                           ICODEC_CAGCR2_AGC_ATTACK_TIME_SHIFT,
                           attack_time);
}

/** @brief Get AGC attack time. */
static inline uint32_t ll_icodec_get_agc_attack_time(void)
{
    return im_mmio_field_read_32((uintptr_t)&ICODEC->cagcr2,
                                 ICODEC_CAGCR2_AGC_ATTACK_TIME_MASK,
                                 ICODEC_CAGCR2_AGC_ATTACK_TIME_SHIFT);
}

/** @brief Select AGC normal mode. CAGCR3.AGC_MODE_SEL = 0. */
static inline void ll_icodec_select_agc_normal_mode(void)
{
    ICODEC->cagcr3 &= ~ICODEC_CAGCR3_AGC_MODE_SEL_MASK;
}

/** @brief Select AGC limiter mode. CAGCR3.AGC_MODE_SEL = 1. */
static inline void ll_icodec_select_agc_limiter_mode(void)
{
    ICODEC->cagcr3 |= ICODEC_CAGCR3_AGC_MODE_SEL_MASK;
}

/** @brief Check whether AGC limiter mode is selected. */
static inline bool ll_icodec_is_agc_limiter_mode_selected(void)
{
    return (ICODEC->cagcr3 & ICODEC_CAGCR3_AGC_MODE_SEL_MASK) != 0U;
}

/** @brief Enable user-controlled zero-crossing for AGC. */
static inline void ll_icodec_enable_agc_user_zero_cross(void)
{
    ICODEC->cagcr3 |= ICODEC_CAGCR3_AGC_USER_ZERO_CROSS_ENABLE_MASK;
}

/** @brief Disable user-controlled zero-crossing for AGC. */
static inline void ll_icodec_disable_agc_user_zero_cross(void)
{
    ICODEC->cagcr3 &= ~ICODEC_CAGCR3_AGC_USER_ZERO_CROSS_ENABLE_MASK;
}

/** @brief Check whether user-controlled zero-crossing for AGC is enabled. */
static inline bool ll_icodec_is_agc_user_zero_cross_enabled(void)
{
    return (ICODEC->cagcr3 &
            ICODEC_CAGCR3_AGC_USER_ZERO_CROSS_ENABLE_MASK) != 0U;
}

/** @brief Enable AGC recovery mode bit. */
static inline void ll_icodec_enable_agc_recovery_mode(void)
{
    ICODEC->cagcr3 |= ICODEC_CAGCR3_RECOVERY_MODES_MASK;
}

/** @brief Disable AGC recovery mode bit. */
static inline void ll_icodec_disable_agc_recovery_mode(void)
{
    ICODEC->cagcr3 &= ~ICODEC_CAGCR3_RECOVERY_MODES_MASK;
}

/** @brief Check whether AGC recovery mode is enabled. */
static inline bool ll_icodec_is_agc_recovery_mode_enabled(void)
{
    return (ICODEC->cagcr3 & ICODEC_CAGCR3_RECOVERY_MODES_MASK) != 0U;
}

/** @brief Enable AGC fast decrement. */
static inline void ll_icodec_enable_agc_fast_decrement(void)
{
    ICODEC->cagcr3 |= ICODEC_CAGCR3_FAST_DECREMENT_MASK;
}

/** @brief Disable AGC fast decrement. */
static inline void ll_icodec_disable_agc_fast_decrement(void)
{
    ICODEC->cagcr3 &= ~ICODEC_CAGCR3_FAST_DECREMENT_MASK;
}

/** @brief Check whether AGC fast decrement is enabled. */
static inline bool ll_icodec_is_agc_fast_decrement_enabled(void)
{
    return (ICODEC->cagcr3 & ICODEC_CAGCR3_FAST_DECREMENT_MASK) != 0U;
}

/** @brief Enable AGC noise gate. */
static inline void ll_icodec_enable_agc_noise_gate(void)
{
    ICODEC->cagcr3 |= ICODEC_CAGCR3_AGC_NOISE_GATE_MASK;
}

/** @brief Disable AGC noise gate. */
static inline void ll_icodec_disable_agc_noise_gate(void)
{
    ICODEC->cagcr3 &= ~ICODEC_CAGCR3_AGC_NOISE_GATE_MASK;
}

/** @brief Check whether AGC noise gate is enabled. */
static inline bool ll_icodec_is_agc_noise_gate_enabled(void)
{
    return (ICODEC->cagcr3 & ICODEC_CAGCR3_AGC_NOISE_GATE_MASK) != 0U;
}

/** @brief Set AGC noise gate threshold. */
static inline void ll_icodec_set_agc_noise_gate_threshold(uint8_t threshold)
{
    im_mmio_field_write_32(
        (uintptr_t)&ICODEC->cagcr3,
        ICODEC_CAGCR3_AGC_NOISE_GATE_THRESHOLD_MASK,
        ICODEC_CAGCR3_AGC_NOISE_GATE_THRESHOLD_SHIFT,
        threshold);
}

/** @brief Get AGC noise gate threshold. */
static inline uint32_t ll_icodec_get_agc_noise_gate_threshold(void)
{
    return im_mmio_field_read_32(
        (uintptr_t)&ICODEC->cagcr3,
        ICODEC_CAGCR3_AGC_NOISE_GATE_THRESHOLD_MASK,
        ICODEC_CAGCR3_AGC_NOISE_GATE_THRESHOLD_SHIFT);
}

/** @brief Enable zero-crossing for the left input PGA. */
static inline void ll_icodec_enable_left_input_pga_zero_cross(void)
{
    ICODEC->cagcr4 |= ICODEC_CAGCR4_LEFT_INPUT_PGA_ZERO_CROSS_ENABLE_MASK;
}

/** @brief Disable zero-crossing for the left input PGA. */
static inline void ll_icodec_disable_left_input_pga_zero_cross(void)
{
    ICODEC->cagcr4 &= ~ICODEC_CAGCR4_LEFT_INPUT_PGA_ZERO_CROSS_ENABLE_MASK;
}

/** @brief Check whether zero-crossing for the left input PGA is enabled. */
static inline bool ll_icodec_is_left_input_pga_zero_cross_enabled(void)
{
    return (ICODEC->cagcr4 &
            ICODEC_CAGCR4_LEFT_INPUT_PGA_ZERO_CROSS_ENABLE_MASK) != 0U;
}

/** @brief Set left input PGA gain. */
static inline void ll_icodec_set_left_input_pga_gain(uint8_t gain)
{
    im_mmio_field_write_32((uintptr_t)&ICODEC->cagcr4,
                           ICODEC_CAGCR4_LEFT_INPUT_PGA_GAIN_MASK,
                           ICODEC_CAGCR4_LEFT_INPUT_PGA_GAIN_SHIFT,
                           gain);
}

/** @brief Get left input PGA gain. */
static inline uint32_t ll_icodec_get_left_input_pga_gain(void)
{
    return im_mmio_field_read_32((uintptr_t)&ICODEC->cagcr4,
                                 ICODEC_CAGCR4_LEFT_INPUT_PGA_GAIN_MASK,
                                 ICODEC_CAGCR4_LEFT_INPUT_PGA_GAIN_SHIFT);
}

/** @brief Set AGC maximum level low 8 bits. */
static inline void ll_icodec_set_agc_max_low8(uint8_t value)
{
    im_mmio_field_write_32((uintptr_t)&ICODEC->cagcr5,
                           ICODEC_CAGCR5_L8MAX_MASK,
                           ICODEC_CAGCR5_L8MAX_SHIFT,
                           value);
}

/** @brief Get AGC maximum level low 8 bits. */
static inline uint32_t ll_icodec_get_agc_max_low8(void)
{
    return im_mmio_field_read_32((uintptr_t)&ICODEC->cagcr5,
                                 ICODEC_CAGCR5_L8MAX_MASK,
                                 ICODEC_CAGCR5_L8MAX_SHIFT);
}

/** @brief Set AGC maximum level high 7 bits. */
static inline void ll_icodec_set_agc_max_high7(uint8_t value)
{
    im_mmio_field_write_32((uintptr_t)&ICODEC->cagcr6,
                           ICODEC_CAGCR6_H7MAX_MASK,
                           ICODEC_CAGCR6_H7MAX_SHIFT,
                           value);
}

/** @brief Get AGC maximum level high 7 bits. */
static inline uint32_t ll_icodec_get_agc_max_high7(void)
{
    return im_mmio_field_read_32((uintptr_t)&ICODEC->cagcr6,
                                 ICODEC_CAGCR6_H7MAX_MASK,
                                 ICODEC_CAGCR6_H7MAX_SHIFT);
}

/** @brief Set AGC minimum level low 8 bits. */
static inline void ll_icodec_set_agc_min_low8(uint8_t value)
{
    im_mmio_field_write_32((uintptr_t)&ICODEC->cagcr7,
                           ICODEC_CAGCR7_L8MIN_MASK,
                           ICODEC_CAGCR7_L8MIN_SHIFT,
                           value);
}

/** @brief Get AGC minimum level low 8 bits. */
static inline uint32_t ll_icodec_get_agc_min_low8(void)
{
    return im_mmio_field_read_32((uintptr_t)&ICODEC->cagcr7,
                                 ICODEC_CAGCR7_L8MIN_MASK,
                                 ICODEC_CAGCR7_L8MIN_SHIFT);
}

/** @brief Set AGC minimum level high 7 bits. */
static inline void ll_icodec_set_agc_min_high7(uint8_t value)
{
    im_mmio_field_write_32((uintptr_t)&ICODEC->cagcr8,
                           ICODEC_CAGCR8_H7MIN_MASK,
                           ICODEC_CAGCR8_H7MIN_SHIFT,
                           value);
}

/** @brief Get AGC minimum level high 7 bits. */
static inline uint32_t ll_icodec_get_agc_min_high7(void)
{
    return im_mmio_field_read_32((uintptr_t)&ICODEC->cagcr8,
                                 ICODEC_CAGCR8_H7MIN_MASK,
                                 ICODEC_CAGCR8_H7MIN_SHIFT);
}

/** @brief Enable AGC function. */
static inline void ll_icodec_enable_agc(void)
{
    ICODEC->cagcr9 |= ICODEC_CAGCR9_AGC_FUNCTION_SELECT_MASK;
}

/** @brief Disable AGC function. */
static inline void ll_icodec_disable_agc(void)
{
    ICODEC->cagcr9 &= ~ICODEC_CAGCR9_AGC_FUNCTION_SELECT_MASK;
}

/** @brief Check whether AGC function is enabled. */
static inline bool ll_icodec_is_agc_enabled(void)
{
    return (ICODEC->cagcr9 & ICODEC_CAGCR9_AGC_FUNCTION_SELECT_MASK) != 0U;
}

/** @brief Set PGA maximum gain limit. */
static inline void ll_icodec_set_pga_maximum_gain(uint8_t gain)
{
    im_mmio_field_write_32((uintptr_t)&ICODEC->cagcr9,
                           ICODEC_CAGCR9_PGA_MAXIMUM_GAIN_MASK,
                           ICODEC_CAGCR9_PGA_MAXIMUM_GAIN_SHIFT,
                           gain);
}

/** @brief Get PGA maximum gain limit. */
static inline uint32_t ll_icodec_get_pga_maximum_gain(void)
{
    return im_mmio_field_read_32((uintptr_t)&ICODEC->cagcr9,
                                 ICODEC_CAGCR9_PGA_MAXIMUM_GAIN_MASK,
                                 ICODEC_CAGCR9_PGA_MAXIMUM_GAIN_SHIFT);
}

/** @brief Set PGA minimum gain limit. */
static inline void ll_icodec_set_pga_minimum_gain(uint8_t gain)
{
    im_mmio_field_write_32((uintptr_t)&ICODEC->cagcr9,
                           ICODEC_CAGCR9_PGA_MINIMUM_GAIN_MASK,
                           ICODEC_CAGCR9_PGA_MINIMUM_GAIN_SHIFT,
                           gain);
}

/** @brief Get PGA minimum gain limit. */
static inline uint32_t ll_icodec_get_pga_minimum_gain(void)
{
    return im_mmio_field_read_32((uintptr_t)&ICODEC->cagcr9,
                                 ICODEC_CAGCR9_PGA_MINIMUM_GAIN_MASK,
                                 ICODEC_CAGCR9_PGA_MINIMUM_GAIN_SHIFT);
}

/** @brief Enable the AGC slow clock for zero-cross timeout. */
static inline void ll_icodec_enable_agc_slow_clock(void)
{
    ICODEC->cagcr10 |= ICODEC_CAGCR10_SLOW_CLOCK_ENABLED_MASK;
}

/** @brief Disable the AGC slow clock. */
static inline void ll_icodec_disable_agc_slow_clock(void)
{
    ICODEC->cagcr10 &= ~ICODEC_CAGCR10_SLOW_CLOCK_ENABLED_MASK;
}

/** @brief Check whether the AGC slow clock is enabled. */
static inline bool ll_icodec_is_agc_slow_clock_enabled(void)
{
    return (ICODEC->cagcr10 & ICODEC_CAGCR10_SLOW_CLOCK_ENABLED_MASK) != 0U;
}

/**
 * @brief Set approximate sample rate for AGC timing.
 * @param sample_rate CAGCR10.APPROXIMATE_SAMPLE_RATE value: 0=96kHz, 1=48kHz,
 *        2=44.1kHz, 3=32kHz, 4=24kHz, 5=16kHz, 6=12kHz, 7=8kHz.
 */
static inline void ll_icodec_set_agc_approximate_sample_rate(uint8_t sample_rate)
{
    im_mmio_field_write_32(
        (uintptr_t)&ICODEC->cagcr10,
        ICODEC_CAGCR10_APPROXIMATE_SAMPLE_RATE_MASK,
        ICODEC_CAGCR10_APPROXIMATE_SAMPLE_RATE_SHIFT,
        sample_rate);
}

/** @brief Get approximate sample rate for AGC timing. */
static inline uint32_t ll_icodec_get_agc_approximate_sample_rate(void)
{
    return im_mmio_field_read_32(
        (uintptr_t)&ICODEC->cagcr10,
        ICODEC_CAGCR10_APPROXIMATE_SAMPLE_RATE_MASK,
        ICODEC_CAGCR10_APPROXIMATE_SAMPLE_RATE_SHIFT);
}

/** @brief Set AGC peak detector update speed. */
static inline void ll_icodec_set_agc_peak_speed(uint8_t speed)
{
    im_mmio_field_write_32((uintptr_t)&ICODEC->cagcr11,
                           ICODEC_CAGCR11_PSAGC_MASK,
                           ICODEC_CAGCR11_PSAGC_SHIFT,
                           speed);
}

/** @brief Get AGC peak detector update speed. */
static inline uint32_t ll_icodec_get_agc_peak_speed(void)
{
    return im_mmio_field_read_32((uintptr_t)&ICODEC->cagcr11,
                                 ICODEC_CAGCR11_PSAGC_MASK,
                                 ICODEC_CAGCR11_PSAGC_SHIFT);
}

/** @brief Set AGC peak detector decay speed. */
static inline void ll_icodec_set_agc_peak_decay(uint8_t decay)
{
    im_mmio_field_write_32((uintptr_t)&ICODEC->cagcr11,
                           ICODEC_CAGCR11_PDAGC_MASK,
                           ICODEC_CAGCR11_PDAGC_SHIFT,
                           decay);
}

/** @brief Get AGC peak detector decay speed. */
static inline uint32_t ll_icodec_get_agc_peak_decay(void)
{
    return im_mmio_field_read_32((uintptr_t)&ICODEC->cagcr11,
                                 ICODEC_CAGCR11_PDAGC_MASK,
                                 ICODEC_CAGCR11_PDAGC_SHIFT);
}

/** @brief Set AGC zero-cross timeout counter. */
static inline void ll_icodec_set_agc_zero_cross_timeout(uint8_t timeout_count)
{
    im_mmio_field_write_32((uintptr_t)&ICODEC->cagcr12,
                           ICODEC_CAGCR12_TC_MASK,
                           ICODEC_CAGCR12_TC_SHIFT,
                           timeout_count);
}

/** @brief Get AGC zero-cross timeout counter. */
static inline uint32_t ll_icodec_get_agc_zero_cross_timeout(void)
{
    return im_mmio_field_read_32((uintptr_t)&ICODEC->cagcr12,
                                 ICODEC_CAGCR12_TC_MASK,
                                 ICODEC_CAGCR12_TC_SHIFT);
}

/** @brief Set ALC noise decision delay. */
static inline void ll_icodec_set_alc_noise_delay(uint8_t delay)
{
    im_mmio_field_write_32((uintptr_t)&ICODEC->cagcr13,
                           ICODEC_CAGCR13_TD_MASK,
                           ICODEC_CAGCR13_TD_SHIFT,
                           delay);
}

/** @brief Get ALC noise decision delay. */
static inline uint32_t ll_icodec_get_alc_noise_delay(void)
{
    return im_mmio_field_read_32((uintptr_t)&ICODEC->cagcr13,
                                 ICODEC_CAGCR13_TD_MASK,
                                 ICODEC_CAGCR13_TD_SHIFT);
}

/** @brief Read the read-only AGC gain probe value. */
static inline uint32_t ll_icodec_get_agc_gain_probe(void)
{
    return im_mmio_field_read_32((uintptr_t)&ICODEC->cagcr14,
                                 ICODEC_CAGCR14_AGCGP_MASK,
                                 ICODEC_CAGCR14_AGCGP_SHIFT);
}

#ifdef __cplusplus
}
#endif

#endif /* LL_ICODEC_H */
