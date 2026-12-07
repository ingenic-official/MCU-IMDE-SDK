/**
 * @file aic_regs.h
 * @brief G32S10 AIC base address, register layout, and bit helpers.
 */
#ifndef G32S10_AIC_REGS_H
#define G32S10_AIC_REGS_H

#include "base.h"
#include "im_reg.h"
#include "im_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief G32S10 AIC register layout.
 */
struct aic_regs {
    __IO uint32_t aicfr;                       /**< 0x000 AIC function register. */
    __IO uint32_t aiccr;                       /**< 0x004 AIC control register. */
    uint32_t reserved_0[2];                    /**< 0x008-0x00C Reserved. */
    __IO uint32_t i2scr;                       /**< 0x010 I2S control register. */
    __IO uint32_t aicsr;                       /**< 0x014 AIC status register. */
    uint32_t reserved_1[1];                    /**< 0x018 Reserved. */
    __I  uint32_t i2ssr;                       /**< 0x01C I2S status register. */
    uint32_t reserved_2[4];                    /**< 0x020-0x02C Reserved. */
    __IO uint32_t i2sdiv;                      /**< 0x030 I2S clock division register. */
    __IO uint32_t aicdr;                       /**< 0x034 TX/RX FIFO data port. */
    __I  uint32_t aiclr;                       /**< 0x038 Loop FIFO data port. */
    __IO uint32_t aictflr;                     /**< 0x03C Loop FIFO threshold register. */
};

/** @brief AIC register block type. */
typedef struct aic_regs aic_regs_t;

/** @brief AIC register block instance. */
#define AIC                             ((aic_regs_t *)(uintptr_t)AIC_IOBASE)

/** @brief TX FIFO depth in entries. */
#define AIC_TX_FIFO_SIZE                (64U)
/** @brief RX FIFO depth in entries. */
#define AIC_RX_FIFO_SIZE                (64U)
/** @brief Loop FIFO depth in entries. */
#define AIC_LOOP_FIFO_SIZE              (32U)

/** @name AICFR(0x000) bit helpers
 *  @{ */
#define AIC_FR_ENB_SHIFT                (0U)
#define AIC_FR_ENB_MASK                 ((uint32_t)1U << AIC_FR_ENB_SHIFT)
#define AIC_FR_RMASTER_SHIFT            (1U)
#define AIC_FR_RMASTER_MASK             ((uint32_t)1U << AIC_FR_RMASTER_SHIFT)
#define AIC_FR_TMASTER_SHIFT            (2U)
#define AIC_FR_TMASTER_MASK             ((uint32_t)1U << AIC_FR_TMASTER_SHIFT)
#define AIC_FR_RST_MASK                 ((uint32_t)1U << 3U)
#define AIC_FR_AUSEL_MASK               ((uint32_t)1U << 4U)
#define AIC_FR_ICDC_R_MASK              ((uint32_t)1U << 5U)
#define AIC_FR_LSMP_MASK                ((uint32_t)1U << 6U)
#define AIC_FR_ICDC_T_MASK              ((uint32_t)1U << 7U)
#define AIC_FR_DMODE_MASK               ((uint32_t)1U << 8U)
#define AIC_FR_SYSCKD_MASK              ((uint32_t)1U << 11U)
#define AIC_FR_MSB_MASK                 ((uint32_t)1U << 12U)
#define AIC_FR_RST_I_STATUS_SHIFT       (13U)
#define AIC_FR_RST_I_STATUS_MASK        ((uint32_t)1U << AIC_FR_RST_I_STATUS_SHIFT)
#define AIC_FR_RST_O_STATUS_SHIFT       (14U)
#define AIC_FR_RST_O_STATUS_MASK        ((uint32_t)1U << AIC_FR_RST_O_STATUS_SHIFT)
#define AIC_FR_TFTH_SHIFT               (16U)
#define AIC_FR_TFTH_MASK                ((uint32_t)0x1FU << AIC_FR_TFTH_SHIFT)
#define AIC_FR_RFTH_SHIFT               (24U)
#define AIC_FR_RFTH_MASK                ((uint32_t)0x1FU << AIC_FR_RFTH_SHIFT)
#define AIC_FR_AD2DA_LOOP_MASK          ((uint32_t)1U << 29U)
#define AIC_FR_CODEC_SRST_MASK          ((uint32_t)1U << 31U)
/** @} */

/** @name AICCR(0x004) bit helpers
 *  @{ */
#define AIC_CR_EREC_MASK                ((uint32_t)1U << 0U)
#define AIC_CR_ERPL_MASK                ((uint32_t)1U << 1U)
#define AIC_CR_ENLBF_MASK               ((uint32_t)1U << 2U)
#define AIC_CR_ETFS_MASK                ((uint32_t)1U << 3U)
#define AIC_CR_ERFS_MASK                ((uint32_t)1U << 4U)
#define AIC_CR_ETUR_MASK                ((uint32_t)1U << 5U)
#define AIC_CR_EROR_MASK                ((uint32_t)1U << 6U)
#define AIC_CR_RFLUSH_MASK              ((uint32_t)1U << 7U)
#define AIC_CR_TFLUSH_MASK              ((uint32_t)1U << 8U)
#define AIC_CR_ASVTSU_MASK              ((uint32_t)1U << 9U)
#define AIC_CR_ENDSW_MASK               ((uint32_t)1U << 10U)
#define AIC_CR_M2S_MASK                 ((uint32_t)1U << 11U)
#define AIC_CR_MONOCTR_SHIFT            (12U)
#define AIC_CR_MONOCTR_MASK             ((uint32_t)0x3U << AIC_CR_MONOCTR_SHIFT)
#define AIC_CR_TDMS_MASK                ((uint32_t)1U << 14U)
#define AIC_CR_RDMS_MASK                ((uint32_t)1U << 15U)
#define AIC_CR_ISS_SHIFT                (16U)
#define AIC_CR_ISS_MASK                 ((uint32_t)0x7U << AIC_CR_ISS_SHIFT)
#define AIC_CR_OSS_SHIFT                (19U)
#define AIC_CR_OSS_MASK                 ((uint32_t)0x7U << AIC_CR_OSS_SHIFT)
#define AIC_CR_TLDMS_MASK               ((uint32_t)1U << 22U)
#define AIC_CR_ETFL_MASK                ((uint32_t)1U << 23U)
#define AIC_CR_CHANNEL_SHIFT            (24U)
#define AIC_CR_CHANNEL_MASK             ((uint32_t)0x7U << AIC_CR_CHANNEL_SHIFT)
#define AIC_CR_EXCODEC_MASK             ((uint32_t)1U << 27U)
#define AIC_CR_PACK16_MASK              ((uint32_t)1U << 28U)
#define AIC_CR_EN2OLD_MASK              ((uint32_t)1U << 29U)
#define AIC_CR_ETFLS_MASK               ((uint32_t)1U << 30U)
#define AIC_CR_ETFLOR_MASK              ((uint32_t)1U << 31U)
/** @} */

/** @name I2SCR(0x010) bit helpers
 *  @{ */
#define AIC_I2S_CR_AMSL_MASK            ((uint32_t)1U << 0U)
#define AIC_I2S_CR_SWLH_MASK            ((uint32_t)1U << 16U)
#define AIC_I2S_CR_RFIRST_MASK          ((uint32_t)1U << 17U)
#define AIC_I2S_CR_FIRSTCHN_LEFT_MASK   ((uint32_t)1U << 31U)
/** @} */

/** @name AICSR(0x014) bit helpers
 *  @{ */
#define AIC_SR_TFLS_MASK                ((uint32_t)1U << 1U)
#define AIC_SR_TFLOR_MASK               ((uint32_t)1U << 2U)
#define AIC_SR_TFS_MASK                 ((uint32_t)1U << 3U)
#define AIC_SR_RFS_MASK                 ((uint32_t)1U << 4U)
#define AIC_SR_TUR_MASK                 ((uint32_t)1U << 5U)
#define AIC_SR_ROR_MASK                 ((uint32_t)1U << 6U)
#define AIC_SR_TFL_SHIFT                (8U)
#define AIC_SR_TFL_MASK                 ((uint32_t)0x7FU << AIC_SR_TFL_SHIFT)
#define AIC_SR_TFLL_SHIFT               (15U)
#define AIC_SR_TFLL_MASK                ((uint32_t)0x3FU << AIC_SR_TFLL_SHIFT)
#define AIC_SR_RFL_SHIFT                (24U)
#define AIC_SR_RFL_MASK                 ((uint32_t)0x7FU << AIC_SR_RFL_SHIFT)
/** @} */

/** @name I2SSR(0x01C) bit helpers
 *  @{ */
#define AIC_I2S_SR_BSY_MASK             ((uint32_t)1U << 2U)
#define AIC_I2S_SR_RBSY_MASK            ((uint32_t)1U << 3U)
#define AIC_I2S_SR_TBSY_MASK            ((uint32_t)1U << 4U)
#define AIC_I2S_SR_CHBSY_MASK           ((uint32_t)1U << 5U)
/** @} */

/** @name I2SDIV(0x030) bit helpers
 *  @{ */
#define AIC_I2S_DIV_DV_SHIFT            (1U)
#define AIC_I2S_DIV_DV_MASK             ((uint32_t)0xFFU << AIC_I2S_DIV_DV_SHIFT)
#define AIC_I2S_DIV_IDV_SHIFT           (17U)
#define AIC_I2S_DIV_IDV_MASK            ((uint32_t)0xFFU << AIC_I2S_DIV_IDV_SHIFT)
/** @} */

/** @name AICDR(0x034) bit helpers
 *  @{ */
#define AIC_DR_DATA_MASK                ((uint32_t)0xFFFFFFU)
/** @} */

/** @name AICLR(0x038) bit helpers
 *  @{ */
#define AIC_LR_LOOP_DATA_MASK           ((uint32_t)0xFFFFFFU)
/** @} */

/** @name AICTFLR(0x03C) bit helpers
 *  @{ */
#define AIC_TFLR_TFLTH_MASK             ((uint32_t)0xFU)
/** @} */

#ifdef __cplusplus
}
#endif

#endif /* G32S10_AIC_REGS_H */
