/**
 * @file mscaler_regs.h
 * @brief G32S10 MSCALER base address, register layout, and bit helpers.
 */
#ifndef G32S10_MSCALER_REGS_H
#define G32S10_MSCALER_REGS_H

#include "base.h"
#include "im_reg.h"
#include "im_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief G32S10 MSCALER register layout.
 */
struct mscaler_regs {
    __I  uint32_t soft_version;                 /**< 0x000 MSCALER software version. */
    __I  uint32_t hard_version;                 /**< 0x004 MSCALER hardware version. */
    uint32_t reserved_0[2];                     /**< 0x008-0x00C Reserved. */
    __IO uint32_t ctrl;                         /**< 0x010 Shadow-register control. */
    __IO uint32_t tiziano_stop;                 /**< 0x014 Tiziano input stop control. */
    __IO uint32_t all_reg_rst;                  /**< 0x018 All-register reset control. */
    uint32_t reserved_1[1];                     /**< 0x01C Reserved. */
    __IO uint32_t ch_work_en;                   /**< 0x020 Channel work enable. */
    uint32_t reserved_2[4];                     /**< 0x024-0x030 Reserved. */
    __IO uint32_t coef_fix_en;                  /**< 0x034 Fixed coefficient enable. */
    uint32_t reserved_3[2];                     /**< 0x038-0x03C Reserved. */
    __IO uint32_t src_rsz_size;                 /**< 0x040 Resize source size. */
    uint32_t reserved_4[1];                     /**< 0x044 Reserved. */
    __IO uint32_t rsz_step_w;                   /**< 0x048 Horizontal resize step. */
    __IO uint32_t rsz_step_h;                   /**< 0x04C Vertical resize step. */
    uint32_t reserved_5[2];                     /**< 0x050-0x054 Reserved. */
    __IO uint32_t rsz_size;                     /**< 0x058 Resize result size. */
    uint32_t reserved_6[1];                     /**< 0x05C Reserved. */
    __I  uint32_t work_stat;                    /**< 0x060 Work status. */
    uint32_t reserved_7[2];                     /**< 0x064-0x068 Reserved. */
    __IO uint32_t out_fmt;                      /**< 0x06C Output format. */
    uint32_t reserved_8[3];                     /**< 0x070-0x078 Reserved. */
    __IO uint32_t dmaout_y_addr;                /**< 0x07C DMA output Y-plane base address. */
    __IO uint32_t dmaout_y_stride;              /**< 0x080 DMA output Y-plane stride. */
    uint32_t reserved_9[2];                     /**< 0x084-0x088 Reserved. */
    __IO uint32_t dmaout_uv_addr;               /**< 0x08C DMA output UV-plane base address. */
    __IO uint32_t dmaout_uv_stride;             /**< 0x090 DMA output UV-plane stride. */
    __IO uint32_t cub_w;                        /**< 0x094 Cubic interpolation W parameters. */
    __IO uint32_t cub_ws;                       /**< 0x098 Cubic interpolation WS parameters. */
    __IO uint32_t coef_hcore_0_1;               /**< 0x09C H-core coefficients 0 and 1. */
    __IO uint32_t coef_hcore_2_3;               /**< 0x0A0 H-core coefficients 2 and 3. */
    __IO uint32_t coef_hcore_4_5;               /**< 0x0A4 H-core coefficients 4 and 5. */
    __IO uint32_t coef_hcore_6_7;               /**< 0x0A8 H-core coefficients 6 and 7. */
    __IO uint32_t coef_hcore_8_9;               /**< 0x0AC H-core coefficients 8 and 9. */
    __IO uint32_t coef_hcore_10_11;             /**< 0x0B0 H-core coefficients 10 and 11. */
    __IO uint32_t coef_hcore_12_13;             /**< 0x0B4 H-core coefficients 12 and 13. */
    __IO uint32_t coef_hcore_14_15;             /**< 0x0B8 H-core coefficients 14 and 15. */
    __IO uint32_t coef_hcore_16;                /**< 0x0BC H-core coefficient 16. */
    __IO uint32_t coef_wcore_0_1;               /**< 0x0C0 W-core coefficients 0 and 1. */
    __IO uint32_t coef_wcore_2_3;               /**< 0x0C4 W-core coefficients 2 and 3. */
    __IO uint32_t coef_wcore_4_5;               /**< 0x0C8 W-core coefficients 4 and 5. */
    __IO uint32_t coef_wcore_6_7;               /**< 0x0CC W-core coefficients 6 and 7. */
    __IO uint32_t coef_wcore_8_9;               /**< 0x0D0 W-core coefficients 8 and 9. */
    __IO uint32_t coef_wcore_10_11;             /**< 0x0D4 W-core coefficients 10 and 11. */
    __IO uint32_t coef_wcore_12_13;             /**< 0x0D8 W-core coefficients 12 and 13. */
    __IO uint32_t coef_wcore_14_15;             /**< 0x0DC W-core coefficients 14 and 15. */
    __IO uint32_t coef_wcore_16;                /**< 0x0E0 W-core coefficient 16. */
    uint32_t reserved_10[1];                    /**< 0x0E4 Reserved. */
    __IO uint32_t rdma_y_addr;                  /**< 0x0E8 RDMA input Y-plane base address. */
    __IO uint32_t rdma_y_stride;                /**< 0x0EC RDMA input Y-plane stride. */
    __IO uint32_t rdma_uv_addr;                 /**< 0x0F0 RDMA input UV-plane base address. */
    __IO uint32_t rdma_uv_stride;               /**< 0x0F4 RDMA input UV-plane stride. */
    uint32_t reserved_11[2];                    /**< 0x0F8-0x0FC Reserved. */
    __IO uint32_t out_buff_num;                 /**< 0x100 Output buffer line count. */
    __IO uint32_t out_bline_num;                /**< 0x104 JPEG add-signal output line threshold. */
    uint32_t reserved_12[1];                    /**< 0x108 Reserved. */
    __IO uint32_t rdma_enable;                  /**< 0x10C RDMA enable. */
    uint32_t reserved_13[68];                   /**< 0x110-0x21C Reserved. */
    __IO uint32_t int_common_0_en;              /**< 0x220 Frame-end interrupt enable. */
    __IO uint32_t int_common_0_clr;             /**< 0x224 Frame-end interrupt clear. */
    __I  uint32_t int_common_0_info;            /**< 0x228 Frame-end interrupt status. */
    __IO uint32_t int_common_0_mask;            /**< 0x22C Frame-end interrupt mask. */
};

/** @brief MSCALER register block type. */
typedef struct mscaler_regs mscaler_regs_t;

/** @brief MSCALER register instance. */
#define MSCALER                                     ((mscaler_regs_t *)(uintptr_t)MSCALER_IOBASE)

/** @name TIZIANO_STOP(0x014) bit helpers
 *  @{ */
#define MSCALER_TIZIANO_STOP_MASK                   ((uint32_t)1U << 0U)
/** @} */

/** @name ALL_REG_TSTN(0x018) bit helpers
 *  @{ */
#define MSCALER_ALL_REG_RST_MASK                    ((uint32_t)1U << 0U)
/** @} */

/** @name CH_WORK_EN(0x020) bit helpers
 *  @{ */
#define MSCALER_CH_WORK_EN_MASK                     ((uint32_t)1U << 0U)
/** @} */

/** @name COEF_FIX_EN(0x034) bit helpers
 *  @{ */
#define MSCALER_COEF_FIX_VRSZ_EN_MASK               ((uint32_t)1U << 4U)
#define MSCALER_COEF_FIX_HRSZ_EN_MASK               ((uint32_t)1U << 0U)
/** @} */

/** @name SRC_RSZ_SIZE(0x040) bit helpers
 *  @{ */
#define MSCALER_SRC_RSZ_SIZE_W_SHIFT                (16U)
#define MSCALER_SRC_RSZ_SIZE_W_MASK                 ((uint32_t)0x7FFU << MSCALER_SRC_RSZ_SIZE_W_SHIFT)
#define MSCALER_SRC_RSZ_SIZE_H_SHIFT                (0U)
#define MSCALER_SRC_RSZ_SIZE_H_MASK                 ((uint32_t)0x7FFU << MSCALER_SRC_RSZ_SIZE_H_SHIFT)
/** @} */

/** @name RSZ_STEP_W(0x048) bit helpers
 *  @{ */
#define MSCALER_RSZ_STEP_W_SHIFT                    (0U)
#define MSCALER_RSZ_STEP_W_MASK                     ((uint32_t)0x7FFFFU << MSCALER_RSZ_STEP_W_SHIFT)
/** @} */

/** @name RSZ_STEP_H(0x04C) bit helpers
 *  @{ */
#define MSCALER_RSZ_STEP_H_SHIFT                    (0U)
#define MSCALER_RSZ_STEP_H_MASK                     ((uint32_t)0x7FFFFU << MSCALER_RSZ_STEP_H_SHIFT)
/** @} */

/** @name RES_SIZE(0x058) bit helpers
 *  @{ */
#define MSCALER_RES_SIZE_W_SHIFT                    (16U)
#define MSCALER_RES_SIZE_W_MASK                     ((uint32_t)0x7FFU << MSCALER_RES_SIZE_W_SHIFT)
#define MSCALER_RES_SIZE_H_SHIFT                    (0U)
#define MSCALER_RES_SIZE_H_MASK                     ((uint32_t)0x7FFU << MSCALER_RES_SIZE_H_SHIFT)
/** @} */

/** @name WORK_STAT(0x060) bit helpers
 *  @{ */
#define MSCALER_WORK_STAT_SHIFT                     (0U)
#define MSCALER_WORK_STAT_MASK                      ((uint32_t)0x1FU << MSCALER_WORK_STAT_SHIFT)
#define MSCALER_WORK_STAT_NORMAL_OR_DONE            (0x01U)
/** @} */

/** @name OUT_FMT(0x06C) bit helpers
 *  @{ */
#define MSCALER_OUT_FMT_SHIFT                       (0U)
#define MSCALER_OUT_FMT_MASK                        ((uint32_t)0x3U << MSCALER_OUT_FMT_SHIFT)
/** @} */

/** @name DMAOUT_Y_STRIDE(0x080) bit helpers
 *  @{ */
#define MSCALER_DMAOUT_Y_WR_STRIDE_SHIFT            (0U)
#define MSCALER_DMAOUT_Y_WR_STRIDE_MASK             ((uint32_t)0xFFFFU << MSCALER_DMAOUT_Y_WR_STRIDE_SHIFT)
/** @} */

/** @name DMAOUT_UV_STRIDE(0x090) bit helpers
 *  @{ */
#define MSCALER_DMAOUT_UV_WR_STRIDE_SHIFT           (0U)
#define MSCALER_DMAOUT_UV_WR_STRIDE_MASK            ((uint32_t)0xFFFFU << MSCALER_DMAOUT_UV_WR_STRIDE_SHIFT)
/** @} */

/** @name CUB_W(0x094) bit helpers
 *  @{ */
#define MSCALER_CUB_W_X2_SHIFT                      (16U)
#define MSCALER_CUB_W_X2_MASK                       ((uint32_t)0x1FFU << MSCALER_CUB_W_X2_SHIFT)
#define MSCALER_CUB_W_X1_SHIFT                      (0U)
#define MSCALER_CUB_W_X1_MASK                       ((uint32_t)0x1FFU << MSCALER_CUB_W_X1_SHIFT)
/** @} */

/** @name CUB_WS(0x098) bit helpers
 *  @{ */
#define MSCALER_CUB_WS_B_SHIFT                      (28U)
#define MSCALER_CUB_WS_B_MASK                       ((uint32_t)0xFU << MSCALER_CUB_WS_B_SHIFT)
#define MSCALER_CUB_WS_A_SHIFT                      (16U)
#define MSCALER_CUB_WS_A_MASK                       ((uint32_t)0x1FFU << MSCALER_CUB_WS_A_SHIFT)
#define MSCALER_CUB_W_Y2_SHIFT                      (8U)
#define MSCALER_CUB_W_Y2_MASK                       ((uint32_t)0xFFU << MSCALER_CUB_W_Y2_SHIFT)
#define MSCALER_CUB_W_Y1_SHIFT                      (0U)
#define MSCALER_CUB_W_Y1_MASK                       ((uint32_t)0xFFU << MSCALER_CUB_W_Y1_SHIFT)
/** @} */

/** @name COEF_HCORE_n / COEF_WCORE_n(0x09C-0x0DC) bit helpers
 *  @{ */
#define MSCALER_COEF_CORE_HIGH_SHIFT                (16U)
#define MSCALER_COEF_CORE_HIGH_MASK                 ((uint32_t)0x1FFFU << MSCALER_COEF_CORE_HIGH_SHIFT)
#define MSCALER_COEF_CORE_LOW_SHIFT                 (0U)
#define MSCALER_COEF_CORE_LOW_MASK                  ((uint32_t)0x1FFFU << MSCALER_COEF_CORE_LOW_SHIFT)
/** @} */

/** @name COEF_HCORE_16(0x0BC) bit helpers
 *  @{ */
#define MSCALER_COEF_HCORE_16_SHIFT                 (0U)
#define MSCALER_COEF_HCORE_16_MASK                  ((uint32_t)0x1FFFU << MSCALER_COEF_HCORE_16_SHIFT)
/** @} */

/** @name COEF_WCORE_16(0x0E0) bit helpers
 *  @{ */
#define MSCALER_COEF_WCORE_16_SHIFT                 (0U)
#define MSCALER_COEF_WCORE_16_MASK                  ((uint32_t)0x1FFFU << MSCALER_COEF_WCORE_16_SHIFT)
/** @} */

/** @name RDMA_Y_STRIDE(0x0EC) bit helpers
 *  @{ */
#define MSCALER_RDMA_Y_STRIDE_SHIFT                 (0U)
#define MSCALER_RDMA_Y_STRIDE_MASK                  ((uint32_t)0xFFFFU << MSCALER_RDMA_Y_STRIDE_SHIFT)
/** @} */

/** @name RDMA_UV_STRIDE(0x0F4) bit helpers
 *  @{ */
#define MSCALER_RDMA_UV_STRIDE_SHIFT                (0U)
#define MSCALER_RDMA_UV_STRIDE_MASK                 ((uint32_t)0xFFFFU << MSCALER_RDMA_UV_STRIDE_SHIFT)
/** @} */

/** @name OUT_BUFF_NUM(0x100) bit helpers
 *  @{ */
#define MSCALER_OUT_BUFF_NUM_SHIFT                  (0U)
#define MSCALER_OUT_BUFF_NUM_MASK                   ((uint32_t)0x7FFU << MSCALER_OUT_BUFF_NUM_SHIFT)
/** @} */

/** @name OUT_BLINE_NUM(0x104) bit helpers
 *  @{ */
#define MSCALER_OUT_BLINE_NUM_SHIFT                 (0U)
#define MSCALER_OUT_BLINE_NUM_MASK                  ((uint32_t)0x3FU << MSCALER_OUT_BLINE_NUM_SHIFT)
/** @} */

/** @name RDMA_ENABLE(0x10C) bit helpers
 *  @{ */
#define MSCALER_RDMA_ENABLE_MASK                    ((uint32_t)1U << 0U)
/** @} */

/** @name FRAME_END_INTR(0x220-0x22C) bit helpers
 *  @{ */
#define MSCALER_FRAME_END_MASK                      ((uint32_t)1U << 0U)
/** @} */

#ifdef __cplusplus
}
#endif

#endif /* G32S10_MSCALER_REGS_H */
