/**
 * @file isp_ae_regs.h
 * @brief G32S10 AE base addresses, register layout, and helpers.
 */
#ifndef G32S10_ISP_AE_REGS_H
#define G32S10_ISP_AE_REGS_H

#include "base.h"
#include "im_reg.h"
#include "im_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief AE register base offset inside VIC. */
#define ISP_AE_BASE_OFFSET 0x2000U

/**
 * @brief G32S10 AE register layout.
 * @note AE collects exposure statistics and histogram data from programmable
 *       image zones. The normal zone data and histogram data each use their
 *       own DMA base list, while the specific-area registers expose a small
 *       on-register statistic window for quick reads.
 */
struct isp_ae_regs {
    __I uint32_t soft_version;        /**< 0x2000 Software version identifier. */
    __I uint32_t hard_version;        /**< 0x2004 Hardware version identifier. */
    uint32_t reserved_0[2];           /**< 0x2008-0x200C Reserved. */
    __IO uint32_t shd_ctrl;           /**< 0x2010 Shadow update control. */
    uint32_t reserved_1[11];          /**< 0x2014-0x203C Reserved. */
    __IO uint32_t zone_num_start;     /**< 0x2040 Zone grid origin and count. */
    __IO uint32_t hor_zone_size_14;   /**< 0x2044 H zone size entries 1 to 4. */
    __IO uint32_t hor_zone_size_58;   /**< 0x2048 H zone size entries 5 to 8. */
    __IO uint32_t hor_zone_size_912;  /**< 0x204C H zone size entries 9 to 12. */
    __IO uint32_t hor_zone_size_1315; /**< 0x2050 H zone size entries 13 to 15. */
    __IO uint32_t ver_zone_size_14;   /**< 0x2054 V zone size entries 1 to 4. */
    __IO uint32_t ver_zone_size_58;   /**< 0x2058 V zone size entries 5 to 8. */
    __IO uint32_t ver_zone_size_912;  /**< 0x205C V zone size entries 9 to 12. */
    __IO uint32_t ver_zone_size_1315; /**< 0x2060 V zone size entries 13 to 15. */
    __IO uint32_t lum_th_freq;        /**< 0x2064 Thresholds and sample cadence. */
    __IO uint32_t ae_dma_base[4];     /**< 0x2068-0x2074 AE DMA bases. */
    __IO uint32_t hist_dma_base[4];   /**< 0x2078-0x2084 HIST DMA bases. */
    __IO uint32_t dma_base_num;       /**< 0x2088 DMA count, priority, monitor. */
    __I uint32_t dma_info;            /**< 0x208C DMA status and active base. */
    __IO uint32_t spec_zone_hsize;    /**< 0x2090 Specific H start and end. */
    __IO uint32_t spec_zone_vsize;    /**< 0x2094 Specific V start and end. */
    __IO uint32_t spec_frame_num_in;  /**< 0x2098 Specific-area input frame tag. */
    __I uint32_t spec_sum_dark;       /**< 0x209C Specific dark-pixel sum. */
    __I uint32_t spec_sum_mid;        /**< 0x20A0 Specific mid-pixel sum. */
    __I uint32_t spec_sum_sat;        /**< 0x20A4 Specific saturated-pixel sum. */
    __I uint32_t spec_cnt_dark;       /**< 0x20A8 Specific dark-pixel count. */
    __I uint32_t spec_cnt_sat;        /**< 0x20AC Specific saturated-pixel count. */
    uint32_t reserved_2[1];           /**< 0x20B0 Reserved. */
    __I uint32_t spec_frame_num_out;  /**< 0x20B4 Specific-area output frame tag. */
    __IO uint32_t ram_busy_en;        /**< 0x20B8 RAM-busy back-pressure control. */
};

/** @brief AE register block type. */
typedef struct isp_ae_regs isp_ae_regs_t;

/**
 * @brief SHD_CTRL (0x2010) shadow update control masks.
 * @note SHD_CTRL requests the buffered AE configuration to take effect.
 */
#define LL_ISP_AE_SHD_CTRL_SHIFT           0U
#define LL_ISP_AE_SHD_CTRL_MASK            ((uint32_t)(1UL << LL_ISP_AE_SHD_CTRL_SHIFT))

/**
 * @brief ZONE_NUM_START (0x2040) zone grid origin and count masks.
 * @note H/V_START select the first sampled pixel position. H/V_NUM select the
 *       configured zone count in each direction.
 */
#define LL_ISP_AE_ZONE_V_START_SHIFT       0U
#define LL_ISP_AE_ZONE_V_START_MASK        ((uint32_t)(0xFFFUL << LL_ISP_AE_ZONE_V_START_SHIFT))
#define LL_ISP_AE_ZONE_V_NUM_SHIFT         12U
#define LL_ISP_AE_ZONE_V_NUM_MASK          ((uint32_t)(0xFUL << LL_ISP_AE_ZONE_V_NUM_SHIFT))
#define LL_ISP_AE_ZONE_H_START_SHIFT       16U
#define LL_ISP_AE_ZONE_H_START_MASK        ((uint32_t)(0xFFFUL << LL_ISP_AE_ZONE_H_START_SHIFT))
#define LL_ISP_AE_ZONE_H_NUM_SHIFT         28U
#define LL_ISP_AE_ZONE_H_NUM_MASK          ((uint32_t)(0xFUL << LL_ISP_AE_ZONE_H_NUM_SHIFT))

/**
 * @brief HOR/VER_ZONE_SIZE (0x2044-0x2060) packed zone-size byte masks.
 * @note Each horizontal or vertical zone-size register stores four 8-bit
 *       entries. AE exposes 15 entries per direction.
 */
#define LL_ISP_AE_ZONE_SIZE_1_SHIFT        0U
#define LL_ISP_AE_ZONE_SIZE_1_MASK         ((uint32_t)(0xFFUL << LL_ISP_AE_ZONE_SIZE_1_SHIFT))
#define LL_ISP_AE_ZONE_SIZE_2_SHIFT        8U
#define LL_ISP_AE_ZONE_SIZE_2_MASK         ((uint32_t)(0xFFUL << LL_ISP_AE_ZONE_SIZE_2_SHIFT))
#define LL_ISP_AE_ZONE_SIZE_3_SHIFT        16U
#define LL_ISP_AE_ZONE_SIZE_3_MASK         ((uint32_t)(0xFFUL << LL_ISP_AE_ZONE_SIZE_3_SHIFT))
#define LL_ISP_AE_ZONE_SIZE_4_SHIFT        24U
#define LL_ISP_AE_ZONE_SIZE_4_MASK         ((uint32_t)(0xFFUL << LL_ISP_AE_ZONE_SIZE_4_SHIFT))

/**
 * @brief LUM_TH_FREQ (0x2064) luminance threshold and statistic cadence masks.
 * @note DARK_TH and SAT_TH classify pixels for dark/saturated statistics.
 *       HIST_FREQ and STAT_FREQ throttle histogram and zone-statistic updates.
 */
#define LL_ISP_AE_DARK_TH_SHIFT            0U
#define LL_ISP_AE_DARK_TH_MASK             ((uint32_t)(0xFFUL << LL_ISP_AE_DARK_TH_SHIFT))
#define LL_ISP_AE_SAT_TH_SHIFT             8U
#define LL_ISP_AE_SAT_TH_MASK              ((uint32_t)(0xFFUL << LL_ISP_AE_SAT_TH_SHIFT))
#define LL_ISP_AE_HIST_FREQ_SHIFT          16U
#define LL_ISP_AE_HIST_FREQ_MASK           ((uint32_t)(0xFUL << LL_ISP_AE_HIST_FREQ_SHIFT))
#define LL_ISP_AE_STAT_FREQ_SHIFT          20U
#define LL_ISP_AE_STAT_FREQ_MASK           ((uint32_t)(0xFUL << LL_ISP_AE_STAT_FREQ_SHIFT))
#define LL_ISP_AE_HIST_READ_MODE_SHIFT     24U
#define LL_ISP_AE_HIST_READ_MODE_MASK      ((uint32_t)(1UL << LL_ISP_AE_HIST_READ_MODE_SHIFT))
#define LL_ISP_AE_HIST_TRIGGER_MODE_SHIFT  28U
#define LL_ISP_AE_HIST_TRIGGER_MODE_MASK   ((uint32_t)(1UL << LL_ISP_AE_HIST_TRIGGER_MODE_SHIFT))

/**
 * @brief DMA_BASE_NUM (0x2088) DMA buffer and monitor control masks.
 * @note These fields select how many base registers participate in ping-pong
 *       DMA, whether DMA monitor logic is enabled, and the external priority
 *       used by statistic and histogram writes.
 */
#define LL_ISP_AE_DMA_NUM_SHIFT            0U
#define LL_ISP_AE_DMA_NUM_MASK             ((uint32_t)(0x3UL << LL_ISP_AE_DMA_NUM_SHIFT))
#define LL_ISP_AE_HIST_DMA_NUM_SHIFT       4U
#define LL_ISP_AE_HIST_DMA_NUM_MASK        ((uint32_t)(0x3UL << LL_ISP_AE_HIST_DMA_NUM_SHIFT))
#define LL_ISP_AE_MNT_EN_SHIFT             8U
#define LL_ISP_AE_MNT_EN_MASK              ((uint32_t)(1UL << LL_ISP_AE_MNT_EN_SHIFT))
#define LL_ISP_AE_HIST_MNT_EN_SHIFT        12U
#define LL_ISP_AE_HIST_MNT_EN_MASK         ((uint32_t)(1UL << LL_ISP_AE_HIST_MNT_EN_SHIFT))
#define LL_ISP_AE_INT_IMPRV_EN_SHIFT       16U
#define LL_ISP_AE_INT_IMPRV_EN_MASK        ((uint32_t)(1UL << LL_ISP_AE_INT_IMPRV_EN_SHIFT))
#define LL_ISP_AE_EXT_PRIO_SHIFT           20U
#define LL_ISP_AE_EXT_PRIO_MASK            ((uint32_t)(0x3UL << LL_ISP_AE_EXT_PRIO_SHIFT))
#define LL_ISP_AE_HIST_EXT_PRIO_SHIFT      24U
#define LL_ISP_AE_HIST_EXT_PRIO_MASK       ((uint32_t)(0x3UL << LL_ISP_AE_HIST_EXT_PRIO_SHIFT))
#define LL_ISP_AE_DROP_FRM_EN_SHIFT        28U
#define LL_ISP_AE_DROP_FRM_EN_MASK         ((uint32_t)(1UL << LL_ISP_AE_DROP_FRM_EN_SHIFT))

/**
 * @brief DMA_INFO (0x208C) DMA status and frame-counter masks.
 * @note CUR_BASE fields report the active base index. MISMATCH fields report
 *       DMA write-size errors for statistic and histogram paths.
 */
#define LL_ISP_AE_HIST_CUR_BASE_SHIFT      0U
#define LL_ISP_AE_HIST_CUR_BASE_MASK       ((uint32_t)(0x3UL << LL_ISP_AE_HIST_CUR_BASE_SHIFT))
#define LL_ISP_AE_CUR_BASE_SHIFT           4U
#define LL_ISP_AE_CUR_BASE_MASK            ((uint32_t)(0x3UL << LL_ISP_AE_CUR_BASE_SHIFT))
#define LL_ISP_AE_FRAME_NUM_SHIFT          8U
#define LL_ISP_AE_FRAME_NUM_MASK           ((uint32_t)(0xFFUL << LL_ISP_AE_FRAME_NUM_SHIFT))
#define LL_ISP_AE_DMA_STOP_ACK_SHIFT       16U
#define LL_ISP_AE_DMA_STOP_ACK_MASK        ((uint32_t)(1UL << LL_ISP_AE_DMA_STOP_ACK_SHIFT))
#define LL_ISP_AE_DMA_MISMATCH_SHIFT       20U
#define LL_ISP_AE_DMA_MISMATCH_MASK        ((uint32_t)(1UL << LL_ISP_AE_DMA_MISMATCH_SHIFT))
#define LL_ISP_AE_HIST_DMA_MISMATCH_SHIFT  24U
#define LL_ISP_AE_HIST_DMA_MISMATCH_MASK   ((uint32_t)(1UL << LL_ISP_AE_HIST_DMA_MISMATCH_SHIFT))

/**
 * @brief SPEC_ZONE_HSIZE/VSIZE (0x2090-0x2094) specific-area window masks.
 * @note The same START/END packing is used by horizontal and vertical
 *       specific-area range registers.
 */
#define LL_ISP_AE_SPEC_ZONE_START_SHIFT    0U
#define LL_ISP_AE_SPEC_ZONE_START_MASK     ((uint32_t)(0xFFFUL << LL_ISP_AE_SPEC_ZONE_START_SHIFT))
#define LL_ISP_AE_SPEC_ZONE_END_SHIFT      16U
#define LL_ISP_AE_SPEC_ZONE_END_MASK       ((uint32_t)(0xFFFUL << LL_ISP_AE_SPEC_ZONE_END_SHIFT))

/**
 * @brief SPEC result (0x2098-0x20B4) specific-area statistic result masks.
 * @note The frame-number, sum, and count registers use different field widths
 *       but all place their result in the low bits.
 */
#define LL_ISP_AE_SPEC_FRAME_NUM_SHIFT     0U
#define LL_ISP_AE_SPEC_FRAME_NUM_MASK      ((uint32_t)(0xFFUL << LL_ISP_AE_SPEC_FRAME_NUM_SHIFT))
#define LL_ISP_AE_SPEC_SUM_SHIFT           0U
#define LL_ISP_AE_SPEC_SUM_MASK            ((uint32_t)(0x0FFFFFFFUL << LL_ISP_AE_SPEC_SUM_SHIFT))
#define LL_ISP_AE_SPEC_CNT_SHIFT           0U
#define LL_ISP_AE_SPEC_CNT_MASK            ((uint32_t)(0xFFFFFUL << LL_ISP_AE_SPEC_CNT_SHIFT))

/**
 * @brief RAM_BUSY_EN (0x20B8) RAM-busy back-pressure masks.
 * @note RAM_BUSY_EN lets AE apply back-pressure instead of dropping writes
 *       when the statistic RAM path is busy.
 */
#define LL_ISP_AE_RAM_BUSY_EN_SHIFT        0U
#define LL_ISP_AE_RAM_BUSY_EN_MASK         ((uint32_t)(1UL << LL_ISP_AE_RAM_BUSY_EN_SHIFT))

#ifdef __cplusplus
}
#endif

#endif /* G32S10_ISP_AE_REGS_H */
