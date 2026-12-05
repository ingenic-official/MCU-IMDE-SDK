/**
 * @file adc_regs.h
 * @brief G32S10 ADC base addresses, register layout, and helpers.
 */
#ifndef G32S10_ADC_REGS_H
#define G32S10_ADC_REGS_H

#include "base.h"
#include "im_reg.h"
#include "im_mmio.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief G32S10 ADC register layout.
 */
struct adc_regs {
    __IO uint32_t sr;                            /**< 0x000 ADC status register. */
    __IO uint32_t ie;                            /**< 0x004 ADC interrupt enable register. */
    uint32_t reserved_0[1];                      /**< 0x008 Reserved. */
    __IO uint32_t ir;                            /**< 0x00C ADC interrupt raw/status register. */
    uint32_t reserved_1[1];                      /**< 0x010 Reserved. */
    __IO uint32_t cr;                            /**< 0x014 ADC control register. */
    __IO uint32_t cfr;                           /**< 0x018 ADC configuration register. */
    __IO uint32_t clkr0;                         /**< 0x01C ADC clock register 0. */
    __IO uint32_t clkr1;                         /**< 0x020 ADC clock register 1. */
    __IO uint32_t clkr2;                         /**< 0x024 ADC clock register 2. */
    uint32_t reserved_2[1];                      /**< 0x028 Reserved. */
    __IO uint32_t awd_cr[16];                    /**< 0x02C-0x068 ADC watchdog control registers. */
    __IO uint32_t awd_sr;                        /**< 0x06C ADC watchdog status register. */
    __IO uint32_t awd_im;                        /**< 0x070 ADC watchdog interrupt mask register. */
    uint32_t reserved_3[1];                      /**< 0x074 Reserved. */
    __IO uint32_t awd_ir;                        /**< 0x078 ADC watchdog interrupt raw/status. */
    uint32_t reserved_4[1];                      /**< 0x07C Reserved. */
    __IO uint32_t dbg_cr;                        /**< 0x080 ADC debug control register. */
    __I  uint32_t dbg_fsm;                       /**< 0x084 ADC debug FSM register. */
    __IO uint32_t awd_fail;                      /**< 0x088 ADC watchdog fail mask register. */
    uint32_t reserved_5[29];                     /**< 0x08C-0x0FC Reserved. */

    __IO uint32_t seq0_cr;                       /**< 0x100 ADC sequence 0 control register. */
    __IO uint32_t seq0_cnr0;                     /**< 0x104 ADC sequence 0 channel register. */
    __IO uint32_t seq0_dcr;                      /**< 0x108 ADC sequence 0 data control register. */
    __I  uint32_t seq0_dr[2];                    /**< 0x10C-0x110 ADC sequence 0 CPU data registers. */
    uint32_t reserved_6[59];                     /**< 0x114-0x1FC Reserved. */

    __IO uint32_t seq1_cr;                       /**< 0x200 ADC sequence 1 control register. */
    __IO uint32_t seq1_cnr0;                     /**< 0x204 ADC sequence 1 channel register 0. */
    __IO uint32_t seq1_cnr1;                     /**< 0x208 ADC sequence 1 channel register 1. */
    __IO uint32_t seq1_dcr;                      /**< 0x20C ADC sequence 1 data control register. */
    __I  uint32_t seq1_fifo;                     /**< 0x210 ADC sequence 1 DMA data register. */
    __IO uint32_t seq1_dly[8];                   /**< 0x214-0x230 ADC sequence 1 delay registers. */
    __IO uint32_t seq1_cont_cr[8];               /**< 0x234-0x250 ADC sequence 1 continuous group control. */
    __IO uint32_t seq1_rcnt;                     /**< 0x254 ADC sequence 1 read counter register. */
    __I  uint32_t seq1_dma_rcnt;                 /**< 0x258 ADC sequence 1 DMA read counter. */
    __I  uint32_t seq1_dr[4];                    /**< 0x25C-0x268 ADC sequence 1 CPU data registers. */
    uint32_t reserved_7[37];                     /**< 0x26C-0x2FC Reserved. */

    __IO uint32_t seq2_cr;                       /**< 0x300 ADC sequence 2 control register. */
    __IO uint32_t seq2_cnr0;                     /**< 0x304 ADC sequence 2 channel register. */
    uint32_t reserved_8[1];                      /**< 0x308 Reserved. */
    __IO uint32_t seq2_dcr;                      /**< 0x30C ADC sequence 2 data control register. */
    __I  uint32_t seq2_fifo;                     /**< 0x310 ADC sequence 2 DMA data register. */
    __IO uint32_t seq2_dly[2];                   /**< 0x314-0x318 ADC sequence 2 delay registers. */
    uint32_t reserved_9[14];                     /**< 0x31C-0x350 Reserved. */
    __IO uint32_t seq2_rcnt;                     /**< 0x354 ADC sequence 2 read counter register. */
    __I  uint32_t seq2_dma_rcnt;                 /**< 0x358 ADC sequence 2 DMA read counter. */
    __I  uint32_t seq2_dr[4];                    /**< 0x35C-0x368 ADC sequence 2 CPU data registers. */
};

/** @brief ADC register block type. */
typedef struct adc_regs adc_regs_t;

/** @name ADC instances
 *  @{
 */
#define ADC0         ((adc_regs_t *)(uintptr_t)SADC0_IOBASE)
#define ADC1         ((adc_regs_t *)(uintptr_t)SADC1_IOBASE)
/** @} */

/** @brief Number of ADC input channels exposed by the ADC register model. */
#define ADC_CHANNEL_COUNT                 (8U)
/** @brief Maximum ADC channel index accepted by the ADC register model. */
#define ADC_CHANNEL_MAX                   (ADC_CHANNEL_COUNT - 1U)
/** @brief Maximum number of channels sampled by ADC SEQ0. */
#define ADC_SEQ0_MAX_LENGTH               (4U)
/** @brief Maximum number of channels sampled by ADC SEQ1. */
#define ADC_SEQ1_MAX_LENGTH               (8U)
/** @brief Maximum number of channels sampled by ADC SEQ2. */
#define ADC_SEQ2_MAX_LENGTH               (8U)
/** @brief Maximum channel entries accepted by any ADC sequence. */
#define ADC_MAX_SEQUENCE_LENGTH           ADC_SEQ1_MAX_LENGTH
/** @brief Maximum continuous-group entries supported by ADC SEQ1. */
#define ADC_MAX_GROUP_COUNT               (8U)
/** @brief Maximum 12-bit ADC threshold or sample value. */
#define ADC_THRESHOLD_MAX                 (0x0FFFU)
/** @brief Maximum ADC conversion clock divider field value. */
#define ADC_CLK_DIV_MAX                   (0xFFU)
/** @brief Maximum ADC delay clock divider field value. */
#define ADC_DELAY_CLK_DIV_MAX             (0x00FFFFFFUL)
/** @brief Maximum ADC SOC extra-cycle field value. */
#define ADC_SOC_EXTRA_CYCLE_MAX           (0xFFU)
/** @brief ADC SOC extra-cycle field value for 0 extra cycles. */
#define ADC_SOC_EXTRA_CYCLE_0             (0x00U)
/** @brief ADC SOC extra-cycle field value for 5 extra cycles. */
#define ADC_SOC_EXTRA_CYCLE_5             (0x05U)
/** @brief ADC SOC extra-cycle field value for 10 extra cycles. */
#define ADC_SOC_EXTRA_CYCLE_10            (0x0AU)
/** @brief ADC SOC extra-cycle field value for 15 extra cycles. */
#define ADC_SOC_EXTRA_CYCLE_15            (0x0EU)
/** @brief ADC SOC extra-cycle field value for 30 extra cycles. */
#define ADC_SOC_EXTRA_CYCLE_30            (0x1EU)
/** @brief ADC SOC extra-cycle field value for 45 extra cycles. */
#define ADC_SOC_EXTRA_CYCLE_45            (0x2DU)
/** @brief ADC SOC extra-cycle field value for 60 extra cycles. */
#define ADC_SOC_EXTRA_CYCLE_60            (0x3CU)
/** @brief ADC SOC extra-cycle field value for 210 extra cycles. */
#define ADC_SOC_EXTRA_CYCLE_210           (0xD2U)
/** @brief Bitmask selecting all ADC sequences. */
#define ADC_SEQ_MASK_ALL                  (0x7U)
/** @brief ADC sequence FSM busy-state field mask. */
#define ADC_SEQ_BUSY_STATE_MASK           (0xFU)
/** @brief CPU data storage rank mask for ADC SEQ0. */
#define ADC_SEQ0_STORAGE_MASK             (0x0FU)
/** @brief CPU data storage rank mask for ADC SEQ1 and SEQ2. */
#define ADC_SEQ_STORAGE_MASK              (0xFFU)
/** @brief Maximum ADC SEQ1 per-rank delay and group interval field value. */
#define ADC_SEQ1_DELAY_MAX                (0xFFFFU)
/** @brief Maximum ADC SEQ2 per-rank delay field value. */
#define ADC_SEQ2_DELAY_MAX                (0xFFU)
/** @brief Maximum ADC SEQ1/SEQ2 DMA read-counter field value. */
#define ADC_RCNT_MAX_VALUE                (0xFFFFU)
/** @brief Build a decoded analog-watchdog channel flag. */
#define ADC_AWD_CHANNEL_FLAG(channel)     (1UL << (channel))
/** @brief Bitmask selecting all decoded analog-watchdog channel flags. */
#define ADC_AWD_CHANNEL_FLAG_ALL          (0xFFUL)
/** @brief Bitmask selecting all supported raw analog-watchdog interrupt flags. */
#define ADC_AWD_FLAG_MASK                 (ADC_AWD_CHANNEL_FLAG_ALL | (ADC_AWD_CHANNEL_FLAG_ALL << 16U))
/** @brief Analog-watchdog low-threshold detect selector. */
#define ADC_AWD_DETECT_LOW                (1UL << 0U)
/** @brief Analog-watchdog high-threshold detect selector. */
#define ADC_AWD_DETECT_HIGH               (1UL << 16U)
/** @brief Analog-watchdog low and high threshold detect selector. */
#define ADC_AWD_DETECT_BOTH               (ADC_AWD_DETECT_LOW | ADC_AWD_DETECT_HIGH)

/**
 * @brief ADC full-bit mask used when an LL API needs to operate all bits in a register.
 * @note Use this with interrupt/status clear or disable APIs instead of literal 0xFFFFFFFF.
 */
#define ADC_MASK_ALL                     (0xFFFFFFFFUL)

/**
 * @brief ADC seq identifiers used to select SEQ0/SEQ1/SEQ2 registers.
 * @note These values are used by seq APIs to operate ADC_CR, ADC_CFR,
 *       ADC_SR, and the ADC_SEQn_* register groups.
 */
#define ADC_SEQ_0                         (0U)
#define ADC_SEQ_1                         (1U)
#define ADC_SEQ_2                         (2U)

/**
 * @brief ADC trigger source encodings for ADC_SEQ1_CR and ADC_SEQ2_CR.
 * @note These values are written to the EXTSEL field by trigger configuration APIs.
 */
#define ADC_TRIGGER_SOFTWARE                   (0U)
#define ADC_TRIGGER_TCU                        (1U)
#define ADC_TRIGGER_PWM0                       (2U)
#define ADC_TRIGGER_PWM1                       (3U)

/**
 * @brief Data-ready trigger encodings for ADC_SEQn_DCR registers.
 * @note SEQ0 uses end/custom mode, while SEQ1/SEQ2 also use FIFO and group modes.
 */
#define ADC_DRT_SEQ_END                        (0U)
#define ADC_DRT_GROUP_END                      (1U)
#define ADC_DRT_FIFO_GE_1                      (2U)
#define ADC_DRT_FIFO_GE_4                      (3U)
#define ADC_DRT_FIFO_GE_8                      (4U)
#define ADC_DRT_FIFO_GE_16                     (5U)
#define ADC_DRT_CUSTOM                         (7U)

/**
 * @brief Packed ADC conversion data masks used for ADC_SEQn_FIFO and ADC_SEQn_DRx values.
 * @note Bits 11:0 carry the sample value and bits 15:12 carry the channel number.
 */
#define ADC_DATA_VALUE_MASK                    (0x0FFFU)
#define ADC_DATA_CHANNEL_SHIFT                 (12U)
#define ADC_DATA_CHANNEL_MASK                  (0xF000U)
#define ADC_DATA_VALUE(data)                   ((uint32_t)(data) & ADC_DATA_VALUE_MASK)
#define ADC_DATA_CHANNEL(data)                 (((uint32_t)(data) & ADC_DATA_CHANNEL_MASK) >> ADC_DATA_CHANNEL_SHIFT)

/**
 * @brief ADC_SR status flag masks.
 * @note These masks are used with ll_adc_status_get() and ll_adc_status_clear().
 */
#define ADC_SR_AWD                             (1UL << 31U)
#define ADC_SR_PHY_EOC_ERR                     (1UL << 30U)
#define ADC_SR_SEQ2_DATA_OVR                   (1UL << 23U)
#define ADC_SR_SEQ2_DMA_FIN                    (1UL << 22U)
#define ADC_SR_SEQ2_DR                         (1UL << 21U)
#define ADC_SR_SEQ2_EVT_OVR                    (1UL << 20U)
#define ADC_SR_SEQ1_DATA_OVR                   (1UL << 15U)
#define ADC_SR_SEQ1_DMA_FIN                    (1UL << 14U)
#define ADC_SR_SEQ1_DR                         (1UL << 13U)
#define ADC_SR_SEQ1_EVT_OVR                    (1UL << 12U)
#define ADC_SR_SEQ0_DR                         (1UL << 5U)
#define ADC_SR_SEQ0_EVT_OVR                    (1UL << 4U)

/**
 * @brief ADC_IE interrupt enable masks.
 * @note These masks are used with ll_adc_interrupt_enable() and ll_adc_interrupt_disable().
 */
#define ADC_IE_PHY_EOC_ERR                     (1UL << 30U)
#define ADC_IE_SEQ2_DATA_OVR                   (1UL << 21U)
#define ADC_IE_SEQ2_DMA_FIN                    (1UL << 20U)
#define ADC_IE_SEQ2_DR                         (1UL << 19U)
#define ADC_IE_SEQ2_EVT_OVR                    (1UL << 18U)
#define ADC_IE_SEQ2_EOQ                        (1UL << 17U)
#define ADC_IE_SEQ2_SOQ                        (1UL << 16U)
#define ADC_IE_SEQ1_CONT_EOG                   (1UL << 15U)
#define ADC_IE_SEQ1_CONT_SOG                   (1UL << 14U)
#define ADC_IE_SEQ1_DATA_OVR                   (1UL << 13U)
#define ADC_IE_SEQ1_DMA_FIN                    (1UL << 12U)
#define ADC_IE_SEQ1_DR                         (1UL << 11U)
#define ADC_IE_SEQ1_EVT_OVR                    (1UL << 10U)
#define ADC_IE_SEQ1_EOQ                        (1UL << 9U)
#define ADC_IE_SEQ1_SOQ                        (1UL << 8U)
#define ADC_IE_SEQ0_DR                         (1UL << 3U)
#define ADC_IE_SEQ0_EVT_OVR                    (1UL << 2U)
#define ADC_IE_SEQ0_EOQ                        (1UL << 1U)
#define ADC_IE_SEQ0_SOQ                        (1UL << 0U)

/**
 * @brief ADC_IR interrupt status flag masks.
 * @note These masks are used with ll_adc_interrupt_status_get() and ll_adc_interrupt_status_clear().
 */
#define ADC_IR_AWD                             (1UL << 31U)
#define ADC_IR_PHY_EOC_ERR                     (1UL << 30U)
#define ADC_IR_SEQ2_DATA_OVR                   (1UL << 21U)
#define ADC_IR_SEQ2_DMA_FIN                    (1UL << 20U)
#define ADC_IR_SEQ2_DR                         (1UL << 19U)
#define ADC_IR_SEQ2_EVT_OVR                    (1UL << 18U)
#define ADC_IR_SEQ2_EOQ                        (1UL << 17U)
#define ADC_IR_SEQ2_SOQ                        (1UL << 16U)
#define ADC_IR_SEQ1_CONT_EOG                   (1UL << 15U)
#define ADC_IR_SEQ1_CONT_SOG                   (1UL << 14U)
#define ADC_IR_SEQ1_DATA_OVR                   (1UL << 13U)
#define ADC_IR_SEQ1_DMA_FIN                    (1UL << 12U)
#define ADC_IR_SEQ1_DR                         (1UL << 11U)
#define ADC_IR_SEQ1_EVT_OVR                    (1UL << 10U)
#define ADC_IR_SEQ1_EOQ                        (1UL << 9U)
#define ADC_IR_SEQ1_SOQ                        (1UL << 8U)
#define ADC_IR_SEQ0_DR                         (1UL << 3U)
#define ADC_IR_SEQ0_EVT_OVR                    (1UL << 2U)
#define ADC_IR_SEQ0_EOQ                        (1UL << 1U)
#define ADC_IR_SEQ0_SOQ                        (1UL << 0U)

/**
 * @brief ADC_AWD_SR, ADC_AWD_IM, ADC_AWD_IR, and ADC_AWD_FAIL channel flag helpers.
 * @note Low-threshold flags occupy bits 7:0 and high-threshold flags occupy bits 23:16. Channel must be 0 through 7.
 */
#define ADC_AWD_LOW_FLAG(channel)              (1UL << (channel))
#define ADC_AWD_HIGH_FLAG(channel)             (1UL << (16U + (channel)))

/**
 * @brief ADC_CFR PHY, conflict, and SOC extra-cycle field definitions.
 * @note These macros operate the ADC_CFR register fields used by PHY and global control APIs.
 */
#define ADC_CFR_PHY_SEL_EOC_BIT                (27U)
#define ADC_CFR_PHY_SEL_EN_BIT                 (26U)
#define ADC_CFR_PHY_RESET_BIT                  (25U)
#define ADC_CFR_PHY_PD_BIT                     (24U)
#define ADC_CFR_BREAK_MD_BIT                   (16U)
#define ADC_CFR_SOC_EXT_CYCLE_SHIFT            (6U)
#define ADC_CFR_SOC_EXT_CYCLE_MASK             (0xFFU << ADC_CFR_SOC_EXT_CYCLE_SHIFT)

/**
 * @brief ADC_CLKR0, ADC_CLKR1, and ADC_CLKR2 clk div field definitions.
 * @note These macros operate ADC conversion, SEQ1 continuous, and SEQ1/SEQ2 delay clk fields.
 */
#define ADC_CLKR0_ADCCLK_DIV_SHIFT             (24U)
#define ADC_CLKR0_ADCCLK_DIV_MASK              (0xFFUL << ADC_CLKR0_ADCCLK_DIV_SHIFT)
#define ADC_CLKR0_SEQ1_CONTCLK_DIV_MASK        (0x00FFFFFFUL)
#define ADC_CLKR1_SEQ1_DLYCLK_DIV_MASK         (0x00FFFFFFUL)
#define ADC_CLKR2_SEQ2_DLYCLK_DIV_MASK         (0x00FFFFFFUL)

/**
 * @brief ADC_AWD_CRn threshold field definitions.
 * @note These macros operate per-channel low/high threshold values and enable bits.
 */
#define ADC_AWD_CR_LTR_MASK                    (0x0FFFU)
#define ADC_AWD_CR_LTR_EN                      (1UL << 15U)
#define ADC_AWD_CR_HTR_SHIFT                   (16U)
#define ADC_AWD_CR_HTR_MASK                    (0x0FFFUL << ADC_AWD_CR_HTR_SHIFT)
#define ADC_AWD_CR_HTR_EN                      (1UL << 31U)

/**
 * @brief ADC_SEQ0_CR and ADC_SEQ0_DCR field definitions.
 * @note These macros operate SEQ0 length, channel-number storage, data-ready mode, and count fields.
 */
#define ADC_SEQ0_CR_LEN_SHIFT                  (12U)
#define ADC_SEQ0_CR_LEN_MASK                   (0x3UL << ADC_SEQ0_CR_LEN_SHIFT)
#define ADC_SEQ0_CR_CH_NUM_EN                  (1UL << 0U)
#define ADC_SEQ0_DCR_DRT_CUS_SHIFT             (16U)
#define ADC_SEQ0_DCR_DRT_CUS_MASK              (0xFUL << ADC_SEQ0_DCR_DRT_CUS_SHIFT)
#define ADC_SEQ0_DCR_DRT                       (1UL << 13U)
#define ADC_SEQ0_DCR_CNT_MASK                  (0x7U)

/**
 * @brief ADC_SEQ1_CR, ADC_SEQ1_DCR, and ADC_SEQ1_CONT_CRn field definitions.
 * @note These macros operate SEQ1 storage, length, trigger, continuous mode, DMA, FIFO, and group fields. Ranks 8 through 15 are intentionally hidden by the LL API.
 */
#define ADC_SEQ1_CR_STORAGE_SHIFT              (16U)
#define ADC_SEQ1_CR_STORAGE_MASK               (0xFFUL << ADC_SEQ1_CR_STORAGE_SHIFT)
#define ADC_SEQ1_CR_LEN_SHIFT                  (12U)
#define ADC_SEQ1_CR_LEN_MASK                   (0x7UL << ADC_SEQ1_CR_LEN_SHIFT)
#define ADC_SEQ1_CR_EXTSEL_SHIFT               (5U)
#define ADC_SEQ1_CR_EXTSEL_MASK                (0x3UL << ADC_SEQ1_CR_EXTSEL_SHIFT)
#define ADC_SEQ1_CR_CONT_GLEN_SHIFT            (2U)
#define ADC_SEQ1_CR_CONT_GLEN_MASK             (0x7UL << ADC_SEQ1_CR_CONT_GLEN_SHIFT)
#define ADC_SEQ1_CR_CONT_EN                    (1UL << 1U)
#define ADC_SEQ1_CR_CH_NUM_EN                  (1UL << 0U)
#define ADC_SEQ1_DCR_DRT_CUS_SHIFT             (16U)
#define ADC_SEQ1_DCR_DRT_CUS_MASK              (0xFFUL << ADC_SEQ1_DCR_DRT_CUS_SHIFT)
#define ADC_SEQ1_DCR_DRT_SHIFT                 (13U)
#define ADC_SEQ1_DCR_DRT_MASK                  (0x7UL << ADC_SEQ1_DCR_DRT_SHIFT)
#define ADC_SEQ1_DCR_DMA_MD                    (1UL << 8U)
#define ADC_SEQ1_DCR_FIFO_CNT_MASK             (0x3FU)
#define ADC_SEQ1_CONT_CR_CNT_SHIFT             (16U)
#define ADC_SEQ1_CONT_CR_CNT_MASK              (0xFFFFUL << ADC_SEQ1_CONT_CR_CNT_SHIFT)
#define ADC_SEQ1_CONT_CR_LEN_MASK              (0x7U)

/**
 * @brief ADC_SEQ2_CR and ADC_SEQ2_DCR field definitions.
 * @note These macros operate SEQ2 storage, length, trigger, DMA, FIFO, and data-ready fields.
 */
#define ADC_SEQ2_CR_STORAGE_SHIFT              (16U)
#define ADC_SEQ2_CR_STORAGE_MASK               (0xFFUL << ADC_SEQ2_CR_STORAGE_SHIFT)
#define ADC_SEQ2_CR_LEN_SHIFT                  (12U)
#define ADC_SEQ2_CR_LEN_MASK                   (0x7UL << ADC_SEQ2_CR_LEN_SHIFT)
#define ADC_SEQ2_CR_EXTSEL_SHIFT               (5U)
#define ADC_SEQ2_CR_EXTSEL_MASK                (0x3UL << ADC_SEQ2_CR_EXTSEL_SHIFT)
#define ADC_SEQ2_CR_CH_NUM_EN                  (1UL << 0U)
#define ADC_SEQ2_DCR_DRT_CUS_SHIFT             (16U)
#define ADC_SEQ2_DCR_DRT_CUS_MASK              (0xFFUL << ADC_SEQ2_DCR_DRT_CUS_SHIFT)
#define ADC_SEQ2_DCR_DRT_SHIFT                 (13U)
#define ADC_SEQ2_DCR_DRT_MASK                  (0x7UL << ADC_SEQ2_DCR_DRT_SHIFT)
#define ADC_SEQ2_DCR_DMA_MD                    (1UL << 8U)
#define ADC_SEQ2_DCR_FIFO_CNT_MASK             (0x1FU)

/**
 * @brief ADC_SEQ1_RCNT and ADC_SEQ2_RCNT field definitions.
 * @note These macros operate read-counter MAX and CNT fields used by FIFO/DMA reads.
 */
#define ADC_RCNT_MAX_SHIFT                     (16U)
#define ADC_RCNT_MAX_MASK                      (0xFFFFUL << ADC_RCNT_MAX_SHIFT)
#define ADC_RCNT_CNT_MASK                      (0xFFFFU)

#define ADC_REG_ADDR(adcx, member)                ((uintptr_t)&((adcx)->member))

#define ADC_FIELD_VALUE(mask, shift, value)       (((uint32_t)(value) << (uint32_t)(shift)) & (uint32_t)(mask))

#define ADC_WRITE_FIELD(adcx, member, mask, shift, value) \
    im_mmio_update_bits_32(ADC_REG_ADDR((adcx), member), \
                           (uint32_t)(mask), \
                           ADC_FIELD_VALUE((mask), (shift), (value)))

#define ADC_CNT_TO_LEN(count)                     ((uint32_t)(count) - 1U)

#define ADC_SEQ_START_MASK(seq)                   (1UL << (8U + (uint32_t)(seq)))

#define ADC_SEQ_START_MASK_ALL \
    (ADC_SEQ_START_MASK(ADC_SEQ_0) | \
     ADC_SEQ_START_MASK(ADC_SEQ_1) | \
     ADC_SEQ_START_MASK(ADC_SEQ_2))

#define ADC_SEQ_RESET_MASK(seq)                   (1UL << (uint32_t)(seq))

#define ADC_SEQ_PRI_SHIFT(seq)                    ((uint32_t)(seq) * 2U)

#define ADC_SEQ_FSM_SHIFT(seq)                    ((uint32_t)(seq) * 8U)


#ifdef __cplusplus
}
#endif

#endif /* G32S10_ADC_REGS_H */
