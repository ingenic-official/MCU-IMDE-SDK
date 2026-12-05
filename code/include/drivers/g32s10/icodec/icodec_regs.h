/**
 * @file icodec_regs.h
 * @brief G32S10 ICODEC base address, register layout, and bit helpers.
 */
#ifndef G32S10_ICODEC_REGS_H
#define G32S10_ICODEC_REGS_H

#include "base.h"
#include "im_reg.h"
#include "im_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief G32S10 ICODEC register layout.
 *
 * DAC-related registers are kept here because they exist in the hardware
 * register map. Their presence does not imply that the SoC audio path exposes
 * AIC + internal codec playback capability.
 */
struct icodec_regs {
    __IO uint32_t cdgr;                        /**< 0x000 Digital global register. */
    __IO uint32_t cddacr1;                     /**< 0x004 Digital DAC register 1. */
    __IO uint32_t cddacr2;                     /**< 0x008 Digital DAC register 2. */
    __IO uint32_t cddacr3;                     /**< 0x00C Digital DAC register 3. */
    __IO uint32_t cddacr4;                     /**< 0x010 Digital DAC register 4. */
    __IO uint32_t cddacr5;                     /**< 0x014 Digital DAC register 5. */
    __IO uint32_t cddacr6;                     /**< 0x018 Digital DAC register 6. */
    uint32_t reserved_0[2];                    /**< 0x01C-0x020 Reserved. */
    __IO uint32_t cdadcr1;                     /**< 0x024 Digital ADC register 1. */
    __IO uint32_t cdadcr2;                     /**< 0x028 Digital ADC register 2. */
    __IO uint32_t cdadcr3;                     /**< 0x02C Digital ADC register 3. */
    __IO uint32_t cdadcr4;                     /**< 0x030 Digital ADC register 4. */
    __IO uint32_t cdadcr5;                     /**< 0x034 Digital ADC register 5. */
    uint32_t reserved_1[18];                   /**< 0x038-0x07C Reserved. */
    __IO uint32_t cagr1;                       /**< 0x080 Analog global register 1. */
    __IO uint32_t cagr2;                       /**< 0x084 Analog global register 2. */
    __IO uint32_t cagr3;                       /**< 0x088 Analog global register 3. */
    uint32_t reserved_2[5];                    /**< 0x08C-0x09C Reserved. */
    __IO uint32_t cadacr1;                     /**< 0x0A0 Analog DAC register 1. */
    __IO uint32_t cadacr2;                     /**< 0x0A4 Analog DAC register 2. */
    __IO uint32_t cadacr3;                     /**< 0x0A8 Analog DAC register 3. */
    __IO uint32_t cadacr4;                     /**< 0x0AC Analog DAC register 4. */
    uint32_t reserved_3[4];                    /**< 0x0B0-0x0BC Reserved. */
    __IO uint32_t caadcr1;                     /**< 0x0C0 Analog ADC register 1. */
    __IO uint32_t caadcr2;                     /**< 0x0C4 Analog ADC register 2. */
    __IO uint32_t caadcr3;                     /**< 0x0C8 Analog ADC register 3. */
    __IO uint32_t caadcr4;                     /**< 0x0CC Analog ADC register 4. */
    uint32_t reserved_4[12];                   /**< 0x0D0-0x0FC Reserved. */
    __IO uint32_t cagcr1;                      /**< 0x100 AGC register 1. */
    __IO uint32_t cagcr2;                      /**< 0x104 AGC register 2. */
    __IO uint32_t cagcr3;                      /**< 0x108 AGC register 3. */
    __IO uint32_t cagcr4;                      /**< 0x10C AGC register 4. */
    uint32_t reserved_5[1];                    /**< 0x110 Reserved. */
    __IO uint32_t cagcr5;                      /**< 0x114 AGC register 5. */
    __IO uint32_t cagcr6;                      /**< 0x118 AGC register 6. */
    __IO uint32_t cagcr7;                      /**< 0x11C AGC register 7. */
    __IO uint32_t cagcr8;                      /**< 0x120 AGC register 8. */
    __IO uint32_t cagcr9;                      /**< 0x124 AGC register 9. */
    __IO uint32_t cagcr10;                     /**< 0x128 AGC register 10. */
    __IO uint32_t cagcr11;                     /**< 0x12C AGC register 11. */
    __IO uint32_t cagcr12;                     /**< 0x130 AGC register 12. */
    __IO uint32_t cagcr13;                     /**< 0x134 AGC register 13. */
    __I  uint32_t cagcr14;                     /**< 0x138 AGC register 14. */
};

/** @brief ICODEC register block type. */
typedef struct icodec_regs icodec_regs_t;

/** @brief ICODEC register block instance. */
#define ICODEC                             ((icodec_regs_t *)(uintptr_t)CODEC_IOBASE)

/** @name CDGR(0x000) bit helpers
 *  @{ */
#define ICODEC_CDGR_ADC_RST_N_MASK         ((uint32_t)1U << 5U)
#define ICODEC_CDGR_DAC_RST_N_MASK         ((uint32_t)1U << 4U)
#define ICODEC_CDGR_REG_BIST_EN_MASK       ((uint32_t)1U << 1U)
#define ICODEC_CDGR_SYS_RST_N_MASK         ((uint32_t)1U << 0U)
/** @} */

/** @name CDDACR1(0x004) bit helpers
 *  @{ */
#define ICODEC_CDDACR1_DAC_I2S_WL_SHIFT    (4U)
#define ICODEC_CDDACR1_DAC_I2S_WL_MASK     ((uint32_t)0x3U << ICODEC_CDDACR1_DAC_I2S_WL_SHIFT)
#define ICODEC_CDDACR1_DAC_I2S_FMT_SHIFT   (2U)
#define ICODEC_CDDACR1_DAC_I2S_FMT_MASK    ((uint32_t)0x3U << ICODEC_CDDACR1_DAC_I2S_FMT_SHIFT)
/** @} */

/** @name CDDACR2(0x008) bit helpers
 *  @{ */
#define ICODEC_CDDACR2_DAC_I2S_LRP_MASK            ((uint32_t)1U << 7U)
#define ICODEC_CDDACR2_DAC_I2S_LR_SWAP_MASK        ((uint32_t)1U << 6U)
#define ICODEC_CDDACR2_DAC_I2S_MST_EN_FUNC_MASK    ((uint32_t)1U << 5U)
#define ICODEC_CDDACR2_DAC_I2S_MST_EN_PIN_MASK     ((uint32_t)1U << 4U)
#define ICODEC_CDDACR2_DAC_CLK_INV_MASK            ((uint32_t)1U << 2U)
#define ICODEC_CDDACR2_DAC_I2S_SCK_INV_MASK        ((uint32_t)1U << 1U)
#define ICODEC_CDDACR2_DAC_I2S_RST_N_MASK          ((uint32_t)1U << 0U)
/** @} */

/** @name CDDACR3(0x00C) bit helpers
 *  @{ */
#define ICODEC_CDDACR3_DAC_MUTE_EN_MASK            ((uint32_t)1U << 7U)
#define ICODEC_CDDACR3_DAC_MUTE_SR_SHIFT           (4U)
#define ICODEC_CDDACR3_DAC_MUTE_SR_MASK            ((uint32_t)0x7U << ICODEC_CDDACR3_DAC_MUTE_SR_SHIFT)
#define ICODEC_CDDACR3_DA_EN_MASK                  ((uint32_t)1U << 3U)
#define ICODEC_CDDACR3_DITHER_EN_MASK              ((uint32_t)1U << 2U)
#define ICODEC_CDDACR3_DITHER_LEVEL_MASK           ((uint32_t)1U << 1U)
#define ICODEC_CDDACR3_DITHER_SIGN_MASK            ((uint32_t)1U << 0U)
/** @} */

/** @name CDDACR4(0x010) bit helpers
 *  @{ */
#define ICODEC_CDDACR4_DAC_DEEMP_SEL_SHIFT         (0U)
#define ICODEC_CDDACR4_DAC_DEEMP_SEL_MASK          ((uint32_t)0x3U << ICODEC_CDDACR4_DAC_DEEMP_SEL_SHIFT)
/** @} */

/** @name CDDACR5(0x014) bit helpers
 *  @{ */
#define ICODEC_CDDACR5_DAC_BIST_SEL_L_SHIFT        (2U)
#define ICODEC_CDDACR5_DAC_BIST_SEL_L_MASK         ((uint32_t)0x3U << ICODEC_CDDACR5_DAC_BIST_SEL_L_SHIFT)
#define ICODEC_CDDACR5_DAC_MUTE_L_MASK             ((uint32_t)1U << 0U)
/** @} */

/** @name CDDACR6(0x018) bit helpers
 *  @{ */
#define ICODEC_CDDACR6_DAC_DIG_GAIN_SHIFT          (0U)
#define ICODEC_CDDACR6_DAC_DIG_GAIN_MASK           ((uint32_t)0xFFU << ICODEC_CDDACR6_DAC_DIG_GAIN_SHIFT)
/** @} */

/** @name CDADCR1(0x024) bit helpers
 *  @{ */
#define ICODEC_CDADCR1_ADC_I2S_DAT_SEL_SHIFT       (6U)
#define ICODEC_CDADCR1_ADC_I2S_DAT_SEL_MASK        ((uint32_t)0x3U << ICODEC_CDADCR1_ADC_I2S_DAT_SEL_SHIFT)
#define ICODEC_CDADCR1_ADC_I2S_WL_SHIFT            (4U)
#define ICODEC_CDADCR1_ADC_I2S_WL_MASK             ((uint32_t)0x3U << ICODEC_CDADCR1_ADC_I2S_WL_SHIFT)
#define ICODEC_CDADCR1_ADC_I2S_FMT_SHIFT           (2U)
#define ICODEC_CDADCR1_ADC_I2S_FMT_MASK            ((uint32_t)0x3U << ICODEC_CDADCR1_ADC_I2S_FMT_SHIFT)
/** @} */

/** @name CDADCR2(0x028) bit helpers
 *  @{ */
#define ICODEC_CDADCR2_ADC_I2S_LRP_MASK            ((uint32_t)1U << 7U)
#define ICODEC_CDADCR2_ADC_I2S_MST_EN_FUNC_MASK    ((uint32_t)1U << 5U)
#define ICODEC_CDADCR2_ADC_I2S_MST_EN_PIN_MASK     ((uint32_t)1U << 4U)
#define ICODEC_CDADCR2_ADC_CLK_INV_MASK            ((uint32_t)1U << 2U)
#define ICODEC_CDADCR2_ADC_I2S_SCK_INV_MASK        ((uint32_t)1U << 1U)
#define ICODEC_CDADCR2_ADC_I2S_RST_N_MASK          ((uint32_t)1U << 0U)
/** @} */

/** @name CDADCR3(0x02C) bit helpers
 *  @{ */
#define ICODEC_CDADCR3_ADC_HPF_MODE_SHIFT          (2U)
#define ICODEC_CDADCR3_ADC_HPF_MODE_MASK           ((uint32_t)0x3U << ICODEC_CDADCR3_ADC_HPF_MODE_SHIFT)
#define ICODEC_CDADCR3_ADC_POL_SHIFT               (0U)
#define ICODEC_CDADCR3_ADC_POL_MASK                ((uint32_t)0x3U << ICODEC_CDADCR3_ADC_POL_SHIFT)
/** @} */

/** @name CDADCR4(0x030) bit helpers
 *  @{ */
#define ICODEC_CDADCR4_ADC_BIST_SEL_L_SHIFT        (2U)
#define ICODEC_CDADCR4_ADC_BIST_SEL_L_MASK         ((uint32_t)0x3U << ICODEC_CDADCR4_ADC_BIST_SEL_L_SHIFT)
#define ICODEC_CDADCR4_ADC_PGA_GAIN_EN_L_MASK      ((uint32_t)1U << 0U)
/** @} */

/** @name CDADCR5(0x034) bit helpers
 *  @{ */
#define ICODEC_CDADCR5_ADC_DIG_GAIN_L_SHIFT        (0U)
#define ICODEC_CDADCR5_ADC_DIG_GAIN_L_MASK         ((uint32_t)0xFFU << ICODEC_CDADCR5_ADC_DIG_GAIN_L_SHIFT)
/** @} */

/** @name CAGR1(0x080) bit helpers
 *  @{ */
#define ICODEC_CAGR1_GAIN_MICBIAS_SHIFT            (5U)
#define ICODEC_CAGR1_GAIN_MICBIAS_MASK             ((uint32_t)0x7U << ICODEC_CAGR1_GAIN_MICBIAS_SHIFT)
#define ICODEC_CAGR1_EN_MICBIAS_MASK               ((uint32_t)1U << 3U)
#define ICODEC_CAGR1_EN_IBIAS_ADC_MASK             ((uint32_t)1U << 2U)
#define ICODEC_CAGR1_EN_IBIAS_DAC_MASK             ((uint32_t)1U << 1U)
#define ICODEC_CAGR1_EN_VREF_MASK                  ((uint32_t)1U << 0U)
/** @} */

/** @name CAGR2(0x084) bit helpers
 *  @{ */
#define ICODEC_CAGR2_SEL_VREF_SHIFT                (0U)
#define ICODEC_CAGR2_SEL_VREF_MASK                 ((uint32_t)0xFFU << ICODEC_CAGR2_SEL_VREF_SHIFT)
/** @} */

/** @name CAGR3(0x088) bit helpers
 *  @{ */
#define ICODEC_CAGR3_SEL_IBIAS_ADC_SHIFT           (4U)
#define ICODEC_CAGR3_SEL_IBIAS_ADC_MASK            ((uint32_t)0xFU << ICODEC_CAGR3_SEL_IBIAS_ADC_SHIFT)
#define ICODEC_CAGR3_SEL_IBIAS_DAC_SHIFT           (0U)
#define ICODEC_CAGR3_SEL_IBIAS_DAC_MASK            ((uint32_t)0xFU << ICODEC_CAGR3_SEL_IBIAS_DAC_SHIFT)
/** @} */

/** @name CADACR1(0x0A0) bit helpers
 *  @{ */
#define ICODEC_CADACR1_POP_CTRL_DACL_SHIFT         (5U)
#define ICODEC_CADACR1_POP_CTRL_DACL_MASK          ((uint32_t)0x3U << ICODEC_CADACR1_POP_CTRL_DACL_SHIFT)
#define ICODEC_CADACR1_INITIAL_DACL_MASK           ((uint32_t)1U << 4U)
#define ICODEC_CADACR1_EN_VREF_DACL_MASK           ((uint32_t)1U << 3U)
#define ICODEC_CADACR1_EN_BUF_DACL_MASK            ((uint32_t)1U << 2U)
#define ICODEC_CADACR1_EN_CLK_DACL_MASK            ((uint32_t)1U << 1U)
#define ICODEC_CADACR1_EN_DACL_MASK                ((uint32_t)1U << 0U)
/** @} */

/** @name CADACR2(0x0A4) bit helpers
 *  @{ */
#define ICODEC_CADACR2_MUTE_HPOUTL_MASK            ((uint32_t)1U << 5U)
#define ICODEC_CADACR2_INITIAL_HPOUTL_MASK         ((uint32_t)1U << 2U)
#define ICODEC_CADACR2_EN_HPOUTL_MASK              ((uint32_t)1U << 0U)
/** @} */

/** @name CADACR3(0x0A8) bit helpers
 *  @{ */
#define ICODEC_CADACR3_SEL_HPOUTL_SHIFT            (0U)
#define ICODEC_CADACR3_SEL_HPOUTL_MASK             ((uint32_t)0xFU << ICODEC_CADACR3_SEL_HPOUTL_SHIFT)
/** @} */

/** @name CADACR4(0x0AC) bit helpers
 *  @{ */
#define ICODEC_CADACR4_GAIN_HPOUTL_SHIFT           (0U)
#define ICODEC_CADACR4_GAIN_HPOUTL_MASK            ((uint32_t)0x1FU << ICODEC_CADACR4_GAIN_HPOUTL_SHIFT)
/** @} */

/** @name CAADCR1(0x0C0) bit helpers
 *  @{ */
#define ICODEC_CAADCR1_SEL_ADCL_SHIFT              (5U)
#define ICODEC_CAADCR1_SEL_ADCL_MASK               ((uint32_t)0x3U << ICODEC_CAADCR1_SEL_ADCL_SHIFT)
#define ICODEC_CAADCR1_INITIAL_ADCL_MASK           ((uint32_t)1U << 4U)
#define ICODEC_CAADCR1_EN_ZERO_DET_ADCL_MASK       ((uint32_t)1U << 3U)
#define ICODEC_CAADCR1_EN_BUF_ADCL_MASK            ((uint32_t)1U << 2U)
#define ICODEC_CAADCR1_EN_CLK_ADCL_MASK            ((uint32_t)1U << 1U)
#define ICODEC_CAADCR1_EN_ADCL_MASK                ((uint32_t)1U << 0U)
/** @} */

/** @name CAADCR2(0x0C4) bit helpers
 *  @{ */
#define ICODEC_CAADCR2_MUTE_MICL_MASK              ((uint32_t)1U << 4U)
#define ICODEC_CAADCR2_INITIAL_MICL_MASK           ((uint32_t)1U << 3U)
#define ICODEC_CAADCR2_INITIAL_ALCL_MASK           ((uint32_t)1U << 2U)
#define ICODEC_CAADCR2_EN_MICL_MASK                ((uint32_t)1U << 1U)
#define ICODEC_CAADCR2_EN_ALCL_MASK                ((uint32_t)1U << 0U)
/** @} */

/** @name CAADCR3(0x0C8) bit helpers
 *  @{ */
#define ICODEC_CAADCR3_GAIN_ALCL_SHIFT             (0U)
#define ICODEC_CAADCR3_GAIN_ALCL_MASK              ((uint32_t)0x1FU << ICODEC_CAADCR3_GAIN_ALCL_SHIFT)
/** @} */

/** @name CAADCR4(0x0CC) bit helpers
 *  @{ */
#define ICODEC_CAADCR4_GAIN_MICL_SHIFT             (0U)
#define ICODEC_CAADCR4_GAIN_MICL_MASK              ((uint32_t)0x3U << ICODEC_CAADCR4_GAIN_MICL_SHIFT)
/** @} */

/** @name CAGCR1(0x100) bit helpers
 *  @{ */
#define ICODEC_CAGCR1_AGC_HOLD_TIME_SHIFT          (0U)
#define ICODEC_CAGCR1_AGC_HOLD_TIME_MASK           ((uint32_t)0xFU << ICODEC_CAGCR1_AGC_HOLD_TIME_SHIFT)
/** @} */

/** @name CAGCR2(0x104) bit helpers
 *  @{ */
#define ICODEC_CAGCR2_AGC_DECAY_TIME_SHIFT         (4U)
#define ICODEC_CAGCR2_AGC_DECAY_TIME_MASK          ((uint32_t)0xFU << ICODEC_CAGCR2_AGC_DECAY_TIME_SHIFT)
#define ICODEC_CAGCR2_AGC_ATTACK_TIME_SHIFT        (0U)
#define ICODEC_CAGCR2_AGC_ATTACK_TIME_MASK         ((uint32_t)0xFU << ICODEC_CAGCR2_AGC_ATTACK_TIME_SHIFT)
/** @} */

/** @name CAGCR3(0x108) bit helpers
 *  @{ */
#define ICODEC_CAGCR3_AGC_MODE_SEL_MASK                 ((uint32_t)1U << 7U)
#define ICODEC_CAGCR3_AGC_USER_ZERO_CROSS_ENABLE_MASK   ((uint32_t)1U << 6U)
#define ICODEC_CAGCR3_RECOVERY_MODES_MASK               ((uint32_t)1U << 5U)
#define ICODEC_CAGCR3_FAST_DECREMENT_MASK               ((uint32_t)1U << 4U)
#define ICODEC_CAGCR3_AGC_NOISE_GATE_MASK               ((uint32_t)1U << 3U)
#define ICODEC_CAGCR3_AGC_NOISE_GATE_THRESHOLD_SHIFT    (0U)
#define ICODEC_CAGCR3_AGC_NOISE_GATE_THRESHOLD_MASK     ((uint32_t)0x7U << ICODEC_CAGCR3_AGC_NOISE_GATE_THRESHOLD_SHIFT)
/** @} */

/** @name CAGCR4(0x10C) bit helpers
 *  @{ */
#define ICODEC_CAGCR4_LEFT_INPUT_PGA_ZERO_CROSS_ENABLE_MASK ((uint32_t)1U << 5U)
#define ICODEC_CAGCR4_LEFT_INPUT_PGA_GAIN_SHIFT             (0U)
#define ICODEC_CAGCR4_LEFT_INPUT_PGA_GAIN_MASK              ((uint32_t)0x1FU << ICODEC_CAGCR4_LEFT_INPUT_PGA_GAIN_SHIFT)
/** @} */

/** @name CAGCR5(0x114) bit helpers
 *  @{ */
#define ICODEC_CAGCR5_L8MAX_SHIFT                   (0U)
#define ICODEC_CAGCR5_L8MAX_MASK                    ((uint32_t)0xFFU << ICODEC_CAGCR5_L8MAX_SHIFT)
/** @} */

/** @name CAGCR6(0x118) bit helpers
 *  @{ */
#define ICODEC_CAGCR6_H7MAX_SHIFT                   (0U)
#define ICODEC_CAGCR6_H7MAX_MASK                    ((uint32_t)0x7FU << ICODEC_CAGCR6_H7MAX_SHIFT)
/** @} */

/** @name CAGCR7(0x11C) bit helpers
 *  @{ */
#define ICODEC_CAGCR7_L8MIN_SHIFT                   (0U)
#define ICODEC_CAGCR7_L8MIN_MASK                    ((uint32_t)0xFFU << ICODEC_CAGCR7_L8MIN_SHIFT)
/** @} */

/** @name CAGCR8(0x120) bit helpers
 *  @{ */
#define ICODEC_CAGCR8_H7MIN_SHIFT                   (0U)
#define ICODEC_CAGCR8_H7MIN_MASK                    ((uint32_t)0x7FU << ICODEC_CAGCR8_H7MIN_SHIFT)
/** @} */

/** @name CAGCR9(0x124) bit helpers
 *  @{ */
#define ICODEC_CAGCR9_AGC_FUNCTION_SELECT_MASK      ((uint32_t)1U << 6U)
#define ICODEC_CAGCR9_PGA_MAXIMUM_GAIN_SHIFT        (3U)
#define ICODEC_CAGCR9_PGA_MAXIMUM_GAIN_MASK         ((uint32_t)0x7U << ICODEC_CAGCR9_PGA_MAXIMUM_GAIN_SHIFT)
#define ICODEC_CAGCR9_PGA_MINIMUM_GAIN_SHIFT        (0U)
#define ICODEC_CAGCR9_PGA_MINIMUM_GAIN_MASK         ((uint32_t)0x7U << ICODEC_CAGCR9_PGA_MINIMUM_GAIN_SHIFT)
/** @} */

/** @name CAGCR10(0x128) bit helpers
 *  @{ */
#define ICODEC_CAGCR10_SLOW_CLOCK_ENABLED_MASK        ((uint32_t)1U << 3U)
#define ICODEC_CAGCR10_APPROXIMATE_SAMPLE_RATE_SHIFT  (0U)
#define ICODEC_CAGCR10_APPROXIMATE_SAMPLE_RATE_MASK   ((uint32_t)0x7U << ICODEC_CAGCR10_APPROXIMATE_SAMPLE_RATE_SHIFT)
/** @} */

/** @name CAGCR11(0x12C) bit helpers
 *  @{ */
#define ICODEC_CAGCR11_PSAGC_SHIFT                  (5U)
#define ICODEC_CAGCR11_PSAGC_MASK                   ((uint32_t)0x7U << ICODEC_CAGCR11_PSAGC_SHIFT)
#define ICODEC_CAGCR11_PDAGC_SHIFT                  (0U)
#define ICODEC_CAGCR11_PDAGC_MASK                   ((uint32_t)0x1FU << ICODEC_CAGCR11_PDAGC_SHIFT)
/** @} */

/** @name CAGCR12(0x130) bit helpers
 *  @{ */
#define ICODEC_CAGCR12_TC_SHIFT                     (0U)
#define ICODEC_CAGCR12_TC_MASK                      ((uint32_t)0xFFU << ICODEC_CAGCR12_TC_SHIFT)
/** @} */

/** @name CAGCR13(0x134) bit helpers
 *  @{ */
#define ICODEC_CAGCR13_TD_SHIFT                     (0U)
#define ICODEC_CAGCR13_TD_MASK                      ((uint32_t)0x1FU << ICODEC_CAGCR13_TD_SHIFT)
/** @} */

/** @name CAGCR14(0x138) bit helpers
 *  @{ */
#define ICODEC_CAGCR14_AGCGP_SHIFT                  (0U)
#define ICODEC_CAGCR14_AGCGP_MASK                   ((uint32_t)0x1FU << ICODEC_CAGCR14_AGCGP_SHIFT)
/** @} */

#ifdef __cplusplus
}
#endif

#endif /* G32S10_ICODEC_REGS_H */
