/**
 * @file pwm_regs.h
 * @brief G32S10 PWM base address, register layout, and helpers.
 */
#ifndef G32S10_PWM_REGS_H
#define G32S10_PWM_REGS_H

#include "base.h"
#include "im_reg.h"
#include "im_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief G32S10 PWM register layout.
 * @note Hardware provides 8 PWM groups and 16 P/N output channels.
 *       Group-level configuration controls counter, update, and enable domains.
 */
struct pwm_regs {
    __IO uint32_t ccfg0;              /**< 0x000 PWM group 0-7 clock divider configuration. */
    uint32_t reserved_0[1];           /**< 0x004 Reserved. */
    __IO uint32_t clken;              /**< 0x008 PWM_CLKEN clock enable register. */
    __O  uint32_t clk_update;         /**< 0x00C PWM_CLK_UPDATE clock enable update trigger. */
    __I  uint32_t clk_busy;           /**< 0x010 PWM_CLK_BUSY clock enable update busy status. */
    __IO uint32_t cnt_en;             /**< 0x014 PWM counter enable register. */
    __IO uint32_t evt_en;             /**< 0x018 ADC event counter enable register. */
    __O  uint32_t update_param;       /**< 0x01C PWM_UPDATE_PARAM parameter/event update trigger. */
    __I  uint32_t param_busy;         /**< 0x020 PWM_BUSY_PARAM update busy status. */
    __IO uint32_t wmode;              /**< 0x024 Waveform mode configuration. */
    __IO uint32_t init_level;         /**< 0x028 Initial output level configuration. */
    __IO uint32_t idle_level;         /**< 0x02C Idle output level configuration. */
    __IO uint32_t oscr;               /**< 0x030 Output software control register. */
    uint32_t reserved_1[3];           /**< 0x034-0x03C Reserved. */
    __IO uint32_t wth[8];             /**< 0x040-0x05C PWM wave threshold registers. */
    uint32_t reserved_2[8];           /**< 0x060-0x07C Reserved. */
    __IO uint32_t wpnth[8];           /**< 0x080-0x09C P/N threshold registers. */
    uint32_t reserved_3[8];           /**< 0x0A0-0x0BC Reserved. */
    __IO uint32_t wpndth[8];          /**< 0x0C0-0x0DC P/N dead-time threshold registers. */
    uint32_t reserved_4[8];           /**< 0x0E0-0x0FC Reserved. */
    __IO uint32_t tth[8];             /**< 0x100-0x11C ADC trigger threshold registers. */
    uint32_t reserved_5[8];           /**< 0x120-0x13C Reserved. */
    __IO uint32_t adc_sel_ch;         /**< 0x140 ADC trigger PWM group selection. */
    __IO uint32_t adc_debug;          /**< 0x144 ADC trigger debug IO route and hold count. */
    __I  uint32_t work_st;            /**< 0x148 PWM work status. */
    __IO uint32_t adc_trig_st;        /**< 0x14C ADC trigger interrupt status. */
    __IO uint32_t adc_st_mask;        /**< 0x150 ADC trigger interrupt mask. */
    __IO uint32_t global;             /**< 0x154 Global control register. */
    __IO uint32_t global_int_status;  /**< 0x158 Global interrupt status. */
    __IO uint32_t global_int_mask;    /**< 0x15C Global interrupt mask. */
    uint32_t reserved_6[40];          /**< 0x160-0x1FC Reserved. */
    __IO uint32_t fen;                /**< 0x200 Fail signal enable register. */
    __IO uint32_t fsel;               /**< 0x204 Fail source selection register. */
    __IO uint32_t fval;               /**< 0x208 Fail valid level register. */
    __IO uint32_t fdefault;           /**< 0x20C Fail default output register. */
    uint32_t reserved_7[12];          /**< 0x210-0x23C Reserved. */
    __IO uint32_t fcdiv[8];           /**< 0x240-0x25C Fail IO filter divider registers. */
    uint32_t reserved_8[16];          /**< 0x260-0x29C Reserved. */
    __IO uint32_t fst;                /**< 0x2A0 Fail status register. */
    __IO uint32_t fst_mask;           /**< 0x2A4 Fail interrupt mask register. */
    uint32_t reserved_9[22];          /**< 0x2A8-0x2FC Reserved. */
    __I  uint32_t cnt[8];             /**< 0x300-0x31C Current PWM counters. */
    uint32_t reserved_10[8];          /**< 0x320-0x33C Reserved. */
    __IO uint32_t update_int_status;  /**< 0x340 Update interrupt status. */
    __IO uint32_t update_int_mask;    /**< 0x344 Update interrupt mask. */
    uint32_t reserved_11[2];          /**< 0x348-0x34C Reserved. */
    __IO uint32_t irq_cnt[8];         /**< 0x350-0x36C Update interrupt period counters. */
    uint32_t reserved_12[36];         /**< 0x370-0x3FC Reserved. */
    __IO uint32_t soft_reset;         /**< 0x400 Software reset trigger register. */
    __IO uint32_t soft_reset_st;      /**< 0x404 Software reset status register. */
};

/** @brief PWM register block type. */
typedef struct pwm_regs pwm_regs_t;

/** @name PWM controller
 *  @{
 */
#define PWM  ((pwm_regs_t *)(uintptr_t)PWM_IOBASE) /**< PWM registers. */
/** @} */

/* ==========================================================================
 * PWM_CCFG0 register (0x000)
 * ========================================================================== */
#define PWM_CCFG_DIV_SHIFT(group)              ((uint32_t)(group) * 4U)
#define PWM_CCFG_DIV_MASK(group)               (0xFUL << PWM_CCFG_DIV_SHIFT(group))

/* ==========================================================================
 * PWM_CLKEN register (0x008)
 * ========================================================================== */
#define PWM_CLKEN_EN_MASK_ALL                  (0xFFUL)

/* ==========================================================================
 * PWM_CLK_UPDATE register (0x00C)
 * ========================================================================== */
#define PWM_CLK_UPDATE_SHIFT                   0U
#define PWM_CLK_UPDATE_MASK                    (0x1UL << PWM_CLK_UPDATE_SHIFT)

/* ==========================================================================
 * PWM_CLK_BUSY register (0x010)
 * ========================================================================== */
#define PWM_CLK_BUSY_MASK_ALL                  (0xFFUL)

/* ==========================================================================
 * PWM_CNTEN register (0x014)
 * ========================================================================== */
#define PWM_CNTEN_EN_MASK_ALL                  (0xFFUL)

/* ==========================================================================
 * PWM_EVTEN register (0x018)
 * ========================================================================== */
#define PWM_EVTEN_EN_MASK_ALL                  (0xFFUL)

/* ==========================================================================
 * PWM_UPDATE_PARAM register (0x01C)
 * ========================================================================== */
#define PWM_UPDATE_PARAM_PWM_MASK_ALL          (0xFFUL)
#define PWM_UPDATE_PARAM_EVT_SHIFT             16U
#define PWM_UPDATE_PARAM_EVT_MASK_ALL          (0x00FF0000UL)

/* ==========================================================================
 * PWM_BUSY_PARAM register (0x020)
 * ========================================================================== */
#define PWM_BUSY_PARAM_PWM_MASK_ALL            (0xFFUL)
#define PWM_BUSY_PARAM_EVT_SHIFT               16U
#define PWM_BUSY_PARAM_EVT_MASK_ALL            (0x00FF0000UL)

/* ==========================================================================
 * PWM_WMODE register (0x024)
 * ========================================================================== */
#define PWM_WMODE_SHIFT(group)                 ((uint32_t)(group) * 2U)
#define PWM_WMODE_MASK(group)                  (0x3UL << PWM_WMODE_SHIFT(group))

/* ==========================================================================
 * INIT_LEVEL register (0x028)
 * ========================================================================== */
#define PWM_INIT_LEVEL_GROUP_SHIFT(group)      ((uint32_t)(group) * 2U)
#define PWM_INIT_LEVEL_GROUP_MASK(group)       (0x3UL << PWM_INIT_LEVEL_GROUP_SHIFT(group))
#define PWM_INIT_LEVEL_P_SHIFT(group)          PWM_INIT_LEVEL_GROUP_SHIFT(group)
#define PWM_INIT_LEVEL_P_MASK(group)           (1UL << PWM_INIT_LEVEL_P_SHIFT(group))
#define PWM_INIT_LEVEL_N_SHIFT(group)          (PWM_INIT_LEVEL_P_SHIFT(group) + 1U)
#define PWM_INIT_LEVEL_N_MASK(group)           (1UL << PWM_INIT_LEVEL_N_SHIFT(group))

/* ==========================================================================
 * IDLE_LEVEL register (0x02C)
 * ========================================================================== */
#define PWM_IDLE_LEVEL_GROUP_SHIFT(group)      ((uint32_t)(group) * 2U)
#define PWM_IDLE_LEVEL_GROUP_MASK(group)       (0x3UL << PWM_IDLE_LEVEL_GROUP_SHIFT(group))
#define PWM_IDLE_LEVEL_P_SHIFT(group)          PWM_IDLE_LEVEL_GROUP_SHIFT(group)
#define PWM_IDLE_LEVEL_P_MASK(group)           (1UL << PWM_IDLE_LEVEL_P_SHIFT(group))
#define PWM_IDLE_LEVEL_N_SHIFT(group)          (PWM_IDLE_LEVEL_P_SHIFT(group) + 1U)
#define PWM_IDLE_LEVEL_N_MASK(group)           (1UL << PWM_IDLE_LEVEL_N_SHIFT(group))

/* ==========================================================================
 * PWM_OSCR register (0x030)
 * ========================================================================== */
#define PWM_OSCR_P_SHIFT(group)                ((uint32_t)(group) * 4U)
#define PWM_OSCR_P_MASK(group)                 (0x3UL << PWM_OSCR_P_SHIFT(group))
#define PWM_OSCR_N_SHIFT(group)                (((uint32_t)(group) * 4U) + 2U)
#define PWM_OSCR_N_MASK(group)                 (0x3UL << PWM_OSCR_N_SHIFT(group))

/* ==========================================================================
 * PWM_nWTH registers (0x040-0x05C)
 * ========================================================================== */
#define PWM_WTH_SHIFT                          0U
#define PWM_WTH_MASK                           (0xFFFFUL << PWM_WTH_SHIFT)

/* ==========================================================================
 * PWM_nWPNTH registers (0x080-0x09C)
 * ========================================================================== */
#define PWM_WPNTH_P_SHIFT                      0U
#define PWM_WPNTH_P_MASK                       (0xFFFFUL << PWM_WPNTH_P_SHIFT)
#define PWM_WPNTH_N_SHIFT                      16U
#define PWM_WPNTH_N_MASK                       (0xFFFFUL << PWM_WPNTH_N_SHIFT)

/* ==========================================================================
 * PWM_nWPNDTH registers (0x0C0-0x0DC)
 * ========================================================================== */
#define PWM_WPNDTH_P_SHIFT                     0U
#define PWM_WPNDTH_P_MASK                      (0xFFFFUL << PWM_WPNDTH_P_SHIFT)
#define PWM_WPNDTH_N_SHIFT                     16U
#define PWM_WPNDTH_N_MASK                      (0xFFFFUL << PWM_WPNDTH_N_SHIFT)

/* ==========================================================================
 * PWM_TTH registers (0x100-0x11C)
 * ========================================================================== */
#define PWM_TTH0_SHIFT                         0U
#define PWM_TTH0_MASK                          (0xFFFFUL << PWM_TTH0_SHIFT)
#define PWM_TTH1_SHIFT                         16U
#define PWM_TTH1_MASK                          (0xFFFFUL << PWM_TTH1_SHIFT)

/* ==========================================================================
 * ADC_SEL_CH register (0x140)
 * ========================================================================== */
#define PWM_ADC_SEL_CH_SHIFT(adc_trigger)      ((uint32_t)(adc_trigger) * 4U)
#define PWM_ADC_SEL_CH_MASK(adc_trigger)       (0xFUL << PWM_ADC_SEL_CH_SHIFT(adc_trigger))

/* ==========================================================================
 * ADC_DEBUG register (0x144)
 * ========================================================================== */
#define PWM_ADC_DEBUG_IO_SHIFT(adc_trigger)    ((uint32_t)(adc_trigger) * 2U)
#define PWM_ADC_DEBUG_IO_MASK(adc_trigger)     (0x3UL << PWM_ADC_DEBUG_IO_SHIFT(adc_trigger))
#define PWM_ADC_DEBUG_HOLD_COUNT_SHIFT         16U
#define PWM_ADC_DEBUG_HOLD_COUNT_MASK          (0xFFFFUL << PWM_ADC_DEBUG_HOLD_COUNT_SHIFT)

/* ==========================================================================
 * WORK_ST register (0x148)
 * ========================================================================== */
#define PWM_WORK_ST_MASK_ALL                   (0xFFUL)

/* ==========================================================================
 * ADC_TRIG_ST register (0x14C)
 * ========================================================================== */
#define PWM_ADC_TRIG_ST_MASK_ALL               (0xFFUL)

/* ==========================================================================
 * ADCST_MASK register (0x150)
 * ========================================================================== */
#define PWM_ADCST_MASK_MASK_ALL                (0xFFUL)

/* ==========================================================================
 * PWM_GLOBAL register (0x154)
 * ========================================================================== */
#define PWM_GLOBAL_MASK_ALL                    (0xFFUL)

/* ==========================================================================
 * GLOBAL_INT register (0x158)
 * ========================================================================== */
#define PWM_GLOBAL_INT_MASK_ALL                (0xFFUL)

/* ==========================================================================
 * GLOBAL_MASK register (0x15C)
 * ========================================================================== */
#define PWM_GLOBAL_MASK_MASK_ALL               (0xFFUL)

/* ==========================================================================
 * PWM_FEN register (0x200)
 * ========================================================================== */
#define PWM_FEN_SHIFT(group)                   ((uint32_t)(group) * 2U)
#define PWM_FEN_MASK(group)                    (0x3UL << PWM_FEN_SHIFT(group))

/* ==========================================================================
 * PWM_FSEL register (0x204)
 * ========================================================================== */
#define PWM_FSEL_SHIFT(group)                  ((uint32_t)(group) * 2U)
#define PWM_FSEL_MASK(group)                   (0x3UL << PWM_FSEL_SHIFT(group))

/* ==========================================================================
 * PWM_FVAL register (0x208)
 * ========================================================================== */
#define PWM_FVAL_SHIFT(group)                  ((uint32_t)(group))
#define PWM_FVAL_MASK(group)                   (1UL << PWM_FVAL_SHIFT(group))

/* ==========================================================================
 * PWM_FDEFAULT register (0x20C)
 * ========================================================================== */
#define PWM_FDEFAULT_P_SHIFT(group)            ((uint32_t)(group) * 2U)
#define PWM_FDEFAULT_P_MASK(group)             (1UL << PWM_FDEFAULT_P_SHIFT(group))
#define PWM_FDEFAULT_N_SHIFT(group)            (((uint32_t)(group) * 2U) + 1U)
#define PWM_FDEFAULT_N_MASK(group)             (1UL << PWM_FDEFAULT_N_SHIFT(group))
#define PWM_FDEFAULT_SHIFT(group)              PWM_FDEFAULT_P_SHIFT(group)
#define PWM_FDEFAULT_MASK(group)               (0x3UL << PWM_FDEFAULT_SHIFT(group))

/* ==========================================================================
 * PWM_FCDIV registers (0x240-0x25C)
 * ========================================================================== */
#define PWM_FCDIV_SHIFT                        0U
#define PWM_FCDIV_MASK                         (0xFFUL << PWM_FCDIV_SHIFT)

/* ==========================================================================
 * PWM_FST register (0x2A0)
 * ========================================================================== */
#define PWM_FST_SHIFT(group)                   ((uint32_t)(group) * 2U)
#define PWM_FST_MASK(group)                    (0x3UL << PWM_FST_SHIFT(group))
#define PWM_FST_MASK_ALL                       (0xFFFFUL)
#define PWM_FST_IO_MASK_ALL                    (0x5555UL)
#define PWM_FST_ADC_MASK_ALL                   (0xAAAAUL)

/* ==========================================================================
 * PWM_FST_MASK register (0x2A4)
 * ========================================================================== */
#define PWM_FST_MASK_SHIFT(group)              ((uint32_t)(group) * 2U)
#define PWM_FST_MASK_MASK(group)               (0x3UL << PWM_FST_MASK_SHIFT(group))
#define PWM_FST_MASK_MASK_ALL                  (0xFFFFUL)

/* ==========================================================================
 * PWM_CNTn registers (0x300-0x31C)
 * ========================================================================== */
#define PWM_CNT_SHIFT                          0U
#define PWM_CNT_MASK                           (0x1FFFFUL << PWM_CNT_SHIFT)

/* ==========================================================================
 * UPDATE_INT register (0x340)
 * ========================================================================== */
#define PWM_UPDATE_INT_MASK_ALL                (0xFFUL)

/* ==========================================================================
 * UPDATE_MASK register (0x344)
 * ========================================================================== */
#define PWM_UPDATE_MASK_MASK_ALL               (0xFFUL)

/* ==========================================================================
 * IRQ_CNT registers (0x350-0x36C)
 * ========================================================================== */
#define PWM_IRQ_CNT_SHIFT                      0U
#define PWM_IRQ_CNT_MASK                       (0x1FFFFUL << PWM_IRQ_CNT_SHIFT)

/* ==========================================================================
 * SOFT_RESET register (0x400)
 * ========================================================================== */
#define PWM_SOFT_RESET_SHIFT                   0U
#define PWM_SOFT_RESET_MASK                    (0x1UL << PWM_SOFT_RESET_SHIFT)
#define PWM_SOFT_RESET_TRIGGER_VALUE           (0x0UL)

/* ==========================================================================
 * SOFT_RESET_STATUS register (0x404)
 * ========================================================================== */
#define PWM_SOFT_RESET_STATUS_SHIFT            0U
#define PWM_SOFT_RESET_STATUS_MASK             (0x1UL << PWM_SOFT_RESET_STATUS_SHIFT)

#ifdef __cplusplus
}
#endif

#endif /* G32S10_PWM_REGS_H */
