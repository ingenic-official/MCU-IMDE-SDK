/**
 * @file dsi_regs.h
 * @brief G32S10 MIPI DSI host register layout.
 */
#ifndef G32S10_DSI_REGS_H
#define G32S10_DSI_REGS_H

#include "base.h"
#include "im_reg.h"
#include "im_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief G32S10 MIPI DSI host register layout.
 */
struct dsi_regs {
    __I uint32_t version;            /**< 0x000 DSI host version. */
    __IO uint32_t pwr_up;            /**< 0x004 Power control. */
    __IO uint32_t clkmgr_cfg;        /**< 0x008 Clock manager config. */
    __IO uint32_t dpi_vcid;          /**< 0x00C DPI virtual channel ID. */
    __IO uint32_t dpi_color_coding;  /**< 0x010 DPI color coding. */
    __IO uint32_t dpi_cfg_pol;       /**< 0x014 DPI signal polarity. */
    __IO uint32_t dpi_lp_cmd_tim;    /**< 0x018 DPI low-power command timing. */
    uint32_t reserved_0[4];          /**< 0x01C-0x028 Reserved. */
    __IO uint32_t pckhdl_cfg;        /**< 0x02C Packet handler config. */
    __IO uint32_t gen_vcid;          /**< 0x030 Generic virtual channel ID. */
    __IO uint32_t mode_cfg;          /**< 0x034 Command/video mode select. */
    __IO uint32_t vid_mode_cfg;      /**< 0x038 Video mode config. */
    __IO uint32_t vid_pkt_size;      /**< 0x03C Video packet size. */
    __IO uint32_t vid_num_chunks;    /**< 0x040 Video chunk count. */
    __IO uint32_t vid_null_size;     /**< 0x044 Video null packet size. */
    __IO uint32_t vid_hsa_time;      /**< 0x048 Video HSA time. */
    __IO uint32_t vid_hbp_time;      /**< 0x04C Video HBP time. */
    __IO uint32_t vid_hline_time;    /**< 0x050 Video line time. */
    __IO uint32_t vid_vsa_lines;     /**< 0x054 Video VSA lines. */
    __IO uint32_t vid_vbp_lines;     /**< 0x058 Video VBP lines. */
    __IO uint32_t vid_vfp_lines;     /**< 0x05C Video VFP lines. */
    __IO uint32_t vid_vactive_lines; /**< 0x060 Video active lines. */
    __IO uint32_t edpi_cmd_size;     /**< 0x064 EDPI allowed command size. */
    __IO uint32_t cmd_mode_cfg;      /**< 0x068 Command mode config. */
    __O uint32_t gen_hdr;            /**< 0x06C Generic packet header. */
    __IO uint32_t gen_pld_data;      /**< 0x070 Generic payload data. */
    __I uint32_t cmd_pkt_status;     /**< 0x074 Command packet status. */
    __IO uint32_t to_cnt_cfg;        /**< 0x078 Timeout counter config. */
    __IO uint32_t hs_rd_to_cnt;      /**< 0x07C HS read timeout counter. */
    __IO uint32_t lp_rd_to_cnt;      /**< 0x080 LP read timeout counter. */
    __IO uint32_t hs_wr_to_cnt;      /**< 0x084 HS write timeout counter. */
    __IO uint32_t lp_wr_to_cnt;      /**< 0x088 LP write timeout counter. */
    __IO uint32_t bta_to_cnt;        /**< 0x08C BTA timeout counter. */
    __IO uint32_t sdf_3d;            /**< 0x090 3D control. */
    __IO uint32_t lpclk_ctrl;        /**< 0x094 Low-power clock control. */
    __IO uint32_t phy_tmr_lpclk_cfg; /**< 0x098 PHY LP clock timing. */
    __IO uint32_t phy_tmr_cfg;       /**< 0x09C PHY timing. */
    __IO uint32_t phy_rstz;          /**< 0x0A0 PHY reset control. */
    __IO uint32_t phy_if_cfg;        /**< 0x0A4 PHY interface config. */
    __IO uint32_t phy_ulps_ctrl;     /**< 0x0A8 PHY ULPS control. */
    __IO uint32_t phy_tx_triggers;   /**< 0x0AC PHY TX triggers. */
    __I uint32_t phy_status;         /**< 0x0B0 PHY status. */
    __IO uint32_t phy_tst_ctrl0;     /**< 0x0B4 PHY test control 0. */
    __IO uint32_t phy_tst_ctrl1;     /**< 0x0B8 PHY test control 1. */
    __I uint32_t int_st0;            /**< 0x0BC Interrupt status group 0. */
    __I uint32_t int_st1;            /**< 0x0C0 Interrupt status group 1. */
    __IO uint32_t int_msk0;          /**< 0x0C4 Interrupt mask group 0. */
    __IO uint32_t int_msk1;          /**< 0x0C8 Interrupt mask group 1. */
    uint32_t reserved_1[3];          /**< 0x0CC-0x0D4 Reserved. */
    __O uint32_t int_force0;         /**< 0x0D8 Force interrupt group 0. */
    __O uint32_t int_force1;         /**< 0x0DC Force interrupt group 1. */
    uint32_t reserved_2[8];          /**< 0x0E0-0x0FC Reserved. */
    __IO uint32_t vid_shadow_ctrl;   /**< 0x100 Video shadow control. */
};

/** @brief MIPI DSI host register block type. */
typedef struct dsi_regs dsi_regs_t;

/** @brief MIPI DSI host register instance. */
#define MIPI_DSI ((dsi_regs_t *)(uintptr_t)DSI_IOBASE)

/** @name VERSION (0x000)
 *  @{
 */
#define DSI_VERSION_SHIFT 0U
#define DSI_VERSION_MASK  ((uint32_t)0xFFFFFFFFU << DSI_VERSION_SHIFT)
/** @} */

/** @name PWR_UP (0x004)
 *  @{
 */
#define DSI_PWR_UP_SHUTDOWNZ_MASK ((uint32_t)1U << 0U)
/** @} */

/** @name CLKMGR_CFG (0x008)
 *  @{
 */
#define DSI_CLKMGR_CFG_TX_ESC_CLK_DIV_SHIFT 0U
#define DSI_CLKMGR_CFG_TX_ESC_CLK_DIV_MASK  ((uint32_t)0xFFU << DSI_CLKMGR_CFG_TX_ESC_CLK_DIV_SHIFT)
#define DSI_CLKMGR_CFG_TO_CLK_DIV_SHIFT     8U
#define DSI_CLKMGR_CFG_TO_CLK_DIV_MASK      ((uint32_t)0xFFU << DSI_CLKMGR_CFG_TO_CLK_DIV_SHIFT)
/** @} */

/** @name DPI_VCID (0x00C)/GEN_VCID (0x030)
 *  @{
 */
#define DSI_VCID_SHIFT 0U
#define DSI_VCID_MASK  ((uint32_t)0x3U << DSI_VCID_SHIFT)
/** @} */

/** @name DPI_COLOR_CODING (0x010)
 *  @{
 */
#define DSI_DPI_COLOR_CODING_SHIFT          0U
#define DSI_DPI_COLOR_CODING_MASK           ((uint32_t)0xFU << DSI_DPI_COLOR_CODING_SHIFT)
#define DSI_DPI_COLOR_CODING_LOOSELY18_MASK ((uint32_t)1U << 8U)
/** @} */

/** @name DPI_CFG_POL (0x014)
 *  @{
 */
#define DSI_DPI_CFG_POL_DATAEN_ACTIVE_LOW_MASK ((uint32_t)1U << 0U)
#define DSI_DPI_CFG_POL_VSYNC_ACTIVE_LOW_MASK  ((uint32_t)1U << 1U)
#define DSI_DPI_CFG_POL_HSYNC_ACTIVE_LOW_MASK  ((uint32_t)1U << 2U)
#define DSI_DPI_CFG_POL_SHUTD_ACTIVE_LOW_MASK  ((uint32_t)1U << 3U)
#define DSI_DPI_CFG_POL_COLORM_ACTIVE_LOW_MASK ((uint32_t)1U << 4U)
/** @} */

/** @name DPI_LP_CMD_TIM (0x018)
 *  @{
 */
#define DSI_DPI_LP_CMD_TIM_INVACT_LPCMD_TIME_SHIFT 0U
#define DSI_DPI_LP_CMD_TIM_INVACT_LPCMD_TIME_MASK \
    ((uint32_t)0xFFU << DSI_DPI_LP_CMD_TIM_INVACT_LPCMD_TIME_SHIFT)
#define DSI_DPI_LP_CMD_TIM_OUTVACT_LPCMD_TIME_SHIFT 16U
#define DSI_DPI_LP_CMD_TIM_OUTVACT_LPCMD_TIME_MASK \
    ((uint32_t)0xFFU << DSI_DPI_LP_CMD_TIM_OUTVACT_LPCMD_TIME_SHIFT)
/** @} */

/** @name PCKHDL_CFG (0x02C)
 *  @{
 */
#define DSI_PCKHDL_CFG_EOTP_TX_EN_MASK ((uint32_t)1U << 0U)
#define DSI_PCKHDL_CFG_EOTP_RX_EN_MASK ((uint32_t)1U << 1U)
#define DSI_PCKHDL_CFG_BTA_EN_MASK     ((uint32_t)1U << 2U)
#define DSI_PCKHDL_CFG_ECC_RX_EN_MASK  ((uint32_t)1U << 3U)
#define DSI_PCKHDL_CFG_CRC_RX_EN_MASK  ((uint32_t)1U << 4U)
/** @} */

/** @name MODE_CFG (0x034)
 *  @{
 */
#define DSI_MODE_CFG_CMD_VIDEO_MODE_MASK ((uint32_t)1U << 0U)
#define DSI_MODE_VIDEO                   0U
#define DSI_MODE_COMMAND                 DSI_MODE_CFG_CMD_VIDEO_MODE_MASK
/** @} */

/** @name VID_MODE_CFG (0x038)
 *  @{
 */
#define DSI_VID_MODE_CFG_TYPE_SHIFT            0U
#define DSI_VID_MODE_CFG_TYPE_MASK             ((uint32_t)0x3U << DSI_VID_MODE_CFG_TYPE_SHIFT)
#define DSI_VID_MODE_CFG_LP_VSA_EN_MASK        ((uint32_t)1U << 8U)
#define DSI_VID_MODE_CFG_LP_VBP_EN_MASK        ((uint32_t)1U << 9U)
#define DSI_VID_MODE_CFG_LP_VFP_EN_MASK        ((uint32_t)1U << 10U)
#define DSI_VID_MODE_CFG_LP_VACT_EN_MASK       ((uint32_t)1U << 11U)
#define DSI_VID_MODE_CFG_LP_HBP_EN_MASK        ((uint32_t)1U << 12U)
#define DSI_VID_MODE_CFG_LP_HFP_EN_MASK        ((uint32_t)1U << 13U)
#define DSI_VID_MODE_CFG_FRAME_BTA_ACK_EN_MASK ((uint32_t)1U << 14U)
#define DSI_VID_MODE_CFG_LP_CMD_EN_MASK        ((uint32_t)1U << 15U)
#define DSI_VID_MODE_CFG_VPG_EN_MASK           ((uint32_t)1U << 16U)
#define DSI_VID_MODE_CFG_VPG_MODE_MASK         ((uint32_t)1U << 20U)
#define DSI_VID_MODE_CFG_VPG_ORIENTATION_MASK  ((uint32_t)1U << 24U)
#define DSI_VID_MODE_CFG_LP_MASK_ALL                                      \
    (DSI_VID_MODE_CFG_LP_VSA_EN_MASK | DSI_VID_MODE_CFG_LP_VBP_EN_MASK |  \
     DSI_VID_MODE_CFG_LP_VFP_EN_MASK | DSI_VID_MODE_CFG_LP_VACT_EN_MASK | \
     DSI_VID_MODE_CFG_LP_HBP_EN_MASK | DSI_VID_MODE_CFG_LP_HFP_EN_MASK |  \
     DSI_VID_MODE_CFG_FRAME_BTA_ACK_EN_MASK | DSI_VID_MODE_CFG_LP_CMD_EN_MASK)
/** @} */

/** @name VID_PKT_SIZE(0x03C)..EDPI_CMD_SIZE(0x064)
 *  @{
 */
#define DSI_VID_PKT_SIZE_MASK      ((uint32_t)0x3FFFU)
#define DSI_VID_NUM_CHUNKS_MASK    ((uint32_t)0x1FFFU)
#define DSI_VID_NULL_SIZE_MASK     ((uint32_t)0x1FFFU)
#define DSI_VID_HSA_TIME_MASK      ((uint32_t)0x0FFFU)
#define DSI_VID_HBP_TIME_MASK      ((uint32_t)0x0FFFU)
#define DSI_VID_HLINE_TIME_MASK    ((uint32_t)0x7FFFU)
#define DSI_VID_VSA_LINES_MASK     ((uint32_t)0x03FFU)
#define DSI_VID_VBP_LINES_MASK     ((uint32_t)0x03FFU)
#define DSI_VID_VFP_LINES_MASK     ((uint32_t)0x03FFU)
#define DSI_VID_VACTIVE_LINES_MASK ((uint32_t)0x3FFFU)
#define DSI_EDPI_CMD_SIZE_MASK     ((uint32_t)0xFFFFU)
/** @} */

/** @name CMD_MODE_CFG (0x068)
 *  @{
 */
#define DSI_CMD_MODE_CFG_TEAR_FX_EN_MASK      ((uint32_t)1U << 0U)
#define DSI_CMD_MODE_CFG_ACK_RQST_EN_MASK     ((uint32_t)1U << 1U)
#define DSI_CMD_MODE_CFG_GEN_SW_0P_TX_MASK    ((uint32_t)1U << 8U)
#define DSI_CMD_MODE_CFG_GEN_SW_1P_TX_MASK    ((uint32_t)1U << 9U)
#define DSI_CMD_MODE_CFG_GEN_SW_2P_TX_MASK    ((uint32_t)1U << 10U)
#define DSI_CMD_MODE_CFG_GEN_SR_0P_TX_MASK    ((uint32_t)1U << 11U)
#define DSI_CMD_MODE_CFG_GEN_SR_1P_TX_MASK    ((uint32_t)1U << 12U)
#define DSI_CMD_MODE_CFG_GEN_SR_2P_TX_MASK    ((uint32_t)1U << 13U)
#define DSI_CMD_MODE_CFG_GEN_LW_TX_MASK       ((uint32_t)1U << 14U)
#define DSI_CMD_MODE_CFG_DCS_SW_0P_TX_MASK    ((uint32_t)1U << 16U)
#define DSI_CMD_MODE_CFG_DCS_SW_1P_TX_MASK    ((uint32_t)1U << 17U)
#define DSI_CMD_MODE_CFG_DCS_SR_0P_TX_MASK    ((uint32_t)1U << 18U)
#define DSI_CMD_MODE_CFG_DCS_LW_TX_MASK       ((uint32_t)1U << 19U)
#define DSI_CMD_MODE_CFG_MAX_RD_PKT_SIZE_MASK ((uint32_t)1U << 24U)
#define DSI_CMD_MODE_CFG_MASK_ALL                                              \
    (DSI_CMD_MODE_CFG_TEAR_FX_EN_MASK | DSI_CMD_MODE_CFG_ACK_RQST_EN_MASK |    \
     DSI_CMD_MODE_CFG_GEN_SW_0P_TX_MASK | DSI_CMD_MODE_CFG_GEN_SW_1P_TX_MASK | \
     DSI_CMD_MODE_CFG_GEN_SW_2P_TX_MASK | DSI_CMD_MODE_CFG_GEN_SR_0P_TX_MASK | \
     DSI_CMD_MODE_CFG_GEN_SR_1P_TX_MASK | DSI_CMD_MODE_CFG_GEN_SR_2P_TX_MASK | \
     DSI_CMD_MODE_CFG_GEN_LW_TX_MASK | DSI_CMD_MODE_CFG_DCS_SW_0P_TX_MASK |    \
     DSI_CMD_MODE_CFG_DCS_SW_1P_TX_MASK | DSI_CMD_MODE_CFG_DCS_SR_0P_TX_MASK | \
     DSI_CMD_MODE_CFG_DCS_LW_TX_MASK | DSI_CMD_MODE_CFG_MAX_RD_PKT_SIZE_MASK)
/** @} */

/** @name GEN_HDR (0x06C)
 *  @{
 */
#define DSI_GEN_HDR_DT_SHIFT     0U
#define DSI_GEN_HDR_DT_MASK      ((uint32_t)0x3FU << DSI_GEN_HDR_DT_SHIFT)
#define DSI_GEN_HDR_VC_SHIFT     6U
#define DSI_GEN_HDR_VC_MASK      ((uint32_t)0x3U << DSI_GEN_HDR_VC_SHIFT)
#define DSI_GEN_HDR_WC_LSB_SHIFT 8U
#define DSI_GEN_HDR_WC_LSB_MASK  ((uint32_t)0xFFU << DSI_GEN_HDR_WC_LSB_SHIFT)
#define DSI_GEN_HDR_WC_MSB_SHIFT 16U
#define DSI_GEN_HDR_WC_MSB_MASK  ((uint32_t)0xFFU << DSI_GEN_HDR_WC_MSB_SHIFT)
#define DSI_GEN_HDR_MASK_ALL \
    (DSI_GEN_HDR_DT_MASK | DSI_GEN_HDR_VC_MASK | DSI_GEN_HDR_WC_LSB_MASK | DSI_GEN_HDR_WC_MSB_MASK)
/** @} */

/** @name GEN_PLD_DATA (0x070)
 *  @{
 */
#define DSI_GEN_PLD_DATA_B1_SHIFT 0U
#define DSI_GEN_PLD_DATA_B1_MASK  ((uint32_t)0xFFU << DSI_GEN_PLD_DATA_B1_SHIFT)
#define DSI_GEN_PLD_DATA_B2_SHIFT 8U
#define DSI_GEN_PLD_DATA_B2_MASK  ((uint32_t)0xFFU << DSI_GEN_PLD_DATA_B2_SHIFT)
#define DSI_GEN_PLD_DATA_B3_SHIFT 16U
#define DSI_GEN_PLD_DATA_B3_MASK  ((uint32_t)0xFFU << DSI_GEN_PLD_DATA_B3_SHIFT)
#define DSI_GEN_PLD_DATA_B4_SHIFT 24U
#define DSI_GEN_PLD_DATA_B4_MASK  ((uint32_t)0xFFU << DSI_GEN_PLD_DATA_B4_SHIFT)
/** @} */

/** @name CMD_PKT_STATUS (0x074)
 *  @{
 */
#define DSI_CMD_PKT_STATUS_GEN_CMD_EMPTY_MASK   ((uint32_t)1U << 0U)
#define DSI_CMD_PKT_STATUS_GEN_CMD_FULL_MASK    ((uint32_t)1U << 1U)
#define DSI_CMD_PKT_STATUS_GEN_PLD_WEMPTY_MASK  ((uint32_t)1U << 2U)
#define DSI_CMD_PKT_STATUS_GEN_PLD_W_FULL_MASK  ((uint32_t)1U << 3U)
#define DSI_CMD_PKT_STATUS_GEN_PLD_R_EMPTY_MASK ((uint32_t)1U << 4U)
#define DSI_CMD_PKT_STATUS_GEN_PLD_R_FULL_MASK  ((uint32_t)1U << 5U)
#define DSI_CMD_PKT_STATUS_GEN_RD_CMD_BUSY_MASK ((uint32_t)1U << 6U)
/** @} */

/** @name TO_CNT_CFG (0x078)
 *  @{
 */
#define DSI_TO_CNT_CFG_LPRX_TO_CNT_SHIFT 0U
#define DSI_TO_CNT_CFG_LPRX_TO_CNT_MASK  ((uint32_t)0xFFFFU << DSI_TO_CNT_CFG_LPRX_TO_CNT_SHIFT)
#define DSI_TO_CNT_CFG_HSTX_TO_CNT_SHIFT 16U
#define DSI_TO_CNT_CFG_HSTX_TO_CNT_MASK  ((uint32_t)0xFFFFU << DSI_TO_CNT_CFG_HSTX_TO_CNT_SHIFT)
/** @} */

/** @name HS_RD_TO_CNT(0x07C)/LP_RD_TO_CNT(0x080)/LP_WR_TO_CNT(0x088)/BTA_TO_CNT(0x08C) fields
 *  @{
 */
#define DSI_TIMEOUT_COUNT_MASK ((uint32_t)0xFFFFU)
/** @} */

/** @name HS_WR_TO_CNT (0x084)
 *  @{
 */
#define DSI_HS_WR_TO_CNT_PRESP_TO_MODE_MASK ((uint32_t)1U << 24U)
/** @} */

/** @name SDF_3D (0x090)
 *  @{
 */
#define DSI_SDF_3D_MODE_SHIFT        0U
#define DSI_SDF_3D_MODE_MASK         ((uint32_t)0x3U << DSI_SDF_3D_MODE_SHIFT)
#define DSI_SDF_3D_FORMAT_SHIFT      2U
#define DSI_SDF_3D_FORMAT_MASK       ((uint32_t)0x3U << DSI_SDF_3D_FORMAT_SHIFT)
#define DSI_SDF_3D_SECOND_VSYNC_MASK ((uint32_t)1U << 4U)
#define DSI_SDF_3D_RIGHT_FIRST_MASK  ((uint32_t)1U << 5U)
#define DSI_SDF_3D_SEND_3D_CFG_MASK  ((uint32_t)1U << 16U)
/** @} */

/** @name LPCLK_CTRL (0x094)
 *  @{
 */
#define DSI_LPCLK_CTRL_PHY_TXREQUESTCLKHS_MASK ((uint32_t)1U << 0U)
#define DSI_LPCLK_CTRL_AUTO_CLKLANE_CTRL_MASK  ((uint32_t)1U << 1U)
/** @} */

/** @name PHY_TMR_LPCLK_CFG (0x098)
 *  @{
 */
#define DSI_PHY_TMR_LPCLK_CLKLP2HS_TIME_SHIFT 0U
#define DSI_PHY_TMR_LPCLK_CLKLP2HS_TIME_MASK \
    ((uint32_t)0x03FFU << DSI_PHY_TMR_LPCLK_CLKLP2HS_TIME_SHIFT)
#define DSI_PHY_TMR_LPCLK_CLKHS2LP_TIME_SHIFT 16U
#define DSI_PHY_TMR_LPCLK_CLKHS2LP_TIME_MASK \
    ((uint32_t)0x03FFU << DSI_PHY_TMR_LPCLK_CLKHS2LP_TIME_SHIFT)
/** @} */

/** @name PHY_TMR_CFG (0x09C)
 *  @{
 */
#define DSI_PHY_TMR_MAX_RD_TIME_SHIFT 0U
#define DSI_PHY_TMR_MAX_RD_TIME_MASK  ((uint32_t)0x7FFFU << DSI_PHY_TMR_MAX_RD_TIME_SHIFT)
#define DSI_PHY_TMR_LP2HS_TIME_SHIFT  16U
#define DSI_PHY_TMR_LP2HS_TIME_MASK   ((uint32_t)0xFFU << DSI_PHY_TMR_LP2HS_TIME_SHIFT)
#define DSI_PHY_TMR_HS2LP_TIME_SHIFT  24U
#define DSI_PHY_TMR_HS2LP_TIME_MASK   ((uint32_t)0xFFU << DSI_PHY_TMR_HS2LP_TIME_SHIFT)
/** @} */

/** @name PHY_RSTZ (0x0A0)
 *  @{
 */
#define DSI_PHY_RSTZ_SHUTDOWNZ_MASK ((uint32_t)1U << 0U)
#define DSI_PHY_RSTZ_RSTZ_MASK      ((uint32_t)1U << 1U)
#define DSI_PHY_RSTZ_ENABLECLK_MASK ((uint32_t)1U << 2U)
#define DSI_PHY_RSTZ_FORCEPLL_MASK  ((uint32_t)1U << 3U)
/** @} */

/** @name PHY_IF_CFG (0x0A4)
 *  @{
 */
#define DSI_PHY_IF_CFG_N_LANES_SHIFT        0U
#define DSI_PHY_IF_CFG_N_LANES_MASK         ((uint32_t)0x3U << DSI_PHY_IF_CFG_N_LANES_SHIFT)
#define DSI_PHY_IF_CFG_STOP_WAIT_TIME_SHIFT 8U
#define DSI_PHY_IF_CFG_STOP_WAIT_TIME_MASK  ((uint32_t)0xFFU << DSI_PHY_IF_CFG_STOP_WAIT_TIME_SHIFT)
/** @} */

/** @name PHY_ULPS_CTRL (0x0A8)
 *  @{
 */
#define DSI_PHY_ULPS_CTRL_TXREQULPSCLK_MASK  ((uint32_t)1U << 0U)
#define DSI_PHY_ULPS_CTRL_TXEXITULPSCLK_MASK ((uint32_t)1U << 1U)
#define DSI_PHY_ULPS_CTRL_TXREQULPSLAN_MASK  ((uint32_t)1U << 2U)
#define DSI_PHY_ULPS_CTRL_TXEXITULPSLAN_MASK ((uint32_t)1U << 3U)
#define DSI_PHY_ULPS_CTRL_MASK_ALL                                                \
    (DSI_PHY_ULPS_CTRL_TXREQULPSCLK_MASK | DSI_PHY_ULPS_CTRL_TXEXITULPSCLK_MASK | \
     DSI_PHY_ULPS_CTRL_TXREQULPSLAN_MASK | DSI_PHY_ULPS_CTRL_TXEXITULPSLAN_MASK)
/** @} */

/** @name PHY_TX_TRIGGERS (0x0AC)
 *  @{
 */
#define DSI_PHY_TX_TRIGGERS_SHIFT 0U
#define DSI_PHY_TX_TRIGGERS_MASK  ((uint32_t)0xFU << DSI_PHY_TX_TRIGGERS_SHIFT)
/** @} */

/** @name PHY_STATUS (0x0B0)
 *  @{
 */
#define DSI_PHY_STATUS_LOCK_MASK               ((uint32_t)1U << 0U)
#define DSI_PHY_STATUS_DIRECTION_MASK          ((uint32_t)1U << 1U)
#define DSI_PHY_STATUS_STOPSTATECLKLANE_MASK   ((uint32_t)1U << 2U)
#define DSI_PHY_STATUS_ULPSACTIVENOTCLK_MASK   ((uint32_t)1U << 3U)
#define DSI_PHY_STATUS_STOPSTATE0LANE_MASK     ((uint32_t)1U << 4U)
#define DSI_PHY_STATUS_ULPSACTIVENOT0LANE_MASK ((uint32_t)1U << 5U)
#define DSI_PHY_STATUS_RXULPSESC0LANE_MASK     ((uint32_t)1U << 6U)
#define DSI_PHY_STATUS_STOPSTATE1LANE_MASK     ((uint32_t)1U << 7U)
#define DSI_PHY_STATUS_ULPSACTIVENOT1LANE_MASK ((uint32_t)1U << 8U)
/** @} */

/** @name PHY_TST_CTRL0 (0x0B4)
 *  @{
 */
#define DSI_PHY_TST_CTRL0_TESTCLR_MASK ((uint32_t)1U << 0U)
#define DSI_PHY_TST_CTRL0_TESTCLK_MASK ((uint32_t)1U << 1U)
/** @} */

/** @name PHY_TST_CTRL1 (0x0B8)
 *  @{
 */
#define DSI_PHY_TST_CTRL1_TESTDIN_SHIFT  0U
#define DSI_PHY_TST_CTRL1_TESTDIN_MASK   ((uint32_t)0xFFU << DSI_PHY_TST_CTRL1_TESTDIN_SHIFT)
#define DSI_PHY_TST_CTRL1_TESTDOUT_SHIFT 8U
#define DSI_PHY_TST_CTRL1_TESTDOUT_MASK  ((uint32_t)0xFFU << DSI_PHY_TST_CTRL1_TESTDOUT_SHIFT)
#define DSI_PHY_TST_CTRL1_TESTEN_MASK    ((uint32_t)1U << 16U)
/** @} */

/** @name INT_ST0(0x0BC)/INT_MSK0(0x0C4)/INT_FORCE0(0x0D8) group 0 bits
 *  @{
 */
#define DSI_INT0_ACK_WITH_ERR_0_MASK  ((uint32_t)1U << 0U)
#define DSI_INT0_ACK_WITH_ERR_1_MASK  ((uint32_t)1U << 1U)
#define DSI_INT0_ACK_WITH_ERR_2_MASK  ((uint32_t)1U << 2U)
#define DSI_INT0_ACK_WITH_ERR_3_MASK  ((uint32_t)1U << 3U)
#define DSI_INT0_ACK_WITH_ERR_4_MASK  ((uint32_t)1U << 4U)
#define DSI_INT0_ACK_WITH_ERR_5_MASK  ((uint32_t)1U << 5U)
#define DSI_INT0_ACK_WITH_ERR_6_MASK  ((uint32_t)1U << 6U)
#define DSI_INT0_ACK_WITH_ERR_7_MASK  ((uint32_t)1U << 7U)
#define DSI_INT0_ACK_WITH_ERR_8_MASK  ((uint32_t)1U << 8U)
#define DSI_INT0_ACK_WITH_ERR_9_MASK  ((uint32_t)1U << 9U)
#define DSI_INT0_ACK_WITH_ERR_10_MASK ((uint32_t)1U << 10U)
#define DSI_INT0_ACK_WITH_ERR_11_MASK ((uint32_t)1U << 11U)
#define DSI_INT0_ACK_WITH_ERR_12_MASK ((uint32_t)1U << 12U)
#define DSI_INT0_ACK_WITH_ERR_13_MASK ((uint32_t)1U << 13U)
#define DSI_INT0_ACK_WITH_ERR_14_MASK ((uint32_t)1U << 14U)
#define DSI_INT0_ACK_WITH_ERR_15_MASK ((uint32_t)1U << 15U)
#define DSI_INT0_DPHY_ERRORS_0_MASK   ((uint32_t)1U << 16U)
#define DSI_INT0_DPHY_ERRORS_1_MASK   ((uint32_t)1U << 17U)
#define DSI_INT0_DPHY_ERRORS_2_MASK   ((uint32_t)1U << 18U)
#define DSI_INT0_DPHY_ERRORS_3_MASK   ((uint32_t)1U << 19U)
#define DSI_INT0_DPHY_ERRORS_4_MASK   ((uint32_t)1U << 20U)
#define DSI_INT0_MASK_ALL                                                                         \
    (DSI_INT0_ACK_WITH_ERR_0_MASK | DSI_INT0_ACK_WITH_ERR_1_MASK | DSI_INT0_ACK_WITH_ERR_2_MASK | \
     DSI_INT0_ACK_WITH_ERR_3_MASK | DSI_INT0_ACK_WITH_ERR_4_MASK | DSI_INT0_ACK_WITH_ERR_5_MASK | \
     DSI_INT0_ACK_WITH_ERR_6_MASK | DSI_INT0_ACK_WITH_ERR_7_MASK | DSI_INT0_ACK_WITH_ERR_8_MASK | \
     DSI_INT0_ACK_WITH_ERR_9_MASK | DSI_INT0_ACK_WITH_ERR_10_MASK |                               \
     DSI_INT0_ACK_WITH_ERR_11_MASK | DSI_INT0_ACK_WITH_ERR_12_MASK |                              \
     DSI_INT0_ACK_WITH_ERR_13_MASK | DSI_INT0_ACK_WITH_ERR_14_MASK |                              \
     DSI_INT0_ACK_WITH_ERR_15_MASK | DSI_INT0_DPHY_ERRORS_0_MASK | DSI_INT0_DPHY_ERRORS_1_MASK |  \
     DSI_INT0_DPHY_ERRORS_2_MASK | DSI_INT0_DPHY_ERRORS_3_MASK | DSI_INT0_DPHY_ERRORS_4_MASK)
/** @} */

/** @name INT_ST1(0x0C0)/INT_MSK1(0x0C8)/INT_FORCE1(0x0DC) group 1 bits
 *  @{
 */
#define DSI_INT1_TO_HS_TX_MASK         ((uint32_t)1U << 0U)
#define DSI_INT1_TO_LP_RX_MASK         ((uint32_t)1U << 1U)
#define DSI_INT1_ECC_SINGLE_ERR_MASK   ((uint32_t)1U << 2U)
#define DSI_INT1_ECC_MULTI_ERR_MASK    ((uint32_t)1U << 3U)
#define DSI_INT1_CRC_ERR_MASK          ((uint32_t)1U << 4U)
#define DSI_INT1_PKT_SIZE_ERR_MASK     ((uint32_t)1U << 5U)
#define DSI_INT1_EOPT_ERR_MASK         ((uint32_t)1U << 6U)
#define DSI_INT1_DPI_PLD_WR_ERR_MASK   ((uint32_t)1U << 7U)
#define DSI_INT1_GEN_CMD_WR_ERR_MASK   ((uint32_t)1U << 8U)
#define DSI_INT1_GEN_PLD_WR_ERR_MASK   ((uint32_t)1U << 9U)
#define DSI_INT1_GEN_PLD_SEND_ERR_MASK ((uint32_t)1U << 10U)
#define DSI_INT1_GEN_PLD_RD_ERR_MASK   ((uint32_t)1U << 11U)
#define DSI_INT1_GEN_PLD_RECV_ERR_MASK ((uint32_t)1U << 12U)
#define DSI_INT1_MASK_ALL                                                                   \
    (DSI_INT1_TO_HS_TX_MASK | DSI_INT1_TO_LP_RX_MASK | DSI_INT1_ECC_SINGLE_ERR_MASK |       \
     DSI_INT1_ECC_MULTI_ERR_MASK | DSI_INT1_CRC_ERR_MASK | DSI_INT1_PKT_SIZE_ERR_MASK |     \
     DSI_INT1_EOPT_ERR_MASK | DSI_INT1_DPI_PLD_WR_ERR_MASK | DSI_INT1_GEN_CMD_WR_ERR_MASK | \
     DSI_INT1_GEN_PLD_WR_ERR_MASK | DSI_INT1_GEN_PLD_SEND_ERR_MASK |                        \
     DSI_INT1_GEN_PLD_RD_ERR_MASK | DSI_INT1_GEN_PLD_RECV_ERR_MASK)
/** @} */

/** @name VID_SHADOW_CTRL (0x100)
 *  @{
 */
#define DSI_VID_SHADOW_CTRL_EN_MASK      ((uint32_t)1U << 0U)
#define DSI_VID_SHADOW_CTRL_REQ_MASK     ((uint32_t)1U << 8U)
#define DSI_VID_SHADOW_CTRL_PIN_REQ_MASK ((uint32_t)1U << 16U)
#define DSI_VID_SHADOW_CTRL_MASK_ALL \
    (DSI_VID_SHADOW_CTRL_EN_MASK | DSI_VID_SHADOW_CTRL_REQ_MASK | DSI_VID_SHADOW_CTRL_PIN_REQ_MASK)
/** @} */

#ifdef __cplusplus
}
#endif

#endif /* G32S10_DSI_REGS_H */
