/**
 * @file dpu_regs.h
 * @brief G32S10 DPU base address, register layout, and bit helpers.
 */
#ifndef G32S10_DPU_REGS_H
#define G32S10_DPU_REGS_H

#include "base.h"
#include "im_reg.h"
#include "im_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief G32S10 DPU register layout.
 */
struct dpu_regs {
    __IO uint32_t frm_cfg_addr;        /**< 0x0000 Frame descriptor chain address. */
    __O  uint32_t frm_cfg_ctrl;        /**< 0x0004 Frame descriptor DMA control. */
    uint32_t reserved_0[2046];         /**< 0x0008-0x1FFC Reserved. */
    __O  uint32_t ctrl;                /**< 0x2000 Display control. */
    __I  uint32_t status;              /**< 0x2004 Display status. */
    __O  uint32_t clear_status;        /**< 0x2008 Clear status. */
    __IO uint32_t irq_mask;            /**< 0x200C Interrupt mask. */
    __I  uint32_t irq_flag;            /**< 0x2010 Interrupt flag. */
    __IO uint32_t common_config;       /**< 0x2014 Common configuration. */
    __IO uint32_t pcfg_rd_ctrl;        /**< 0x2018 Read priority configuration. */
    uint32_t reserved_1[7];            /**< 0x201C-0x2034 Reserved. */
    __IO uint32_t ofifo_pcfg0;         /**< 0x2038 Output FIFO threshold 0/1. */
    __IO uint32_t ofifo_pcfg1;         /**< 0x203C Output FIFO threshold 2. */
    uint32_t reserved_2[48];           /**< 0x2040-0x20FC Reserved. */
    __I  uint32_t frm_desc_read;       /**< 0x2100 Frame descriptor read port. */
    __I  uint32_t layer_desc_read;     /**< 0x2104 Layer descriptor read port. */
    uint32_t reserved_3[4];            /**< 0x2108-0x2114 Reserved. */
    __IO uint32_t direct_frame_size;   /**< 0x2118 Direct-mode frame size. */
    __IO uint32_t direct_layer_size;   /**< 0x211C Direct-mode layer size. */
    __IO uint32_t direct_layer_pos;    /**< 0x2120 Direct-mode layer position. */
    __O  uint32_t soft_reset;          /**< 0x2124 Soft reset trigger. */
    __IO uint32_t soft_reset_flag;     /**< 0x2128 Soft reset completion flag. */
    uint32_t reserved_4[62];           /**< 0x212C-0x2220 Reserved. */
    __IO uint32_t reg_cfg_end;         /**< 0x2224 Direct-mode register config done. */
    uint32_t reserved_5[950];          /**< 0x2228-0x30FC Reserved. */
    __I  uint32_t layer_site;          /**< 0x3100 Layer current site status. */
    uint32_t reserved_6[63];           /**< 0x3104-0x31FC Reserved. */
    __IO uint32_t csc_mult_yrv;        /**< 0x3200 CSC Y/RV coefficients. */
    __IO uint32_t csc_mult_gugv;       /**< 0x3204 CSC GU/GV coefficients. */
    __IO uint32_t csc_mult_bu;         /**< 0x3208 CSC BU coefficient. */
    __IO uint32_t csc_sub_yuv;         /**< 0x320C CSC Y/UV subtraction coefficients. */
    uint32_t reserved_7[4988];         /**< 0x3210-0x7FFC Reserved. */
    __IO uint32_t display_common;      /**< 0x8000 Display interface common config. */
    uint32_t reserved_8[1023];         /**< 0x8004-0x8FFC Reserved. */
    __IO uint32_t tft_hsync;           /**< 0x9000 TFT HSYNC timing. */
    __IO uint32_t tft_vsync;           /**< 0x9004 TFT VSYNC timing. */
    __IO uint32_t tft_hde;             /**< 0x9008 TFT HDE timing. */
    __IO uint32_t tft_vde;             /**< 0x900C TFT VDE timing. */
    __IO uint32_t tft_config;          /**< 0x9010 TFT transfer config. */
    __I  uint32_t tft_status;          /**< 0x9014 TFT status. */
    uint32_t reserved_9[1018];         /**< 0x9018-0x9FFC Reserved. */
    __IO uint32_t slcd_config;         /**< 0xA000 SLCD panel config. */
    __IO uint32_t slcd_wr_duty;        /**< 0xA004 SLCD WR duty. */
    __IO uint32_t slcd_timing;         /**< 0xA008 SLCD timing. */
    __IO uint32_t slcd_frame_size;     /**< 0xA00C SLCD frame size. */
    __IO uint32_t slcd_slow_time;      /**< 0xA010 SLCD slow time. */
    __IO uint32_t slcd_reg_if;         /**< 0xA014 SLCD register operation interface. */
    __I  uint32_t slcd_status;         /**< 0xA018 SLCD status. */
    __IO uint32_t slcd_reg_ctrl;       /**< 0xA01C SLCD register operation control. */
};

/** @brief DPU register block type. */
typedef struct dpu_regs dpu_regs_t;

/** @brief DPU register instance. */
#define DPU ((dpu_regs_t *)(uintptr_t)DPU_IOBASE)

/** @name Size field helpers
 *  @{ */
#define DPU_SIZE_WIDTH_SHIFT  0U
#define DPU_SIZE_WIDTH_MASK   ((uint32_t)0x0FFFU << DPU_SIZE_WIDTH_SHIFT)
#define DPU_SIZE_HEIGHT_SHIFT 16U
#define DPU_SIZE_HEIGHT_MASK  ((uint32_t)0x0FFFU << DPU_SIZE_HEIGHT_SHIFT)
/** @} */

/** @name Frame descriptor field helpers
 *  @{ */
#define DPU_FRAME_CTRL_STOP_MASK ((uint32_t)1U << 0U)
/** @} */

/** @name Layer descriptor field helpers
 *  @{ */
#define DPU_LAYER_CONFIG_COLOR_ORDER_SHIFT 10U
#define DPU_LAYER_CONFIG_COLOR_ORDER_MASK  ((uint32_t)0x7U << DPU_LAYER_CONFIG_COLOR_ORDER_SHIFT)
#define DPU_LAYER_CONFIG_FORMAT_SHIFT      16U
#define DPU_LAYER_CONFIG_FORMAT_MASK       ((uint32_t)0xFU << DPU_LAYER_CONFIG_FORMAT_SHIFT)
/** @} */

/** @name DC_FRM_CFG_CTRL(0x0004)
 *  @{ */
#define DPU_FRM_CFG_CTRL_START_MASK ((uint32_t)1U << 0U)
/** @} */

/** @name DC_CTRL(0x2000)
 *  @{ */
#define DPU_CTRL_QUICK_STOP_MASK     ((uint32_t)1U << 0U)
#define DPU_CTRL_DESC_COUNT_RST_MASK ((uint32_t)1U << 2U)
#define DPU_CTRL_GEN_STP_CMP_MASK    ((uint32_t)1U << 3U)
/** @} */

/** @name DC_ST(0x2004)/DC_CSR(0x2008)/DC_DPU_INTC(0x200C)/DC_INTC(0x2010) shared status bits
 *  @{ */
#define DPU_STATUS_WORKING_MASK       ((uint32_t)1U << 0U)
#define DPU_STATUS_STOP_ACK_MASK      ((uint32_t)1U << 6U)
#define DPU_STATUS_TFT_UNDERRUN_MASK  ((uint32_t)1U << 8U)
#define DPU_STATUS_LAYER0_END_MASK    ((uint32_t)1U << 10U)
#define DPU_STATUS_COMPOSE_START_MASK ((uint32_t)1U << 14U)
#define DPU_STATUS_DISPLAY_END_MASK   ((uint32_t)1U << 17U)
#define DPU_IRQ_MASK_ALL              (DPU_STATUS_STOP_ACK_MASK      | \
                                       DPU_STATUS_TFT_UNDERRUN_MASK  | \
                                       DPU_STATUS_LAYER0_END_MASK    | \
                                       DPU_STATUS_COMPOSE_START_MASK | \
                                       DPU_STATUS_DISPLAY_END_MASK)
/** @} */

/** @name DC_COM_CONFIG(0x2014)
 *  @{ */
#define DPU_COM_CONFIG_DIRECT_MODE_MASK     ((uint32_t)1U << 0U)
#define DPU_COM_CONFIG_BURST_LEN_SHIFT      2U
#define DPU_COM_CONFIG_BURST_LEN_MASK       ((uint32_t)0x3U << DPU_COM_CONFIG_BURST_LEN_SHIFT)
#define DPU_COM_CONFIG_LAYER0_CLK_GATE_MASK ((uint32_t)1U << 16U)
/** @} */

/** @name DC_SOFT_RESET(0x2124)/DC_SOFT_RESET_FLAG(0x2128)
 *  @{ */
#define DPU_SOFT_RESET_TRIGGER_VALUE ((uint32_t)0U)
#define DPU_SOFT_RESET_FLAG_MASK     ((uint32_t)1U << 0U)
/** @} */

/** @name DC_REG_CFG_END(0x2224)
 *  @{ */
#define DPU_REG_CFG_END_MASK ((uint32_t)1U << 0U)
/** @} */

/** @name CSC_MULT_YRV(0x3200)
 *  @{ */
#define DPU_CSC_MULT_Y_SHIFT   0U
#define DPU_CSC_MULT_Y_MASK    ((uint32_t)0x07FFU << DPU_CSC_MULT_Y_SHIFT)
#define DPU_CSC_MULT_RV_SHIFT  16U
#define DPU_CSC_MULT_RV_MASK   ((uint32_t)0x07FFU << DPU_CSC_MULT_RV_SHIFT)
/** @} */

/** @name CSC_MULT_GUGV(0x3204)
 *  @{ */
#define DPU_CSC_MULT_GU_SHIFT  0U
#define DPU_CSC_MULT_GU_MASK   ((uint32_t)0x01FFU << DPU_CSC_MULT_GU_SHIFT)
#define DPU_CSC_MULT_GV_SHIFT  16U
#define DPU_CSC_MULT_GV_MASK   ((uint32_t)0x03FFU << DPU_CSC_MULT_GV_SHIFT)
/** @} */

/** @name CSC_MULT_BU(0x3208)
 *  @{ */
#define DPU_CSC_MULT_BU_SHIFT  0U
#define DPU_CSC_MULT_BU_MASK   ((uint32_t)0x0FFFU << DPU_CSC_MULT_BU_SHIFT)
/** @} */

/** @name CSC_SUB_YUV(0x320C)
 *  @{ */
#define DPU_CSC_SUB_Y_SHIFT    0U
#define DPU_CSC_SUB_Y_MASK     ((uint32_t)0x001FU << DPU_CSC_SUB_Y_SHIFT)
#define DPU_CSC_SUB_UV_SHIFT   16U
#define DPU_CSC_SUB_UV_MASK    ((uint32_t)0x00FFU << DPU_CSC_SUB_UV_SHIFT)
/** @} */

/** @name DISP_COM(0x8000)
 *  @{ */
#define DPU_DISPLAY_COMMON_IF_SEL_SHIFT         0U
#define DPU_DISPLAY_COMMON_IF_SEL_MASK          ((uint32_t)0x7U << DPU_DISPLAY_COMMON_IF_SEL_SHIFT)
#define DPU_DISPLAY_COMMON_DITHER_ENABLE_MASK   ((uint32_t)1U << 4U)
#define DPU_DISPLAY_COMMON_TFT_CLK_GATE_MASK    ((uint32_t)1U << 5U)
#define DPU_DISPLAY_COMMON_SLCD_CLK_GATE_MASK   ((uint32_t)1U << 6U)
#define DPU_DISPLAY_COMMON_DITHER_CLK_GATE_MASK ((uint32_t)1U << 7U)
#define DPU_DISPLAY_COMMON_DITHER_DW_SHIFT      16U
#define DPU_DISPLAY_COMMON_DITHER_DW_MASK       ((uint32_t)0x3FU << DPU_DISPLAY_COMMON_DITHER_DW_SHIFT)
/** @} */

/** @name TFT_HSYNC(0x9000)/TFT_VSYNC(0x9004)/TFT_HDE(0x9008)/TFT_VDE(0x900C) shared timing fields
 *  @{ */
#define DPU_TFT_TIMING_START_SHIFT 16U
#define DPU_TFT_TIMING_END_SHIFT   0U
#define DPU_TFT_TIMING_FIELD_MASK  ((uint32_t)0x0FFFU)
/** @} */

/** @name TFT_CFG(0x9010)
 *  @{ */
#define DPU_TFT_CONFIG_MODE_SHIFT       0U
#define DPU_TFT_CONFIG_MODE_MASK        ((uint32_t)0x7U << DPU_TFT_CONFIG_MODE_SHIFT)
#define DPU_TFT_CONFIG_VSYNC_DL_MASK    ((uint32_t)1U << 7U)
#define DPU_TFT_CONFIG_HSYNC_DL_MASK    ((uint32_t)1U << 8U)
#define DPU_TFT_CONFIG_DE_DL_MASK       ((uint32_t)1U << 9U)
#define DPU_TFT_CONFIG_PIXCLK_INV_MASK  ((uint32_t)1U << 10U)
#define DPU_TFT_CONFIG_COLOR_ODD_SHIFT  16U
#define DPU_TFT_CONFIG_COLOR_EVEN_SHIFT 19U
#define DPU_TFT_CONFIG_COLOR_MASK       ((uint32_t)0x7U)
/** @} */

/** @name SLCD_CFG(0xA000)
 *  @{ */
#define DPU_SLCD_CFG_CWIDTH_SHIFT        0U
#define DPU_SLCD_CFG_CWIDTH_MASK         ((uint32_t)0x7U << DPU_SLCD_CFG_CWIDTH_SHIFT)
#define DPU_SLCD_CFG_DWIDTH_SHIFT        3U
#define DPU_SLCD_CFG_DWIDTH_MASK         ((uint32_t)0x7U << DPU_SLCD_CFG_DWIDTH_SHIFT)
#define DPU_SLCD_CFG_TE_DP_MASK          ((uint32_t)1U << 6U)
#define DPU_SLCD_CFG_TE_SWITCH_MIPI_MASK ((uint32_t)1U << 7U)
#define DPU_SLCD_CFG_WR_MD_MASK          ((uint32_t)1U << 8U)
#define DPU_SLCD_CFG_DC_MD_MASK          ((uint32_t)1U << 9U)
#define DPU_SLCD_CFG_CS_DP_MASK          ((uint32_t)1U << 11U)
#define DPU_SLCD_CFG_CS_EN_MASK          ((uint32_t)1U << 16U)
#define DPU_SLCD_CFG_TE_SWITCH_MASK      ((uint32_t)1U << 18U)
#define DPU_SLCD_CFG_TE_MD_MASK          ((uint32_t)1U << 19U)
#define DPU_SLCD_CFG_TE_ANTI_JIT_MASK    ((uint32_t)1U << 20U)
#define DPU_SLCD_CFG_PIX_FMT_SHIFT       21U
#define DPU_SLCD_CFG_PIX_FMT_MASK        ((uint32_t)0x3U << DPU_SLCD_CFG_PIX_FMT_SHIFT)
#define DPU_SLCD_CFG_DBI_TYPE_SHIFT      23U
#define DPU_SLCD_CFG_DBI_TYPE_MASK       ((uint32_t)0x7U << DPU_SLCD_CFG_DBI_TYPE_SHIFT)
#define DPU_SLCD_CFG_FMT_EN_MASK         ((uint32_t)1U << 26U)
/** @} */

/** @name SLCD_WR_DUTY(0xA004)
 *  @{ */
#define DPU_SLCD_WR_DUTY_CDTIME_SHIFT 0U
#define DPU_SLCD_WR_DUTY_CDTIME_MASK  ((uint32_t)0xFFU << DPU_SLCD_WR_DUTY_CDTIME_SHIFT)
#define DPU_SLCD_WR_DUTY_CSTIME_SHIFT 8U
#define DPU_SLCD_WR_DUTY_CSTIME_MASK  ((uint32_t)0xFFU << DPU_SLCD_WR_DUTY_CSTIME_SHIFT)
#define DPU_SLCD_WR_DUTY_DDTIME_SHIFT 16U
#define DPU_SLCD_WR_DUTY_DDTIME_MASK  ((uint32_t)0xFFU << DPU_SLCD_WR_DUTY_DDTIME_SHIFT)
#define DPU_SLCD_WR_DUTY_DSTIME_SHIFT 24U
#define DPU_SLCD_WR_DUTY_DSTIME_MASK  ((uint32_t)0xFFU << DPU_SLCD_WR_DUTY_DSTIME_SHIFT)
/** @} */

/** @name SLCD_TIMING(0xA008)
 *  @{ */
#define DPU_SLCD_TIMING_TAS_SHIFT 0U
#define DPU_SLCD_TIMING_TAS_MASK  ((uint32_t)0xFFU << DPU_SLCD_TIMING_TAS_SHIFT)
#define DPU_SLCD_TIMING_TAH_SHIFT 8U
#define DPU_SLCD_TIMING_TAH_MASK  ((uint32_t)0xFFU << DPU_SLCD_TIMING_TAH_SHIFT)
#define DPU_SLCD_TIMING_TCS_SHIFT 16U
#define DPU_SLCD_TIMING_TCS_MASK  ((uint32_t)0xFFU << DPU_SLCD_TIMING_TCS_SHIFT)
#define DPU_SLCD_TIMING_TCH_SHIFT 24U
#define DPU_SLCD_TIMING_TCH_MASK  ((uint32_t)0xFFU << DPU_SLCD_TIMING_TCH_SHIFT)
/** @} */

/** @name SLCD_REG_IF(0xA014)
 *  @{ */
#define DPU_SLCD_REG_IF_CONTENT_MASK ((uint32_t)0x00FFFFFFU)
#define DPU_SLCD_REG_IF_CMD_END_MASK ((uint32_t)1U << 29U)
#define DPU_SLCD_REG_IF_FLAG_COMMAND ((uint32_t)2U << 30U)
#define DPU_SLCD_REG_IF_FLAG_PARAM   ((uint32_t)1U << 30U)
/** @} */

/** @name SLCD_ST(0xA018)
 *  @{ */
#define DPU_SLCD_STATUS_BUSY_MASK ((uint32_t)1U << 0U)
/** @} */

#ifdef __cplusplus
}
#endif

#endif /* G32S10_DPU_REGS_H */
