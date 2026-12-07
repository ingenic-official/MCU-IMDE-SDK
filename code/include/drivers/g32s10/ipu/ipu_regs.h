/**
 * @file ipu_regs.h
 * @brief G32S10 IPU register layout, bitfield macros, and instance macros.
 */
#ifndef G32S10_IPU_REGS_H
#define G32S10_IPU_REGS_H

#include "base.h"
#include "im_reg.h"
#include "im_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief G32S10 IPU peripheral register layout.
 */
struct ipu_regs {
    __IO uint32_t fm_control;           /**< 0x000 Frame control register. */
    __IO uint32_t status;               /**< 0x004 Status register. */
    __IO uint32_t data_format;          /**< 0x008 Output data format register. */
    __IO uint32_t y_addr;               /**< 0x00C Input Y or packed-pixel address. */
    __IO uint32_t uv_addr;              /**< 0x010 Input UV address. */
    uint32_t reserved_0[1];             /**< 0x014 Reserved. */
    __IO uint32_t input_size;           /**< 0x018 Input frame geometry. */
    __IO uint32_t y_stride;             /**< 0x01C Input Y or packed-pixel stride. */
    __IO uint32_t uv_stride;            /**< 0x020 Input UV stride. */
    __IO uint32_t out_addr;             /**< 0x024 Output Y, S, or packed-pixel address. */
    uint32_t reserved_1[1];             /**< 0x028 Reserved. */
    __IO uint32_t out_stride;           /**< 0x02C Output Y, S, or packed-pixel stride. */
    __IO uint32_t out_v_addr;           /**< 0x030 Output V address for HSV output. */
    __IO uint32_t out_v_stride;         /**< 0x034 Output V stride for HSV output. */
    uint32_t reserved_2[11];            /**< 0x038-0x060 Reserved. */
    __IO uint32_t reg_ctrl;             /**< 0x064 Register reconfiguration ready control. */
    uint32_t reserved_3[3];             /**< 0x068-0x070 Reserved. */
    __IO uint32_t trigger;              /**< 0x074 Trigger, reset, stop, and output route. */
    uint32_t reserved_4[1];             /**< 0x078 Reserved. */
    __IO uint32_t global_ctrl;          /**< 0x07C Global control register. */
    uint32_t reserved_5[13];            /**< 0x080-0x0B0 Reserved. */
    __IO uint32_t uv_out_addr;          /**< 0x0B4 Output UV or H address. */
    __IO uint32_t uv_out_stride;        /**< 0x0B8 Output UV or H stride. */
    __IO uint32_t osd_ch0_y_addr;       /**< 0x0BC OSD channel 0 Y or packed address. */
    __IO uint32_t osd_ch0_y_stride;     /**< 0x0C0 OSD channel 0 Y or packed stride. */
    __IO uint32_t osd_ch0_uv_addr;      /**< 0x0C4 OSD channel 0 UV address. */
    __IO uint32_t osd_ch0_uv_stride;    /**< 0x0C8 OSD channel 0 UV stride. */
    uint32_t reserved_6[12];            /**< 0x0CC-0x0F8 Reserved. */
    __IO uint32_t osd_ch0_size;         /**< 0x0FC OSD channel 0 geometry. */
    uint32_t reserved_7[3];             /**< 0x100-0x108 Reserved. */
    __IO uint32_t osd_ch0_pos;          /**< 0x10C OSD channel 0 position. */
    uint32_t reserved_8[3];             /**< 0x110-0x118 Reserved. */
    __IO uint32_t osd_ch0_para;         /**< 0x11C OSD channel 0 control parameters. */
    uint32_t reserved_9[3];             /**< 0x120-0x128 Reserved. */
    __IO uint32_t osd_ch_bk_para;       /**< 0x12C OSD background channel parameters. */
    __IO uint32_t osd_ch0_bak_argb;     /**< 0x130 OSD channel 0 mask ARGB/AYUV value. */
    uint32_t reserved_10[3];            /**< 0x134-0x13C Reserved. */
    __IO uint32_t osd_ch_b_bak_argb;    /**< 0x140 OSD background mask AYUV value. */
    uint32_t reserved_11[1];            /**< 0x144 Reserved. */
    __IO uint32_t ch0_csc_c0_coef;      /**< 0x148 Channel 0 CSC C00/C01 coefficients. */
    __IO uint32_t ch0_csc_c1_coef;      /**< 0x14C Channel 0 CSC C02/C10 coefficients. */
    __IO uint32_t ch0_csc_c2_coef;      /**< 0x150 Channel 0 CSC C11/C12 coefficients. */
    __IO uint32_t ch0_csc_c3_coef;      /**< 0x154 Channel 0 CSC C20/C21 coefficients. */
    __IO uint32_t ch0_csc_c4_coef;      /**< 0x158 Channel 0 CSC C22 coefficient. */
    __IO uint32_t ch0_csc_offset_para;  /**< 0x15C Channel 0 CSC luma/chroma offsets. */
    uint32_t reserved_12[18];           /**< 0x160-0x1A4 Reserved. */
    __IO uint32_t rd_arb_ctl;           /**< 0x1A8 Read arbiter control. */
    __I uint32_t cyc_num_one_fra;       /**< 0x1AC Cycle count for one frame. */
    __IO uint32_t osd_lay_padding_argb; /**< 0x1B0 OSD layer padding ARGB/AYUV value. */
    __I uint32_t debug_info_signals;    /**< 0x1B4 Debug signal snapshot. */
    uint32_t reserved_13[2];            /**< 0x1B8-0x1BC Reserved. */
    __IO uint32_t y_addr_pp;            /**< 0x1C0 Ping-pong input Y or packed address. */
    __IO uint32_t uv_addr_pp;           /**< 0x1C4 Ping-pong input UV address. */
    __IO uint32_t osd_ch0_y_addr_pp;    /**< 0x1C8 Ping-pong OSD channel 0 Y address. */
    __IO uint32_t osd_ch0_uv_addr_pp;   /**< 0x1CC Ping-pong OSD channel 0 UV address. */
    __IO uint32_t buffer_state;         /**< 0x1D0 Ping-pong buffer ready state. */
    uint32_t reserved_14[8];            /**< 0x1D4-0x1F0 Reserved. */
    __IO uint32_t two_bit_bit_1;        /**< 0x1F4 2-bit mode value-1 alpha/color control. */
    __IO uint32_t two_bit_bit_0;        /**< 0x1F8 2-bit mode value-0 alpha/color control. */
    __IO uint32_t two_bit_mask;         /**< 0x1FC 2-bit mode mask control. */
};

/** @brief IPU register block type. */
typedef struct ipu_regs ipu_regs_t;

/** @name IPU instance macros
 *  @{
 */
#define IPU ((ipu_regs_t *)(uintptr_t)IPU_IOBASE)
/** @} */

/** @brief IPU source, destination, and stride alignment in bytes. */
#define IPU_ALIGNMENT_BYTES 8U

/** @brief Minimum supported IPU image dimension in pixels. */
#define IPU_IMAGE_DIMENSION_MIN 4U

/** @brief Maximum supported IPU image dimension in pixels. */
#define IPU_IMAGE_DIMENSION_MAX 1280U

/** @name IPU_FM_CONTROL(0x000)
 *  @{ */
#define IPU_FM_CONTROL_CHIP_EN_SHIFT 0U
#define IPU_FM_CONTROL_CHIP_EN_MASK  ((uint32_t)(1UL << IPU_FM_CONTROL_CHIP_EN_SHIFT))
/** @} */

/** @name IPU_STATUS(0x004)
 *  @{ */
#define IPU_STATUS_ID_SHIFT       16U
#define IPU_STATUS_ID_MASK        ((uint32_t)(0xFFFFUL << IPU_STATUS_ID_SHIFT))
#define IPU_STATUS_ID_VALUE       0x8001U
#define IPU_STATUS_MSTATUS_SHIFT  4U
#define IPU_STATUS_MSTATUS_MASK   ((uint32_t)(0x7UL << IPU_STATUS_MSTATUS_SHIFT))
#define IPU_STATUS_MSTATUS_IDLE   0U
#define IPU_STATUS_SIZE_ERR_SHIFT 2U
#define IPU_STATUS_SIZE_ERR_MASK  ((uint32_t)(1UL << IPU_STATUS_SIZE_ERR_SHIFT))
#define IPU_STATUS_OUT_END_SHIFT  0U
#define IPU_STATUS_OUT_END_MASK   ((uint32_t)(1UL << IPU_STATUS_OUT_END_SHIFT))
/** @} */

/** @name D_FMT(0x008)
 *  @{ */
#define IPU_D_FMT_OUT_ARGB_ORDER_SHIFT 3U
#define IPU_D_FMT_OUT_ARGB_ORDER_MASK  ((uint32_t)(0xFUL << IPU_D_FMT_OUT_ARGB_ORDER_SHIFT))
#define IPU_D_FMT_OUT_FMT_SHIFT        0U
#define IPU_D_FMT_OUT_FMT_MASK         ((uint32_t)(0x7UL << IPU_D_FMT_OUT_FMT_SHIFT))
#define IPU_D_FMT_VALID_MASK           ((uint32_t)(IPU_D_FMT_OUT_ARGB_ORDER_MASK | IPU_D_FMT_OUT_FMT_MASK))
/** @} */

/** @name ARGB/RGB byte-order field values
 *  @{
 */
enum {
    IPU_ARGB_ORDER_ARGB = 0U,
    IPU_ARGB_ORDER_ARBG = 1U,
    IPU_ARGB_ORDER_AGRB = 2U,
    IPU_ARGB_ORDER_AGBR = 3U,
    IPU_ARGB_ORDER_ABRG = 4U,
    IPU_ARGB_ORDER_ABGR = 5U,
    IPU_ARGB_ORDER_RGBA = 8U,
    IPU_ARGB_ORDER_RBGA = 9U,
    IPU_ARGB_ORDER_GRBA = 10U,
    IPU_ARGB_ORDER_GBRA = 11U,
    IPU_ARGB_ORDER_BRGA = 12U,
    IPU_ARGB_ORDER_BGRA = 13U,
};
/** @} */

/** @name CSC output format field values
 *  @{
 */
enum {
    IPU_OUTPUT_FORMAT_ARGB = 0U,
    IPU_OUTPUT_FORMAT_RGB  = 1U,
    IPU_OUTPUT_FORMAT_NV12 = 2U,
    IPU_OUTPUT_FORMAT_NV21 = 3U,
    IPU_OUTPUT_FORMAT_HSV  = 5U,
};
/** @} */

/** @name Address registers (0x00C, 0x010, 0x024, 0x030, 0x0B4, 0x0BC, 0x0C4, 0x1C0, 0x1C4, 0x1C8, 0x1CC)
 *  @{ */
#define IPU_ADDR_SHIFT 0U
#define IPU_ADDR_MASK  ((uint32_t)(0xFFFFFFFFUL << IPU_ADDR_SHIFT))
/** @} */

/** @name IN_FM_GS(0x018)
 *  @{ */
#define IPU_IN_FM_GS_WIDTH_SHIFT  16U
#define IPU_IN_FM_GS_WIDTH_MASK   ((uint32_t)(0xFFFFUL << IPU_IN_FM_GS_WIDTH_SHIFT))
#define IPU_IN_FM_GS_HEIGHT_SHIFT 0U
#define IPU_IN_FM_GS_HEIGHT_MASK  ((uint32_t)(0xFFFFUL << IPU_IN_FM_GS_HEIGHT_SHIFT))
/** @} */

/** @name Source stride registers (0x01C, 0x020)
 *  @{ */
#define IPU_Y_STRIDE_Y_STRIDE_SHIFT  0U
#define IPU_Y_STRIDE_Y_STRIDE_MASK   ((uint32_t)(0xFFFFFFUL << IPU_Y_STRIDE_Y_STRIDE_SHIFT))
#define IPU_UV_STRIDE_U_STRIDE_SHIFT 16U
#define IPU_UV_STRIDE_U_STRIDE_MASK  ((uint32_t)(0xFFFFUL << IPU_UV_STRIDE_U_STRIDE_SHIFT))
/** @} */

/** @name Output stride registers (0x02C, 0x034, 0x0B8)
 *  @{ */
#define IPU_OUT_STRIDE_OUT_STRIDE_SHIFT       0U
#define IPU_OUT_STRIDE_OUT_STRIDE_MASK        ((uint32_t)0xFFFFUL)
#define IPU_OUT_V_STRIDE_OUT_V_STRIDE_SHIFT   0U
#define IPU_OUT_V_STRIDE_OUT_V_STRIDE_MASK    ((uint32_t)0xFFFFUL)
#define IPU_UV_OUT_STRIDE_UV_OUT_STRIDE_SHIFT 0U
#define IPU_UV_OUT_STRIDE_UV_OUT_STRIDE_MASK  ((uint32_t)0xFFFFUL)
/** @} */

/** @name IPU_REG_CTRL(0x064)
 *  @{ */
#define IPU_REG_CTRL_RD_ARB_RY_SHIFT      26U
#define IPU_REG_CTRL_RD_ARB_RY_MASK       ((uint32_t)(1UL << IPU_REG_CTRL_RD_ARB_RY_SHIFT))
#define IPU_REG_CTRL_OSD_BK_RY_SHIFT      25U
#define IPU_REG_CTRL_OSD_BK_RY_MASK       ((uint32_t)(1UL << IPU_REG_CTRL_OSD_BK_RY_SHIFT))
#define IPU_REG_CTRL_OSD_CH0_RY_SHIFT     21U
#define IPU_REG_CTRL_OSD_CH0_RY_MASK      ((uint32_t)(1UL << IPU_REG_CTRL_OSD_CH0_RY_SHIFT))
#define IPU_REG_CTRL_UV_STR_RY_SHIFT      20U
#define IPU_REG_CTRL_UV_STR_RY_MASK       ((uint32_t)(1UL << IPU_REG_CTRL_UV_STR_RY_SHIFT))
#define IPU_REG_CTRL_UV_D_RY_SHIFT        19U
#define IPU_REG_CTRL_UV_D_RY_MASK         ((uint32_t)(1UL << IPU_REG_CTRL_UV_D_RY_SHIFT))
#define IPU_REG_CTRL_V_STR_RY_SHIFT       18U
#define IPU_REG_CTRL_V_STR_RY_MASK        ((uint32_t)(1UL << IPU_REG_CTRL_V_STR_RY_SHIFT))
#define IPU_REG_CTRL_V_D_RY_SHIFT         17U
#define IPU_REG_CTRL_V_D_RY_MASK          ((uint32_t)(1UL << IPU_REG_CTRL_V_D_RY_SHIFT))
#define IPU_REG_CTRL_DSTR_RY_SHIFT        12U
#define IPU_REG_CTRL_DSTR_RY_MASK         ((uint32_t)(1UL << IPU_REG_CTRL_DSTR_RY_SHIFT))
#define IPU_REG_CTRL_CSTR_RY_SHIFT        10U
#define IPU_REG_CTRL_CSTR_RY_MASK         ((uint32_t)(1UL << IPU_REG_CTRL_CSTR_RY_SHIFT))
#define IPU_REG_CTRL_YSTR_RY_SHIFT        9U
#define IPU_REG_CTRL_YSTR_RY_MASK         ((uint32_t)(1UL << IPU_REG_CTRL_YSTR_RY_SHIFT))
#define IPU_REG_CTRL_IGS_RY_SHIFT         8U
#define IPU_REG_CTRL_IGS_RY_MASK          ((uint32_t)(1UL << IPU_REG_CTRL_IGS_RY_SHIFT))
#define IPU_REG_CTRL_DF_RY_SHIFT          7U
#define IPU_REG_CTRL_DF_RY_MASK           ((uint32_t)(1UL << IPU_REG_CTRL_DF_RY_SHIFT))
#define IPU_REG_CTRL_CTRL_RY_SHIFT        6U
#define IPU_REG_CTRL_CTRL_RY_MASK         ((uint32_t)(1UL << IPU_REG_CTRL_CTRL_RY_SHIFT))
#define IPU_REG_CTRL_D_RY_SHIFT           3U
#define IPU_REG_CTRL_D_RY_MASK            ((uint32_t)(1UL << IPU_REG_CTRL_D_RY_SHIFT))
#define IPU_REG_CTRL_V_RY_SHIFT           2U
#define IPU_REG_CTRL_V_RY_MASK            ((uint32_t)(1UL << IPU_REG_CTRL_V_RY_SHIFT))
#define IPU_REG_CTRL_U_RY_SHIFT           1U
#define IPU_REG_CTRL_U_RY_MASK            ((uint32_t)(1UL << IPU_REG_CTRL_U_RY_SHIFT))
#define IPU_REG_CTRL_Y_RY_SHIFT           0U
#define IPU_REG_CTRL_Y_RY_MASK            ((uint32_t)(1UL << IPU_REG_CTRL_Y_RY_SHIFT))

#define IPU_REG_CTRL_READY_MASK                                                                    \
    ((uint32_t)(IPU_REG_CTRL_OSD_BK_RY_MASK | IPU_REG_CTRL_RD_ARB_RY_MASK |                        \
                IPU_REG_CTRL_OSD_CH0_RY_MASK | IPU_REG_CTRL_UV_STR_RY_MASK |                       \
                IPU_REG_CTRL_UV_D_RY_MASK | IPU_REG_CTRL_V_STR_RY_MASK |                           \
                IPU_REG_CTRL_V_D_RY_MASK | IPU_REG_CTRL_DSTR_RY_MASK | IPU_REG_CTRL_CSTR_RY_MASK | \
                IPU_REG_CTRL_YSTR_RY_MASK | IPU_REG_CTRL_IGS_RY_MASK | IPU_REG_CTRL_DF_RY_MASK |   \
                IPU_REG_CTRL_CTRL_RY_MASK | IPU_REG_CTRL_D_RY_MASK | IPU_REG_CTRL_V_RY_MASK |      \
                IPU_REG_CTRL_U_RY_MASK | IPU_REG_CTRL_Y_RY_MASK))
/** @} */

/** @name IPU_TRIGGER(0x074)
 *  @{ */
#define IPU_TRIGGER_DEBUG_SEL_SHIFT    6U
#define IPU_TRIGGER_DEBUG_SEL_MASK     ((uint32_t)(0x7UL << IPU_TRIGGER_DEBUG_SEL_SHIFT))
#define IPU_TRIGGER_REFRESH_MODE_SHIFT 4U
#define IPU_TRIGGER_REFRESH_MODE_MASK  ((uint32_t)(1UL << IPU_TRIGGER_REFRESH_MODE_SHIFT))
#define IPU_TRIGGER_RESET_SHIFT        3U
#define IPU_TRIGGER_RESET_MASK         ((uint32_t)(1UL << IPU_TRIGGER_RESET_SHIFT))
#define IPU_TRIGGER_DPU_EN_SHIFT       2U
#define IPU_TRIGGER_DPU_EN_MASK        ((uint32_t)(1UL << IPU_TRIGGER_DPU_EN_SHIFT))
#define IPU_TRIGGER_STOP_SHIFT         1U
#define IPU_TRIGGER_STOP_MASK          ((uint32_t)(1UL << IPU_TRIGGER_STOP_SHIFT))
#define IPU_TRIGGER_RUN_SHIFT          0U
#define IPU_TRIGGER_RUN_MASK           ((uint32_t)(1UL << IPU_TRIGGER_RUN_SHIFT))
#define IPU_TRIGGER_CONFIG_MASK                                              \
    ((uint32_t)(IPU_TRIGGER_DEBUG_SEL_MASK | IPU_TRIGGER_REFRESH_MODE_MASK | \
                IPU_TRIGGER_DPU_EN_MASK))
/** @} */

/** @name Frame refresh mode field values
 *  @{
 */
enum {
    IPU_REFRESH_MODE_SINGLE_FRAME = 0U,
    IPU_REFRESH_MODE_CONTINUOUS   = 1U,
};
/** @} */

/** @name Output route field values
 *  @{
 */
enum {
    IPU_OUTPUT_ROUTE_PSRAM = 0U,
    IPU_OUTPUT_ROUTE_DPU   = 1U,
};
/** @} */

/** @name Debug signal select values
 *  @{
 */
enum {
    IPU_DEBUG_SELECT_CHANNEL_0    = 0U,
    IPU_DEBUG_SELECT_CHANNEL_1    = 1U,
    IPU_DEBUG_SELECT_CHANNEL_2    = 2U,
    IPU_DEBUG_SELECT_CHANNEL_3    = 3U,
    IPU_DEBUG_SELECT_BACKGROUND   = 4U,
    IPU_DEBUG_SELECT_DATA_CONTROL = 5U,
    IPU_DEBUG_SELECT_YUV_TO_NV    = 6U,
};
/** @} */

/** @name GLB_CTRL(0x07C)
 *  @{ */
#define IPU_GLB_CTRL_IRQ_EN_SHIFT 0U
#define IPU_GLB_CTRL_IRQ_EN_MASK  ((uint32_t)(1UL << IPU_GLB_CTRL_IRQ_EN_SHIFT))
/** @} */

/** @name OSD channel 0 stride registers (0x0C0, 0x0C8)
 *  @{ */
#define IPU_OSD_CH0_Y_STRIDE_SHIFT  0U
#define IPU_OSD_CH0_Y_STRIDE_MASK   ((uint32_t)0xFFFFUL)
#define IPU_OSD_CH0_UV_STRIDE_SHIFT 0U
#define IPU_OSD_CH0_UV_STRIDE_MASK  ((uint32_t)0xFFFFUL)
/** @} */

/** @name OSD_CH0_GS(0x0FC)
 *  @{ */
#define IPU_OSD_CH0_GS_WIDTH_SHIFT  16U
#define IPU_OSD_CH0_GS_WIDTH_MASK   ((uint32_t)(0xFFFFUL << IPU_OSD_CH0_GS_WIDTH_SHIFT))
#define IPU_OSD_CH0_GS_HEIGHT_SHIFT 0U
#define IPU_OSD_CH0_GS_HEIGHT_MASK  ((uint32_t)(0x1FFFUL << IPU_OSD_CH0_GS_HEIGHT_SHIFT))
/** @} */

/** @name OSD_CH0_POS(0x10C)
 *  @{ */
#define IPU_OSD_CH0_POS_X_SHIFT 16U
#define IPU_OSD_CH0_POS_X_MASK  ((uint32_t)(0xFFFFUL << IPU_OSD_CH0_POS_X_SHIFT))
#define IPU_OSD_CH0_POS_Y_SHIFT 0U
#define IPU_OSD_CH0_POS_Y_MASK  ((uint32_t)(0x1FFFUL << IPU_OSD_CH0_POS_Y_SHIFT))
/** @} */

/** @name OSD_CH0_PARA(0x11C)
 *  @{ */
#define IPU_OSD_CH0_PARA_PAD_SEL_SHIFT   29U
#define IPU_OSD_CH0_PARA_PAD_SEL_MASK    ((uint32_t)(1UL << IPU_OSD_CH0_PARA_PAD_SEL_SHIFT))
#define IPU_OSD_CH0_PARA_OSD_SEL_SHIFT   28U
#define IPU_OSD_CH0_PARA_OSD_SEL_MASK    ((uint32_t)(1UL << IPU_OSD_CH0_PARA_OSD_SEL_SHIFT))
#define IPU_OSD_CH0_PARA_CSC_CTL_SHIFT   24U
#define IPU_OSD_CH0_PARA_CSC_CTL_MASK    ((uint32_t)(0x3UL << IPU_OSD_CH0_PARA_CSC_CTL_SHIFT))
#define IPU_OSD_CH0_PARA_MASK_EN_SHIFT   23U
#define IPU_OSD_CH0_PARA_MASK_EN_MASK    ((uint32_t)(1UL << IPU_OSD_CH0_PARA_MASK_EN_SHIFT))
#define IPU_OSD_CH0_PARA_OSDM_SHIFT      19U
#define IPU_OSD_CH0_PARA_OSDM_MASK       ((uint32_t)(0xFUL << IPU_OSD_CH0_PARA_OSDM_SHIFT))
#define IPU_OSD_CH0_PARA_PREM_SHIFT      18U
#define IPU_OSD_CH0_PARA_PREM_MASK       ((uint32_t)(1UL << IPU_OSD_CH0_PARA_PREM_SHIFT))
#define IPU_OSD_CH0_PARA_ARGB_TYPE_SHIFT 14U
#define IPU_OSD_CH0_PARA_ARGB_TYPE_MASK  ((uint32_t)(0xFUL << IPU_OSD_CH0_PARA_ARGB_TYPE_SHIFT))
#define IPU_OSD_CH0_PARA_PIC_TYPE_SHIFT  11U
#define IPU_OSD_CH0_PARA_PIC_TYPE_MASK   ((uint32_t)(0x7UL << IPU_OSD_CH0_PARA_PIC_TYPE_SHIFT))
#define IPU_OSD_CH0_PARA_GLO_A_SHIFT     3U
#define IPU_OSD_CH0_PARA_GLO_A_MASK      ((uint32_t)(0xFFUL << IPU_OSD_CH0_PARA_GLO_A_SHIFT))
#define IPU_OSD_CH0_PARA_ALPHA_SEL_SHIFT 1U
#define IPU_OSD_CH0_PARA_ALPHA_SEL_MASK  ((uint32_t)(0x3UL << IPU_OSD_CH0_PARA_ALPHA_SEL_SHIFT))
#define IPU_OSD_CH0_PARA_CH0_EN_SHIFT    0U
#define IPU_OSD_CH0_PARA_CH0_EN_MASK     ((uint32_t)(1UL << IPU_OSD_CH0_PARA_CH0_EN_SHIFT))

#define IPU_OSD_CH0_PARA_VALID_MASK                                                \
    ((uint32_t)(IPU_OSD_CH0_PARA_PAD_SEL_MASK | IPU_OSD_CH0_PARA_OSD_SEL_MASK |    \
                IPU_OSD_CH0_PARA_CSC_CTL_MASK | IPU_OSD_CH0_PARA_MASK_EN_MASK |    \
                IPU_OSD_CH0_PARA_OSDM_MASK | IPU_OSD_CH0_PARA_PREM_MASK |          \
                IPU_OSD_CH0_PARA_ARGB_TYPE_MASK | IPU_OSD_CH0_PARA_PIC_TYPE_MASK | \
                IPU_OSD_CH0_PARA_GLO_A_MASK | IPU_OSD_CH0_PARA_ALPHA_SEL_MASK |    \
                IPU_OSD_CH0_PARA_CH0_EN_MASK))
/** @} */

/** @name OSD overlap-area layer select field values
 *  @{
 */
enum {
    IPU_OSD_LAYER_CHANNEL0_FOREGROUND   = 0U,
    IPU_OSD_LAYER_BACKGROUND_FOREGROUND = 1U,
};
/** @} */

/** @name OSD non-overlap-area padding select field values
 *  @{
 */
enum {
    IPU_OSD_PADDING_FOREGROUND = 0U,
    IPU_OSD_PADDING_BACKGROUND = 1U,
};
/** @} */

/** @name OSD CSC control field values
 *  @{
 */
enum {
    IPU_OSD_CSC_NONE       = 0U,
    IPU_OSD_CSC_YUV_TO_RGB = 1U,
    IPU_OSD_CSC_RGB_TO_YUV = 2U,
};
/** @} */

/** @name OSD Porter-Duff mode field values
 *  @{
 */
enum {
    IPU_OSD_MODE_SOURCE_OVER      = 0U,
    IPU_OSD_MODE_SOURCE           = 1U,
    IPU_OSD_MODE_DESTINATION      = 2U,
    IPU_OSD_MODE_CLEAR            = 3U,
    IPU_OSD_MODE_DESTINATION_OVER = 4U,
    IPU_OSD_MODE_SOURCE_IN        = 5U,
    IPU_OSD_MODE_DESTINATION_IN   = 6U,
    IPU_OSD_MODE_SOURCE_OUT       = 7U,
    IPU_OSD_MODE_DESTINATION_OUT  = 8U,
    IPU_OSD_MODE_SOURCE_ATOP      = 9U,
    IPU_OSD_MODE_DESTINATION_ATOP = 10U,
    IPU_OSD_MODE_XOR              = 11U,
};
/** @} */

/** @name OSD alpha select field values
 *  @{
 */
enum {
    IPU_OSD_ALPHA_SELECT_PIXEL        = 0U,
    IPU_OSD_ALPHA_SELECT_GLOBAL       = 1U,
    IPU_OSD_ALPHA_SELECT_PIXEL_GLOBAL = 2U,
};
/** @} */

/** @name OSD channel 0 picture type field values
 *  @{
 */
enum {
    IPU_OSD_CH0_PIC_TYPE_ARGB8888 = 0U,
    IPU_OSD_CH0_PIC_TYPE_RGB888   = 1U,
    IPU_OSD_CH0_PIC_TYPE_NV12     = 2U,
    IPU_OSD_CH0_PIC_TYPE_NV21     = 3U,
    IPU_OSD_CH0_PIC_TYPE_ARGB1555 = 4U,
    IPU_OSD_CH0_PIC_TYPE_2BIT     = 5U,
};
/** @} */

/** @name OSD_CH_BK_PARA(0x12C)
 *  @{ */
#define IPU_OSD_CH_BK_PARA_MASK_EN_SHIFT   19U
#define IPU_OSD_CH_BK_PARA_MASK_EN_MASK    ((uint32_t)(1UL << IPU_OSD_CH_BK_PARA_MASK_EN_SHIFT))
#define IPU_OSD_CH_BK_PARA_PREM_SHIFT      18U
#define IPU_OSD_CH_BK_PARA_PREM_MASK       ((uint32_t)(1UL << IPU_OSD_CH_BK_PARA_PREM_SHIFT))
#define IPU_OSD_CH_BK_PARA_ARGB_TYPE_SHIFT 14U
#define IPU_OSD_CH_BK_PARA_ARGB_TYPE_MASK  ((uint32_t)(0xFUL << IPU_OSD_CH_BK_PARA_ARGB_TYPE_SHIFT))
#define IPU_OSD_CH_BK_PARA_PIC_TYPE_SHIFT  11U
#define IPU_OSD_CH_BK_PARA_PIC_TYPE_MASK   ((uint32_t)(0x7UL << IPU_OSD_CH_BK_PARA_PIC_TYPE_SHIFT))
#define IPU_OSD_CH_BK_PARA_GLO_A_SHIFT     3U
#define IPU_OSD_CH_BK_PARA_GLO_A_MASK      ((uint32_t)(0xFFUL << IPU_OSD_CH_BK_PARA_GLO_A_SHIFT))
#define IPU_OSD_CH_BK_PARA_ALPHA_SEL_SHIFT 1U
#define IPU_OSD_CH_BK_PARA_ALPHA_SEL_MASK  ((uint32_t)(0x3UL << IPU_OSD_CH_BK_PARA_ALPHA_SEL_SHIFT))

#define IPU_OSD_CH_BK_PARA_VALID_MASK                                                  \
    ((uint32_t)(IPU_OSD_CH_BK_PARA_MASK_EN_MASK | IPU_OSD_CH_BK_PARA_PREM_MASK |       \
                IPU_OSD_CH_BK_PARA_ARGB_TYPE_MASK | IPU_OSD_CH_BK_PARA_PIC_TYPE_MASK | \
                IPU_OSD_CH_BK_PARA_GLO_A_MASK | IPU_OSD_CH_BK_PARA_ALPHA_SEL_MASK))
/** @} */

/** @name OSD background picture type field values
 *  @{
 */
enum {
    IPU_OSD_BACKGROUND_PIC_TYPE_ARGB8888 = 0U,
    IPU_OSD_BACKGROUND_PIC_TYPE_NV12     = 2U,
    IPU_OSD_BACKGROUND_PIC_TYPE_YUV422   = 4U,
};
/** @} */

/** @name CH0_CSC coefficient registers (0x148-0x15C)
 *  @{ */
#define IPU_CH0_CSC_COEF_WIDTH_MASK     0xFFFU
#define IPU_CH0_CSC_OFFSET_WIDTH_MASK   0xFFU
#define IPU_CH0_CSC_C0_C01_SHIFT        20U
#define IPU_CH0_CSC_C0_C01_MASK         ((uint32_t)(0xFFFUL << IPU_CH0_CSC_C0_C01_SHIFT))
#define IPU_CH0_CSC_C0_C00_SHIFT        0U
#define IPU_CH0_CSC_C0_C00_MASK         ((uint32_t)(0xFFFUL << IPU_CH0_CSC_C0_C00_SHIFT))
#define IPU_CH0_CSC_C1_C10_SHIFT        20U
#define IPU_CH0_CSC_C1_C10_MASK         ((uint32_t)(0xFFFUL << IPU_CH0_CSC_C1_C10_SHIFT))
#define IPU_CH0_CSC_C1_C02_SHIFT        0U
#define IPU_CH0_CSC_C1_C02_MASK         ((uint32_t)(0xFFFUL << IPU_CH0_CSC_C1_C02_SHIFT))
#define IPU_CH0_CSC_C2_C12_SHIFT        20U
#define IPU_CH0_CSC_C2_C12_MASK         ((uint32_t)(0xFFFUL << IPU_CH0_CSC_C2_C12_SHIFT))
#define IPU_CH0_CSC_C2_C11_SHIFT        0U
#define IPU_CH0_CSC_C2_C11_MASK         ((uint32_t)(0xFFFUL << IPU_CH0_CSC_C2_C11_SHIFT))
#define IPU_CH0_CSC_C3_C21_SHIFT        20U
#define IPU_CH0_CSC_C3_C21_MASK         ((uint32_t)(0xFFFUL << IPU_CH0_CSC_C3_C21_SHIFT))
#define IPU_CH0_CSC_C3_C20_SHIFT        0U
#define IPU_CH0_CSC_C3_C20_MASK         ((uint32_t)(0xFFFUL << IPU_CH0_CSC_C3_C20_SHIFT))
#define IPU_CH0_CSC_C4_C22_SHIFT        0U
#define IPU_CH0_CSC_C4_C22_MASK         ((uint32_t)(0xFFFUL << IPU_CH0_CSC_C4_C22_SHIFT))
#define IPU_CH0_CSC_OFFSET_CHROMA_SHIFT 16U
#define IPU_CH0_CSC_OFFSET_CHROMA_MASK  ((uint32_t)(0xFFUL << IPU_CH0_CSC_OFFSET_CHROMA_SHIFT))
#define IPU_CH0_CSC_OFFSET_LUMA_SHIFT   0U
#define IPU_CH0_CSC_OFFSET_LUMA_MASK    ((uint32_t)(0xFFUL << IPU_CH0_CSC_OFFSET_LUMA_SHIFT))

/** Default luma offset of the spec-recommended CSC coefficient sets. */
#define IPU_CSC_LUMA_OFFSET_DEFAULT   0x10U

/** Default chroma offset of the spec-recommended CSC coefficient sets. */
#define IPU_CSC_CHROMA_OFFSET_DEFAULT 0x80U
/** @} */

/** @name Recommended YUV-to-RGB CSC coefficients from the IPU specification
 *  @{
 */
#define IPU_CSC_YUV_TO_RGB_C00 0x4ADU
#define IPU_CSC_YUV_TO_RGB_C01 0x000U
#define IPU_CSC_YUV_TO_RGB_C02 0x669U
#define IPU_CSC_YUV_TO_RGB_C10 0x4ADU
#define IPU_CSC_YUV_TO_RGB_C11 0x193U
#define IPU_CSC_YUV_TO_RGB_C12 0x344U
#define IPU_CSC_YUV_TO_RGB_C20 0x4ADU
#define IPU_CSC_YUV_TO_RGB_C21 0x81AU
#define IPU_CSC_YUV_TO_RGB_C22 0x000U
/** @} */

/** @name Recommended RGB-to-YUV CSC coefficients from the IPU specification
 *  @{
 */
#define IPU_CSC_RGB_TO_YUV_C00 0x106U
#define IPU_CSC_RGB_TO_YUV_C01 0x202U
#define IPU_CSC_RGB_TO_YUV_C02 0x064U
#define IPU_CSC_RGB_TO_YUV_C10 0x097U
#define IPU_CSC_RGB_TO_YUV_C11 0x129U
#define IPU_CSC_RGB_TO_YUV_C12 0x1C0U
#define IPU_CSC_RGB_TO_YUV_C20 0x1C0U
#define IPU_CSC_RGB_TO_YUV_C21 0x177U
#define IPU_CSC_RGB_TO_YUV_C22 0x049U
/** @} */

/** @name RD_ARB_CTL(0x1A8)
 *  @{ */
#define IPU_RD_ARB_CTL_CH1_PRIO_SHIFT 4U
#define IPU_RD_ARB_CTL_CH1_PRIO_MASK  ((uint32_t)(0x7UL << IPU_RD_ARB_CTL_CH1_PRIO_SHIFT))
#define IPU_RD_ARB_CTL_CH0_PRIO_SHIFT 1U
#define IPU_RD_ARB_CTL_CH0_PRIO_MASK  ((uint32_t)(0x7UL << IPU_RD_ARB_CTL_CH0_PRIO_SHIFT))
#define IPU_RD_ARB_CTL_ARB_MODE_SHIFT 0U
#define IPU_RD_ARB_CTL_ARB_MODE_MASK  ((uint32_t)(1UL << IPU_RD_ARB_CTL_ARB_MODE_SHIFT))
/** @} */

/** @name Read arbiter mode field values
 *  @{
 */
enum {
    IPU_READ_ARBITER_MODE_FIXED_PRIORITY = 0U,
    IPU_READ_ARBITER_MODE_ROUND_ROBIN    = 1U,
};
/** @} */

/** @name Read arbiter priority field values
 *  @{
 */
enum {
    IPU_READ_ARBITER_PRIORITY_HIGH = 0U,
    IPU_READ_ARBITER_PRIORITY_LOW  = 1U,
};
/** @} */

/** @name BUFF_STATE(0x1D0)
 *  @{ */
#define IPU_BUFF_STATE_CH0_BUFF1_STATE_SHIFT 12U
#define IPU_BUFF_STATE_CH0_BUFF1_STATE_MASK \
    ((uint32_t)(1UL << IPU_BUFF_STATE_CH0_BUFF1_STATE_SHIFT))
#define IPU_BUFF_STATE_CH0_BUFF0_STATE_SHIFT 8U
#define IPU_BUFF_STATE_CH0_BUFF0_STATE_MASK \
    ((uint32_t)(1UL << IPU_BUFF_STATE_CH0_BUFF0_STATE_SHIFT))
#define IPU_BUFF_STATE_BK_BUFF1_STATE_SHIFT 4U
#define IPU_BUFF_STATE_BK_BUFF1_STATE_MASK  ((uint32_t)(1UL << IPU_BUFF_STATE_BK_BUFF1_STATE_SHIFT))
#define IPU_BUFF_STATE_BK_BUFF0_STATE_SHIFT 0U
#define IPU_BUFF_STATE_BK_BUFF0_STATE_MASK  ((uint32_t)(1UL << IPU_BUFF_STATE_BK_BUFF0_STATE_SHIFT))

#define IPU_BUFF_STATE_READY_MASK                                                           \
    ((uint32_t)(IPU_BUFF_STATE_CH0_BUFF1_STATE_MASK | IPU_BUFF_STATE_CH0_BUFF0_STATE_MASK | \
                IPU_BUFF_STATE_BK_BUFF1_STATE_MASK | IPU_BUFF_STATE_BK_BUFF0_STATE_MASK))
/** @} */

/** @name 2BIT_BIT_1/2BIT_BIT_0 registers (0x1F4, 0x1F8)
 *  @{ */
#define IPU_2BIT_ALPHA_SHIFT 24U
#define IPU_2BIT_ALPHA_MASK  ((uint32_t)(0xFFUL << IPU_2BIT_ALPHA_SHIFT))
#define IPU_2BIT_COLOR_SHIFT 0U
#define IPU_2BIT_COLOR_MASK  ((uint32_t)(0xFFFFFFUL << IPU_2BIT_COLOR_SHIFT))
/** @} */

/** @name 2BIT_MASK(0x1FC)
 *  @{ */
#define IPU_2BIT_MASK_SHIFT 0U
#define IPU_2BIT_MASK_MASK  ((uint32_t)(1UL << IPU_2BIT_MASK_SHIFT))
/** @} */

#ifdef __cplusplus
}
#endif

#endif /* G32S10_IPU_REGS_H */
