/**
 * @file vic_regs.h
 * @brief G32S10 VIC base addresses, register layout, and helpers.
 */
#ifndef G32S10_VIC_REGS_H
#define G32S10_VIC_REGS_H

#include "base.h"
#include "im_reg.h"
#include "im_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief VIC register base offset inside ISP. */
#define ISP_VIC_BASE_OFFSET 0xD000U

/**
 * @brief G32S10 VIC register layout.
 * @note VIC receives DVP, BT656, or MIPI CSI input, normalizes timing and
 *       format, then routes the captured stream to the downstream pipeline.
 */
struct vic_regs {
    uint32_t reserved_0[4];             /**< 0xD000-0xD00C Reserved. */
    __IO uint32_t ctrl;                 /**< 0xD010 Start, reset, and update control. */
    __IO uint32_t res;                  /**< 0xD014 Output resolution. */
    __IO uint32_t frm_ecc;              /**< 0xD018 Frame-done behavior. */
    __IO uint32_t in_intf;              /**< 0xD01C Input interface selector. */
    __IO uint32_t in_dvp;               /**< 0xD020 DVP/BT656 input configuration. */
    __IO uint32_t in_csi_fmt;           /**< 0xD024 MIPI CSI pixel format. */
    __IO uint32_t in_hor_para0;         /**< 0xD028 Horizontal active/front blank. */
    __IO uint32_t in_hor_para1;         /**< 0xD02C Horizontal back blank. */
    __IO uint32_t in_ver_para0;         /**< 0xD030 BT601 vertical parameter 0. */
    __IO uint32_t in_ver_para1;         /**< 0xD034 BT601 vertical parameter 1. */
    __IO uint32_t in_ver_para2;         /**< 0xD038 BT601 vertical parameter 2. */
    __IO uint32_t in_ver_para3;         /**< 0xD03C DVP vertical blank. */
    __IO uint32_t bf_bar_ctrl;          /**< 0xD040 Before-input colorbar control. */
    __IO uint32_t bf_bar_blank;         /**< 0xD044 Before-input colorbar blanking. */
    uint32_t reserved_1[2];             /**< 0xD048-0xD04C Reserved. */
    __IO uint32_t pck_mask;             /**< 0xD050 DVP/BT656 SAV/EAV check mask. */
    uint32_t reserved_2[3];             /**< 0xD054-0xD05C Reserved. */
    __IO uint32_t vld_line_sav;         /**< 0xD060 Sony mode line SAV code. */
    __IO uint32_t vld_line_eav;         /**< 0xD064 Sony mode line EAV code. */
    uint32_t reserved_3[2];             /**< 0xD068-0xD06C Reserved. */
    __IO uint32_t vld_frm_sav;          /**< 0xD070 Valid frame height. */
    __IO uint32_t vld_frm_eav;          /**< 0xD074 Valid frame width. */
    uint32_t reserved_4[2];             /**< 0xD078-0xD07C Reserved. */
    __IO uint32_t dvp_clk_sel;          /**< 0xD080 DVP sample clock edge selector. */
    uint32_t reserved_5[2];             /**< 0xD084-0xD088 Reserved. */
    __I  uint32_t w_state;              /**< 0xD08C VIC output state machine. */
    __I  uint32_t vc_control_ch0_pix;   /**< 0xD090 Current channel 0 pixel. */
    uint32_t reserved_6[3];             /**< 0xD094-0xD09C Reserved. */
    __I  uint32_t vc_control_ch0_line;  /**< 0xD0A0 Current channel 0 line. */
    uint32_t reserved_7[7];             /**< 0xD0A4-0xD0BC Reserved. */
    __IO uint32_t color_bar[8];         /**< 0xD0C0-0xD0DC Y/Cb/Cr colorbar values. */
    __IO uint32_t color_bar2[8];        /**< 0xD0E0-0xD0FC second Y/Cb/Cr colorbar values. */
    __IO uint32_t mipi_all_width_4byte; /**< 0xD100 MIPI line width in 4-byte words. */
    __IO uint32_t mipi_vcrop_del01;     /**< 0xD104 MIPI vertical crop. */
    uint32_t reserved_8[1];             /**< 0xD108 Reserved. */
    __IO uint32_t mipi_sensor_control;  /**< 0xD10C MIPI sensor control. */
    __IO uint32_t mipi_hcrop_ch0;       /**< 0xD110 MIPI channel 0 horizontal crop. */
    uint32_t reserved_9[36];            /**< 0xD114-0xD1A0 Reserved. */
    __IO uint32_t vc_control_delay;     /**< 0xD1A4 Output valid data delay. */
    __IO uint32_t vc_control_route;     /**< 0xD1A8 Output route selector. */
    uint32_t reserved_10[1];            /**< 0xD1AC Reserved. */
    __IO uint32_t vc_control_delay_blk; /**< 0xD1B0 Frame-end delay. */
    uint32_t reserved_11[11];           /**< 0xD1B4-0xD1DC Reserved. */
    __I  uint32_t int_sta;              /**< 0xD1E0 Interrupt status. */
    uint32_t reserved_12[1];            /**< 0xD1E4 Reserved. */
    __IO uint32_t int_mask;             /**< 0xD1E8 Interrupt mask. */
    uint32_t reserved_13[1];            /**< 0xD1EC Reserved. */
    __O  uint32_t int_clr;              /**< 0xD1F0 Interrupt clear. */
    uint32_t reserved_14[1];            /**< 0xD1F4 Reserved. */
};

/** @brief VIC register block type. */
typedef struct vic_regs vic_regs_t;

/**
 * @brief CTRL (0xD010) VIC control masks.
 * @note START gates the capture path, REG_EN commits pending configuration,
 *       and RST resets VIC internal registers after the VIC bus is safe.
 */
#define VIC_CTRL_START_SHIFT             0U
#define VIC_CTRL_START_MASK              ((uint32_t)(1UL << VIC_CTRL_START_SHIFT))
#define VIC_CTRL_REG_EN_SHIFT            1U
#define VIC_CTRL_REG_EN_MASK             ((uint32_t)(1UL << VIC_CTRL_REG_EN_SHIFT))
#define VIC_CTRL_RST_SHIFT               2U
#define VIC_CTRL_RST_MASK                ((uint32_t)(1UL << VIC_CTRL_RST_SHIFT))

/**
 * @brief RES (0xD014) output resolution masks.
 * @note RES packs vertical size in bits 15:0 and horizontal size in bits 31:16.
 */
#define VIC_RES_V_SHIFT                  0U
#define VIC_RES_V_MASK                   ((uint32_t)(0xFFFFUL << VIC_RES_V_SHIFT))
#define VIC_RES_H_SHIFT                  16U
#define VIC_RES_H_MASK                   ((uint32_t)(0xFFFFUL << VIC_RES_H_SHIFT))

/**
 * @brief IN_INTF (0xD01C) input interface selector masks.
 * @note INTF_SEL selects DVP, BT656, MIPI CSI, or other hardware-supported
 *       input sources.
 */
#define VIC_INTF_SEL_SHIFT               0U
#define VIC_INTF_SEL_MASK                ((uint32_t)(0x7UL << VIC_INTF_SEL_SHIFT))

/**
 * @brief IN_DVP (0xD020) DVP and BT656 input configuration masks.
 * @note These fields describe sync polarity, scan mode, YUV order, bus width,
 *       data format, and optional consistency checks for parallel input.
 */
#define VIC_DVP_VSYNC_POL_SHIFT          0U
#define VIC_DVP_VSYNC_POL_MASK           ((uint32_t)(1UL << VIC_DVP_VSYNC_POL_SHIFT))
#define VIC_DVP_HSYNC_POL_SHIFT          1U
#define VIC_DVP_HSYNC_POL_MASK           ((uint32_t)(1UL << VIC_DVP_HSYNC_POL_SHIFT))
#define VIC_DVP_INTERLACE_SHIFT          2U
#define VIC_DVP_INTERLACE_MASK           ((uint32_t)(1UL << VIC_DVP_INTERLACE_SHIFT))
#define VIC_DVP_FIELD_SHIFT              3U
#define VIC_DVP_FIELD_MASK               ((uint32_t)(1UL << VIC_DVP_FIELD_SHIFT))
#define VIC_DVP_YUV_SHIFT                4U
#define VIC_DVP_YUV_MASK                 ((uint32_t)(0x3UL << VIC_DVP_YUV_SHIFT))
#define VIC_DVP_BT_SYNC_SHIFT            10U
#define VIC_DVP_BT_SYNC_MASK             ((uint32_t)(1UL << VIC_DVP_BT_SYNC_SHIFT))
#define VIC_DVP_BT_WIDTH_SHIFT           11U
#define VIC_DVP_BT_WIDTH_MASK            ((uint32_t)(1UL << VIC_DVP_BT_WIDTH_SHIFT))
#define VIC_DVP_MODE_SHIFT               15U
#define VIC_DVP_MODE_MASK                ((uint32_t)(0x3UL << VIC_DVP_MODE_SHIFT))
#define VIC_DVP_FMT_SHIFT                17U
#define VIC_DVP_FMT_MASK                 ((uint32_t)(0x7UL << VIC_DVP_FMT_SHIFT))
#define VIC_DVP_RAW_ALIGN_SHIFT          20U
#define VIC_DVP_RAW_ALIGN_MASK           ((uint32_t)(1UL << VIC_DVP_RAW_ALIGN_SHIFT))
#define VIC_DVP_BUS_SHIFT                24U
#define VIC_DVP_BUS_MASK                 ((uint32_t)(0xFUL << VIC_DVP_BUS_SHIFT))
#define VIC_DVP_IMG_CHK_SHIFT            28U
#define VIC_DVP_IMG_CHK_MASK             ((uint32_t)(1UL << VIC_DVP_IMG_CHK_SHIFT))
#define VIC_DVP_HCOMP_SHIFT              31U
#define VIC_DVP_HCOMP_MASK               ((uint32_t)(1UL << VIC_DVP_HCOMP_SHIFT))

/**
 * @brief IN_CSI_FMT (0xD024) MIPI CSI input format masks.
 * @note CSI_FMT selects the pixel format decoded from the CSI input stream.
 */
#define VIC_CSI_FMT_SHIFT                0U
#define VIC_CSI_FMT_MASK                 ((uint32_t)(0x3FUL << VIC_CSI_FMT_SHIFT))

/**
 * @brief IN_HOR_PARA0 (0xD028) and IN_HOR_PARA1 (0xD02C) horizontal timing masks.
 * @note HACT is the active horizontal width, HFB is front blank, and HBB is
 *       back blank.
 */
#define VIC_HOR_HACT_SHIFT               0U
#define VIC_HOR_HACT_MASK                ((uint32_t)(0xFFFFUL << VIC_HOR_HACT_SHIFT))
#define VIC_HOR_HFB_SHIFT                16U
#define VIC_HOR_HFB_MASK                 ((uint32_t)(0xFFFFUL << VIC_HOR_HFB_SHIFT))
#define VIC_HOR_HBB_SHIFT                0U
#define VIC_HOR_HBB_MASK                 ((uint32_t)(0xFFFFUL << VIC_HOR_HBB_SHIFT))

/**
 * @brief IN_VER_PARA3 (0xD03C) DVP vertical blank masks.
 * @note VBLANK occupies the full IN_VER_PARA3 register.
 */
#define VIC_DVP_VBLANK_SHIFT             0U
#define VIC_DVP_VBLANK_MASK              ((uint32_t)(0xFFFFFFFFUL << VIC_DVP_VBLANK_SHIFT))

/**
 * @brief VIC_BF_BAR_CTRL (0xD040) before-input colorbar control masks.
 * @note BF colorbar is valid only for DVP/BT modes. COLOR_BAR_EN replaces
 *       hsync, vsync, and data with the internal generator. REPLACE_EN only
 *       replaces DVP data.
 */
#define VIC_BF_BAR_COLOR_EN_SHIFT        31U
#define VIC_BF_BAR_COLOR_EN_MASK         ((uint32_t)(1UL << VIC_BF_BAR_COLOR_EN_SHIFT))
#define VIC_BF_BAR_REPLACE_EN_SHIFT      30U
#define VIC_BF_BAR_REPLACE_EN_MASK       ((uint32_t)(1UL << VIC_BF_BAR_REPLACE_EN_SHIFT))
#define VIC_BF_BAR_FRAME_INFINITE_SHIFT  15U
#define VIC_BF_BAR_FRAME_INFINITE_MASK   ((uint32_t)(1UL << VIC_BF_BAR_FRAME_INFINITE_SHIFT))
#define VIC_BF_BAR_FRAME_NUM_SHIFT       0U
#define VIC_BF_BAR_FRAME_NUM_MASK        ((uint32_t)(0x7FFFUL << VIC_BF_BAR_FRAME_NUM_SHIFT))

/**
 * @brief VIC_BF_BAR_BLANK (0xD044) before-input colorbar blanking masks.
 */
#define VIC_BF_BAR_HBLANK_SHIFT          16U
#define VIC_BF_BAR_HBLANK_MASK           ((uint32_t)(0xFFFFUL << VIC_BF_BAR_HBLANK_SHIFT))
#define VIC_BF_BAR_VBLANK_SHIFT          0U
#define VIC_BF_BAR_VBLANK_MASK           ((uint32_t)(0xFFFFUL << VIC_BF_BAR_VBLANK_SHIFT))

/**
 * @brief PCK_MASK (0xD050) DVP/BT656 packet check masks.
 * @note PCK selects which SAV/EAV bits participate in packet checking.
 */
#define VIC_PCK_SHIFT                    0U
#define VIC_PCK_MASK                     ((uint32_t)(0xFFFFUL << VIC_PCK_SHIFT))

/**
 * @brief VLD_LINE_SAV (0xD060), VLD_LINE_EAV (0xD064), VLD_FRM_SAV (0xD070),
 *        and VLD_FRM_EAV (0xD074) valid-code and valid-frame masks.
 * @note Sony mode uses SAV/EAV code registers, while valid-frame registers
 *       hold active height and width limits.
 */
#define VIC_VLD_LINE_SAV_SHIFT           0U
#define VIC_VLD_LINE_SAV_MASK            ((uint32_t)(0xFFFFFFUL << VIC_VLD_LINE_SAV_SHIFT))
#define VIC_VLD_LINE_EAV_SHIFT           0U
#define VIC_VLD_LINE_EAV_MASK            ((uint32_t)(0xFFFFFFUL << VIC_VLD_LINE_EAV_SHIFT))
#define VIC_VLD_FRM_H_SHIFT              0U
#define VIC_VLD_FRM_H_MASK               ((uint32_t)(0xFFFFFFUL << VIC_VLD_FRM_H_SHIFT))
#define VIC_VLD_FRM_W_SHIFT              0U
#define VIC_VLD_FRM_W_MASK               ((uint32_t)(0xFFFFFFUL << VIC_VLD_FRM_W_SHIFT))

/**
 * @brief DVP_CLK_SEL (0xD080) DVP clock sampling masks.
 * @note CLK_EDGE selects which DVP clock edge samples input data.
 */
#define VIC_DVP_CLK_EDGE_SHIFT           0U
#define VIC_DVP_CLK_EDGE_MASK            ((uint32_t)(1UL << VIC_DVP_CLK_EDGE_SHIFT))

/**
 * @brief W_STATE (0xD08C) VIC work-state masks.
 * @note STATE reports the capture/output state machine.
 */
#define VIC_STATE_SHIFT                  0U
#define VIC_STATE_MASK                   ((uint32_t)(0x7FUL << VIC_STATE_SHIFT))

/**
 * @brief VC_CONTROL_CH0_PIX (0xD090) and VC_CONTROL_CH0_LINE (0xD0A0) masks.
 * @note CUR_PIX and CUR_LINE report the current channel 0 pixel and line.
 */
#define VIC_CUR_PIX_SHIFT                0U
#define VIC_CUR_PIX_MASK                 ((uint32_t)(0xFFFFUL << VIC_CUR_PIX_SHIFT))
#define VIC_CUR_LINE_SHIFT               0U
#define VIC_CUR_LINE_MASK                ((uint32_t)(0xFFFFUL << VIC_CUR_LINE_SHIFT))

/**
 * @brief VIC colorbar value registers (0xD0C0-0xD0FC) masks.
 * @note Each entry stores one YCbCr color as Y[23:16], Cb[15:8], Cr[7:0].
 */
#define VIC_COLOR_BAR_COUNT              8U
#define VIC_COLOR_Y_SHIFT                16U
#define VIC_COLOR_Y_MASK                 ((uint32_t)(0xFFUL << VIC_COLOR_Y_SHIFT))
#define VIC_COLOR_CB_SHIFT               8U
#define VIC_COLOR_CB_MASK                ((uint32_t)(0xFFUL << VIC_COLOR_CB_SHIFT))
#define VIC_COLOR_CR_SHIFT               0U
#define VIC_COLOR_CR_MASK                ((uint32_t)(0xFFUL << VIC_COLOR_CR_SHIFT))

/**
 * @brief MIPI_ALL_WIDTH_4BYTE (0xD100) MIPI line width masks.
 * @note WIDTH4 stores the MIPI line width in 4-byte words.
 */
#define VIC_MIPI_WIDTH4_SHIFT            0U
#define VIC_MIPI_WIDTH4_MASK             ((uint32_t)(0xFFFFUL << VIC_MIPI_WIDTH4_SHIFT))

/**
 * @brief MIPI_VCROP_DEL01 (0xD104) MIPI vertical crop masks.
 * @note VCROP selects the number of leading lines removed from the MIPI input.
 */
#define VIC_MIPI_VCROP_SHIFT             0U
#define VIC_MIPI_VCROP_MASK              ((uint32_t)(0xFFFFUL << VIC_MIPI_VCROP_SHIFT))

/**
 * @brief MIPI_SENSOR_CONTROL (0xD10C) MIPI sensor control masks.
 * @note These fields control sensor frame mode, start delay, data-type check,
 *       start channel, sync mode, and horizontal/vertical compare checks.
 */
#define VIC_MIPI_CTRL_FRAME_SHIFT        4U
#define VIC_MIPI_CTRL_FRAME_MASK         ((uint32_t)(0x3UL << VIC_MIPI_CTRL_FRAME_SHIFT))
#define VIC_MIPI_CTRL_START_DELAY_SHIFT  8U
#define VIC_MIPI_CTRL_START_DELAY_MASK   ((uint32_t)(0xFUL << VIC_MIPI_CTRL_START_DELAY_SHIFT))
#define VIC_MIPI_CTRL_DT_SHIFT           12U
#define VIC_MIPI_CTRL_DT_MASK            ((uint32_t)(0x3FUL << VIC_MIPI_CTRL_DT_SHIFT))
#define VIC_MIPI_CTRL_DT_EN_SHIFT        18U
#define VIC_MIPI_CTRL_DT_EN_MASK         ((uint32_t)(1UL << VIC_MIPI_CTRL_DT_EN_SHIFT))
#define VIC_MIPI_CTRL_START_CH_SHIFT     20U
#define VIC_MIPI_CTRL_START_CH_MASK      ((uint32_t)(0x3UL << VIC_MIPI_CTRL_START_CH_SHIFT))
#define VIC_MIPI_CTRL_SYNC_SHIFT         22U
#define VIC_MIPI_CTRL_SYNC_MASK          ((uint32_t)(1UL << VIC_MIPI_CTRL_SYNC_SHIFT))
#define VIC_MIPI_CTRL_HCOMP_SHIFT        23U
#define VIC_MIPI_CTRL_HCOMP_MASK         ((uint32_t)(1UL << VIC_MIPI_CTRL_HCOMP_SHIFT))
#define VIC_MIPI_CTRL_VCOMP_SHIFT        24U
#define VIC_MIPI_CTRL_VCOMP_MASK         ((uint32_t)(1UL << VIC_MIPI_CTRL_VCOMP_SHIFT))

/**
 * @brief MIPI_HCROP_CH0 (0xD110) MIPI horizontal crop masks.
 * @note HCROP_START selects the first kept pixel and HCROP_WIDTH selects the
 *       retained width for channel 0.
 */
#define VIC_MIPI_HCROP_START_SHIFT       0U
#define VIC_MIPI_HCROP_START_MASK         ((uint32_t)(0xFFFFUL << VIC_MIPI_HCROP_START_SHIFT))
#define VIC_MIPI_HCROP_WIDTH_SHIFT       16U
#define VIC_MIPI_HCROP_WIDTH_MASK         ((uint32_t)(0xFFFFUL << VIC_MIPI_HCROP_WIDTH_SHIFT))

/**
 * @brief VC_CONTROL_DELAY (0xD1A4) output valid-data delay masks.
 * @note Vertical and horizontal delay values are packed into VC_CONTROL_DELAY.
 */
#define VIC_VC_DELAY_V_SHIFT             0U
#define VIC_VC_DELAY_V_MASK              ((uint32_t)(0xFFFFUL << VIC_VC_DELAY_V_SHIFT))
#define VIC_VC_DELAY_H_SHIFT             16U
#define VIC_VC_DELAY_H_MASK              ((uint32_t)(0xFFFFUL << VIC_VC_DELAY_H_SHIFT))

/**
 * @brief VC_CONTROL_ROUTE (0xD1A8) output route masks.
 * @note ROUTE selects the downstream receiver for VIC output.
 */
#define VIC_VC_ROUTE_SHIFT               0U
#define VIC_VC_ROUTE_MASK                ((uint32_t)(0x7UL << VIC_VC_ROUTE_SHIFT))

/**
 * @brief VC_CONTROL_DELAY_BLK (0xD1B0) frame-end delay masks.
 * @note FEND_DELAY extends the delay after frame end before the next output
 *       phase.
 */
#define VIC_VC_FEND_DELAY_SHIFT          0U
#define VIC_VC_FEND_DELAY_MASK           ((uint32_t)(0xFFFFUL << VIC_VC_FEND_DELAY_SHIFT))

/**
 * @brief INT_STA (0xD1E0), INT_MASK (0xD1E8), and INT_CLR (0xD1F0) masks.
 * @note These masks are shared by INT_STA, INT_MASK, and INT_CLR.
 */
#define VIC_IRQ_FRAME_DONE_SHIFT         0U
#define VIC_IRQ_FRAME_DONE_MASK          ((uint32_t)(1UL << VIC_IRQ_FRAME_DONE_SHIFT))
#define VIC_IRQ_FRAME_START_SHIFT        4U
#define VIC_IRQ_FRAME_START_MASK         ((uint32_t)(1UL << VIC_IRQ_FRAME_START_SHIFT))
#define VIC_IRQ_FRAME_RST_SHIFT          8U
#define VIC_IRQ_FRAME_RST_MASK           ((uint32_t)(1UL << VIC_IRQ_FRAME_RST_SHIFT))
#define VIC_IRQ_ASFIFO_OVF_SHIFT         9U
#define VIC_IRQ_ASFIFO_OVF_MASK          ((uint32_t)(1UL << VIC_IRQ_ASFIFO_OVF_SHIFT))
#define VIC_IRQ_HOR_ERR_SHIFT            10U
#define VIC_IRQ_HOR_ERR_MASK             ((uint32_t)(1UL << VIC_IRQ_HOR_ERR_SHIFT))
#define VIC_IRQ_VER_ERR_SHIFT            14U
#define VIC_IRQ_VER_ERR_MASK             ((uint32_t)(1UL << VIC_IRQ_VER_ERR_SHIFT))
#define VIC_IRQ_HVF_ERR_SHIFT            18U
#define VIC_IRQ_HVF_ERR_MASK             ((uint32_t)(1UL << VIC_IRQ_HVF_ERR_SHIFT))
#define VIC_IRQ_DVP_HCOMP_ERR_SHIFT      19U
#define VIC_IRQ_DVP_HCOMP_ERR_MASK       ((uint32_t)(1UL << VIC_IRQ_DVP_HCOMP_ERR_SHIFT))
#define VIC_IRQ_IMAGE_OVF_SHIFT          22U
#define VIC_IRQ_IMAGE_OVF_MASK           ((uint32_t)(1UL << VIC_IRQ_IMAGE_OVF_SHIFT))
#define VIC_IRQ_MIPI_HCOMP_ERR_SHIFT     24U
#define VIC_IRQ_MIPI_HCOMP_ERR_MASK      ((uint32_t)(1UL << VIC_IRQ_MIPI_HCOMP_ERR_SHIFT))
#define VIC_IRQ_MIPI_VCOMP_ERR_SHIFT     28U
#define VIC_IRQ_MIPI_VCOMP_ERR_MASK      ((uint32_t)(1UL << VIC_IRQ_MIPI_VCOMP_ERR_SHIFT))

#ifdef __cplusplus
}
#endif

#endif /* G32S10_VIC_REGS_H */
