/**
 * @file ll_dsi.h
 * @brief Low-level register field helpers for the G32S10 MIPI DSI controller.
 */
#ifndef LL_DSI_H
#define LL_DSI_H

#include "dsi_regs.h"
#include "im_field.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Check whether the register base is MIPI_DSI. */
static inline bool ll_dsi_is_instance(const dsi_regs_t *dsix)
{
    return dsix == MIPI_DSI;
}

/** @brief VERSION (0x000). */
static inline uint32_t ll_dsi_get_version(const dsi_regs_t *dsix)
{
    return dsix->version;
}

/**
 * @brief PWR_UP (0x004) -- SHUTDOWNZ.
 * @param enable true to power up the DSI host, false to enter shutdown.
 */
static inline void ll_dsi_set_power(dsi_regs_t *dsix, bool enable)
{
    dsix->pwr_up = (dsix->pwr_up & ~DSI_PWR_UP_SHUTDOWNZ_MASK) |
                   (enable ? DSI_PWR_UP_SHUTDOWNZ_MASK : 0U);
}

/**
 * @brief CLKMGR_CFG (0x008) -- TX_ESC_CLK_DIV.
 * @param divider TX_ESC_CLK_DIV value, range 0-255.
 */
static inline void ll_dsi_set_tx_escape_clk_division(dsi_regs_t *dsix, uint8_t divider)
{
    dsix->clkmgr_cfg = im_field_write_32(dsix->clkmgr_cfg,
                                         DSI_CLKMGR_CFG_TX_ESC_CLK_DIV_MASK,
                                         DSI_CLKMGR_CFG_TX_ESC_CLK_DIV_SHIFT,
                                         divider);
}

/**
 * @brief CLKMGR_CFG (0x008) -- TO_CLK_DIV.
 * @param divider TO_CLK_DIV value, range 0-255.
 */
static inline void ll_dsi_set_timeout_clk_division(dsi_regs_t *dsix, uint8_t divider)
{
    dsix->clkmgr_cfg = im_field_write_32(dsix->clkmgr_cfg,
                                         DSI_CLKMGR_CFG_TO_CLK_DIV_MASK,
                                         DSI_CLKMGR_CFG_TO_CLK_DIV_SHIFT,
                                         divider);
}

/**
 * @brief DPI_VCID (0x00C) -- VCID.
 * @param vcid DPI virtual channel ID, range 0-3.
 */
static inline void ll_dsi_set_dpi_vcid(dsi_regs_t *dsix, uint8_t vcid)
{
    dsix->dpi_vcid = im_field_write_32(dsix->dpi_vcid, DSI_VCID_MASK, DSI_VCID_SHIFT, vcid);
}

/**
 * @brief GEN_VCID (0x030) -- VCID.
 * @param vcid Generic read virtual channel ID, range 0-3.
 */
static inline void ll_dsi_set_generic_vcid(dsi_regs_t *dsix, uint8_t vcid)
{
    dsix->gen_vcid = im_field_write_32(dsix->gen_vcid, DSI_VCID_MASK, DSI_VCID_SHIFT, vcid);
}

/**
 * @brief DPI_COLOR_CODING (0x010) -- DPI_COLOR_CODING.
 * @param color_code DPI color coding: 0/1/2=16-bit cfg1/2/3, 3/4=18-bit cfg1/2,
 *                   5=24-bit, 6-15 reserved.
 */
static inline void ll_dsi_set_dpi_color_coding(dsi_regs_t *dsix, uint8_t color_code)
{
    dsix->dpi_color_coding = im_field_write_32(dsix->dpi_color_coding,
                                               DSI_DPI_COLOR_CODING_MASK,
                                               DSI_DPI_COLOR_CODING_SHIFT,
                                               color_code);
}

/**
 * @brief DPI_COLOR_CODING (0x010) -- LOOSELY18_EN.
 * @param loosely18 true to enable loosely packed 18-bit mode, false to disable it.
 */
static inline void ll_dsi_set_dpi_18bpp_type(dsi_regs_t *dsix, bool loosely18)
{
    dsix->dpi_color_coding = (dsix->dpi_color_coding & ~DSI_DPI_COLOR_CODING_LOOSELY18_MASK) |
                             (loosely18 ? DSI_DPI_COLOR_CODING_LOOSELY18_MASK : 0U);
}

/**
 * @brief DPI_CFG_POL (0x014) -- DATAEN_ACTIVE_LOW.
 * @param active_low true for active-low DATAEN, false for active-high DATAEN.
 */
static inline void ll_dsi_set_dpi_de_pol(dsi_regs_t *dsix, bool active_low)
{
    dsix->dpi_cfg_pol = (dsix->dpi_cfg_pol & ~DSI_DPI_CFG_POL_DATAEN_ACTIVE_LOW_MASK) |
                        (active_low ? DSI_DPI_CFG_POL_DATAEN_ACTIVE_LOW_MASK : 0U);
}

/**
 * @brief DPI_CFG_POL (0x014) -- VSYNC_ACTIVE_LOW.
 * @param active_low true for active-low VSYNC, false for active-high VSYNC.
 */
static inline void ll_dsi_set_dpi_vs_pol(dsi_regs_t *dsix, bool active_low)
{
    dsix->dpi_cfg_pol = (dsix->dpi_cfg_pol & ~DSI_DPI_CFG_POL_VSYNC_ACTIVE_LOW_MASK) |
                        (active_low ? DSI_DPI_CFG_POL_VSYNC_ACTIVE_LOW_MASK : 0U);
}

/**
 * @brief DPI_CFG_POL (0x014) -- HSYNC_ACTIVE_LOW.
 * @param active_low true for active-low HSYNC, false for active-high HSYNC.
 */
static inline void ll_dsi_set_dpi_hs_pol(dsi_regs_t *dsix, bool active_low)
{
    dsix->dpi_cfg_pol = (dsix->dpi_cfg_pol & ~DSI_DPI_CFG_POL_HSYNC_ACTIVE_LOW_MASK) |
                        (active_low ? DSI_DPI_CFG_POL_HSYNC_ACTIVE_LOW_MASK : 0U);
}

/**
 * @brief DPI_CFG_POL (0x014) -- SHUTD_ACTIVE_LOW.
 * @param active_low true for active-low SHUTD, false for active-high SHUTD.
 */
static inline void ll_dsi_set_dpi_shutdown_pol(dsi_regs_t *dsix, bool active_low)
{
    dsix->dpi_cfg_pol = (dsix->dpi_cfg_pol & ~DSI_DPI_CFG_POL_SHUTD_ACTIVE_LOW_MASK) |
                        (active_low ? DSI_DPI_CFG_POL_SHUTD_ACTIVE_LOW_MASK : 0U);
}

/**
 * @brief DPI_CFG_POL (0x014) -- COLORM_ACTIVE_LOW.
 * @param active_low true for active-low COLORM, false for active-high COLORM.
 */
static inline void ll_dsi_set_dpi_colorm_pol(dsi_regs_t *dsix, bool active_low)
{
    dsix->dpi_cfg_pol = (dsix->dpi_cfg_pol & ~DSI_DPI_CFG_POL_COLORM_ACTIVE_LOW_MASK) |
                        (active_low ? DSI_DPI_CFG_POL_COLORM_ACTIVE_LOW_MASK : 0U);
}

/**
 * @brief DPI_LP_CMD_TIM (0x018) -- LP command timing.
 * @param invact_time INVACT_LPCMD_TIME value, range 0-255.
 * @param outvact_time OUTVACT_LPCMD_TIME value, range 0-255.
 */
static inline void ll_dsi_set_lp_cmd_timing(dsi_regs_t *dsix, uint8_t invact_time,
                                            uint8_t outvact_time)
{
    uint32_t value = 0U;

    value = im_field_write_32(value,
                              DSI_DPI_LP_CMD_TIM_INVACT_LPCMD_TIME_MASK,
                              DSI_DPI_LP_CMD_TIM_INVACT_LPCMD_TIME_SHIFT,
                              invact_time);
    value = im_field_write_32(value,
                              DSI_DPI_LP_CMD_TIM_OUTVACT_LPCMD_TIME_MASK,
                              DSI_DPI_LP_CMD_TIM_OUTVACT_LPCMD_TIME_SHIFT,
                              outvact_time);
    dsix->dpi_lp_cmd_tim = value;
}

/**
 * @brief PCKHDL_CFG (0x02C) -- EOTP_TX_EN.
 * @param enable true to transmit EoTp packets, false to disable EoTp TX.
 */
static inline void ll_dsi_set_eotp_tx(dsi_regs_t *dsix, bool enable)
{
    dsix->pckhdl_cfg = (dsix->pckhdl_cfg & ~DSI_PCKHDL_CFG_EOTP_TX_EN_MASK) |
                       (enable ? DSI_PCKHDL_CFG_EOTP_TX_EN_MASK : 0U);
}

/**
 * @brief PCKHDL_CFG (0x02C) -- EOTP_RX_EN.
 * @param enable true to receive EoTp packets, false to disable EoTp RX.
 */
static inline void ll_dsi_set_eotp_rx(dsi_regs_t *dsix, bool enable)
{
    dsix->pckhdl_cfg = (dsix->pckhdl_cfg & ~DSI_PCKHDL_CFG_EOTP_RX_EN_MASK) |
                       (enable ? DSI_PCKHDL_CFG_EOTP_RX_EN_MASK : 0U);
}

/**
 * @brief PCKHDL_CFG (0x02C) -- BTA_EN.
 * @param enable true to enable bus turn-around, false to disable it.
 */
static inline void ll_dsi_set_bta(dsi_regs_t *dsix, bool enable)
{
    dsix->pckhdl_cfg = (dsix->pckhdl_cfg & ~DSI_PCKHDL_CFG_BTA_EN_MASK) |
                       (enable ? DSI_PCKHDL_CFG_BTA_EN_MASK : 0U);
}

/**
 * @brief PCKHDL_CFG (0x02C) -- ECC_RX_EN.
 * @param enable true to enable ECC checking/correction on RX packets.
 */
static inline void ll_dsi_set_ecc_rx(dsi_regs_t *dsix, bool enable)
{
    dsix->pckhdl_cfg = (dsix->pckhdl_cfg & ~DSI_PCKHDL_CFG_ECC_RX_EN_MASK) |
                       (enable ? DSI_PCKHDL_CFG_ECC_RX_EN_MASK : 0U);
}

/**
 * @brief PCKHDL_CFG (0x02C) -- CRC_RX_EN.
 * @param enable true to enable CRC checking on RX packets.
 */
static inline void ll_dsi_set_crc_rx(dsi_regs_t *dsix, bool enable)
{
    dsix->pckhdl_cfg = (dsix->pckhdl_cfg & ~DSI_PCKHDL_CFG_CRC_RX_EN_MASK) |
                       (enable ? DSI_PCKHDL_CFG_CRC_RX_EN_MASK : 0U);
}

/**
 * @brief MODE_CFG (0x034) -- CMD_VIDEO_MODE.
 * @param mode DSI_MODE_VIDEO or DSI_MODE_COMMAND.
 */
static inline void ll_dsi_set_mode(dsi_regs_t *dsix, uint32_t mode)
{
    dsix->mode_cfg = (dsix->mode_cfg & ~DSI_MODE_CFG_CMD_VIDEO_MODE_MASK) |
                     (mode & DSI_MODE_CFG_CMD_VIDEO_MODE_MASK);
}

/**
 * @brief VID_MODE_CFG (0x038) -- VID_MODE_TYPE.
 * @param type Video mode type: 0=non-burst sync pulses, 1=non-burst sync events,
 *             2/3=burst mode.
 */
static inline void ll_dsi_set_video_mode_type(dsi_regs_t *dsix, uint8_t type)
{
    dsix->vid_mode_cfg = im_field_write_32(dsix->vid_mode_cfg,
                                           DSI_VID_MODE_CFG_TYPE_MASK,
                                           DSI_VID_MODE_CFG_TYPE_SHIFT,
                                           type);
}

/**
 * @brief VID_MODE_CFG (0x038) -- video LP enable bits.
 * @param lp_mask Bitmask of DSI_VID_MODE_CFG_LP_*_MASK and FRAME_BTA_ACK_EN.
 */
static inline void ll_dsi_set_video_lp_mask(dsi_regs_t *dsix, uint32_t lp_mask)
{
    dsix->vid_mode_cfg = (dsix->vid_mode_cfg & ~DSI_VID_MODE_CFG_LP_MASK_ALL) |
                         (lp_mask & DSI_VID_MODE_CFG_LP_MASK_ALL);
}

/**
 * @brief VID_MODE_CFG (0x038) -- VPG_EN.
 * @param enable true to enable video pattern generation, false to disable it.
 */
static inline void ll_dsi_set_video_pattern_enable(dsi_regs_t *dsix, bool enable)
{
    dsix->vid_mode_cfg = (dsix->vid_mode_cfg & ~DSI_VID_MODE_CFG_VPG_EN_MASK) |
                         (enable ? DSI_VID_MODE_CFG_VPG_EN_MASK : 0U);
}

/**
 * @brief VID_MODE_CFG (0x038) -- VPG_MODE.
 * @param ber_pattern true for BER pattern, false for color-bar pattern.
 */
static inline void ll_dsi_set_video_pattern_mode(dsi_regs_t *dsix, bool ber_pattern)
{
    dsix->vid_mode_cfg = (dsix->vid_mode_cfg & ~DSI_VID_MODE_CFG_VPG_MODE_MASK) |
                         (ber_pattern ? DSI_VID_MODE_CFG_VPG_MODE_MASK : 0U);
}

/**
 * @brief VID_MODE_CFG (0x038) -- VPG_ORIENTATION.
 * @param horizontal true for horizontal pattern orientation, false for vertical orientation.
 */
static inline void ll_dsi_set_video_pattern_orientation(dsi_regs_t *dsix, bool horizontal)
{
    dsix->vid_mode_cfg = (dsix->vid_mode_cfg & ~DSI_VID_MODE_CFG_VPG_ORIENTATION_MASK) |
                         (horizontal ? DSI_VID_MODE_CFG_VPG_ORIENTATION_MASK : 0U);
}

/**
 * @brief VID_PKT_SIZE (0x03C) -- VID_PKT_SIZE.
 * @param pixels Video packet size in pixels, range 0-16383.
 */
static inline void ll_dsi_set_video_packet_size(dsi_regs_t *dsix, uint16_t pixels)
{
    dsix->vid_pkt_size = im_field_write_32(dsix->vid_pkt_size, DSI_VID_PKT_SIZE_MASK, 0U, pixels);
}

/**
 * @brief VID_NUM_CHUNKS (0x040).
 * @param num_chunks VID_NUM_CHUNKS value, range 0-8191.
 */
static inline void ll_dsi_set_video_num_chunks(dsi_regs_t *dsix, uint16_t num_chunks)
{
    dsix->vid_num_chunks = im_field_write_32(dsix->vid_num_chunks, DSI_VID_NUM_CHUNKS_MASK,
                                             0U, num_chunks);
}

/**
 * @brief VID_NULL_SIZE (0x044).
 * @param null_size VID_NULL_SIZE value, range 0-8191.
 */
static inline void ll_dsi_set_video_null_size(dsi_regs_t *dsix, uint16_t null_size)
{
    dsix->vid_null_size = im_field_write_32(dsix->vid_null_size, DSI_VID_NULL_SIZE_MASK,
                                            0U, null_size);
}

/**
 * @brief VID_HSA_TIME (0x048).
 * @param hsa VID_HSA_TIME value, range 0-4095.
 */
static inline void ll_dsi_set_video_hsa_time(dsi_regs_t *dsix, uint16_t hsa)
{
    dsix->vid_hsa_time = im_field_write_32(dsix->vid_hsa_time, DSI_VID_HSA_TIME_MASK, 0U, hsa);
}

/**
 * @brief VID_HBP_TIME (0x04C).
 * @param hbp VID_HBP_TIME value, range 0-4095.
 */
static inline void ll_dsi_set_video_hbp_time(dsi_regs_t *dsix, uint16_t hbp)
{
    dsix->vid_hbp_time = im_field_write_32(dsix->vid_hbp_time, DSI_VID_HBP_TIME_MASK, 0U, hbp);
}

/**
 * @brief VID_HLINE_TIME (0x050).
 * @param hline VID_HLINE_TIME value, range 0-32767.
 */
static inline void ll_dsi_set_video_hline_time(dsi_regs_t *dsix, uint16_t hline)
{
    dsix->vid_hline_time = im_field_write_32(dsix->vid_hline_time, DSI_VID_HLINE_TIME_MASK,
                                             0U, hline);
}

/**
 * @brief VID_VSA_LINES (0x054).
 * @param vsa VID_VSA_LINES value, range 0-1023.
 */
static inline void ll_dsi_set_video_vsa_lines(dsi_regs_t *dsix, uint16_t vsa)
{
    dsix->vid_vsa_lines = im_field_write_32(dsix->vid_vsa_lines, DSI_VID_VSA_LINES_MASK, 0U, vsa);
}

/**
 * @brief VID_VBP_LINES (0x058).
 * @param vbp VID_VBP_LINES value, range 0-1023.
 */
static inline void ll_dsi_set_video_vbp_lines(dsi_regs_t *dsix, uint16_t vbp)
{
    dsix->vid_vbp_lines = im_field_write_32(dsix->vid_vbp_lines, DSI_VID_VBP_LINES_MASK, 0U, vbp);
}

/**
 * @brief VID_VFP_LINES (0x05C).
 * @param vfp VID_VFP_LINES value, range 0-1023.
 */
static inline void ll_dsi_set_video_vfp_lines(dsi_regs_t *dsix, uint16_t vfp)
{
    dsix->vid_vfp_lines = im_field_write_32(dsix->vid_vfp_lines, DSI_VID_VFP_LINES_MASK, 0U, vfp);
}

/**
 * @brief VID_VACTIVE_LINES (0x060).
 * @param vactive VID_VACTIVE_LINES value, range 0-16383.
 */
static inline void ll_dsi_set_video_vactive_lines(dsi_regs_t *dsix, uint16_t vactive)
{
    dsix->vid_vactive_lines = im_field_write_32(dsix->vid_vactive_lines,
                                                DSI_VID_VACTIVE_LINES_MASK, 0U, vactive);
}

/**
 * @brief EDPI_CMD_SIZE (0x064).
 * @param size EDPI_CMD_SIZE value, range 0-65535.
 */
static inline void ll_dsi_set_edpi_cmd_size(dsi_regs_t *dsix, uint16_t size)
{
    dsix->edpi_cmd_size = im_field_write_32(dsix->edpi_cmd_size,
                                            DSI_EDPI_CMD_SIZE_MASK,
                                            0U,
                                            size);
}

/** @brief CMD_MODE_CFG (0x068). */
static inline uint32_t ll_dsi_get_cmd_mode_config(const dsi_regs_t *dsix)
{
    return dsix->cmd_mode_cfg;
}

/**
 * @brief CMD_MODE_CFG (0x068).
 * @param value Bitmask of DSI_CMD_MODE_CFG_*_MASK.
 */
static inline void ll_dsi_set_cmd_mode_config(dsi_regs_t *dsix, uint32_t value)
{
    dsix->cmd_mode_cfg = value & DSI_CMD_MODE_CFG_MASK_ALL;
}

/**
 * @brief Pack GEN_HDR (0x06C) fields.
 * @param data_type Data type value, range 0-63.
 * @param vcid Virtual channel ID, range 0-3.
 * @param word_count Word count value, range 0-65535.
 */
static inline uint32_t ll_dsi_pack_header(uint8_t data_type, uint8_t vcid, uint16_t word_count)
{
    uint32_t value = 0U;

    value = im_field_write_32(value, DSI_GEN_HDR_DT_MASK, DSI_GEN_HDR_DT_SHIFT, data_type);
    value = im_field_write_32(value, DSI_GEN_HDR_VC_MASK, DSI_GEN_HDR_VC_SHIFT, vcid);
    value = im_field_write_32(value, DSI_GEN_HDR_WC_LSB_MASK | DSI_GEN_HDR_WC_MSB_MASK,
                              DSI_GEN_HDR_WC_LSB_SHIFT, word_count);
    return value;
}

/**
 * @brief GEN_HDR (0x06C).
 * @param value Packed header from ll_dsi_pack_header().
 */
static inline void ll_dsi_write_header(dsi_regs_t *dsix, uint32_t value)
{
    dsix->gen_hdr = value & DSI_GEN_HDR_MASK_ALL;
}

/**
 * @brief GEN_PLD_DATA (0x070).
 * @param value Payload word.
 */
static inline void ll_dsi_write_payload(dsi_regs_t *dsix, uint32_t value)
{
    dsix->gen_pld_data = value;
}

/** @brief GEN_PLD_DATA (0x070). */
static inline uint32_t ll_dsi_read_payload(const dsi_regs_t *dsix)
{
    return dsix->gen_pld_data;
}

/** @brief CMD_PKT_STATUS (0x074). */
static inline uint32_t ll_dsi_get_cmd_packet_status(const dsi_regs_t *dsix)
{
    return dsix->cmd_pkt_status;
}

/** @brief CMD_PKT_STATUS (0x074) -- GEN_CMD_FULL. */
static inline bool ll_dsi_get_cmd_full(const dsi_regs_t *dsix)
{
    return (dsix->cmd_pkt_status & DSI_CMD_PKT_STATUS_GEN_CMD_FULL_MASK) != 0U;
}

/** @brief CMD_PKT_STATUS (0x074) -- GEN_CMD_EMPTY. */
static inline bool ll_dsi_get_cmd_empty(const dsi_regs_t *dsix)
{
    return (dsix->cmd_pkt_status & DSI_CMD_PKT_STATUS_GEN_CMD_EMPTY_MASK) != 0U;
}

/** @brief CMD_PKT_STATUS (0x074) -- GEN_PLD_W_FULL. */
static inline bool ll_dsi_get_payload_write_full(const dsi_regs_t *dsix)
{
    return (dsix->cmd_pkt_status & DSI_CMD_PKT_STATUS_GEN_PLD_W_FULL_MASK) != 0U;
}

/** @brief CMD_PKT_STATUS (0x074) -- GEN_PLD_WEMPTY. */
static inline bool ll_dsi_get_payload_write_empty(const dsi_regs_t *dsix)
{
    return (dsix->cmd_pkt_status & DSI_CMD_PKT_STATUS_GEN_PLD_WEMPTY_MASK) != 0U;
}

/** @brief CMD_PKT_STATUS (0x074) -- GEN_PLD_R_EMPTY. */
static inline bool ll_dsi_get_payload_read_empty(const dsi_regs_t *dsix)
{
    return (dsix->cmd_pkt_status & DSI_CMD_PKT_STATUS_GEN_PLD_R_EMPTY_MASK) != 0U;
}

/** @brief CMD_PKT_STATUS (0x074) -- GEN_PLD_R_FULL. */
static inline bool ll_dsi_get_payload_read_full(const dsi_regs_t *dsix)
{
    return (dsix->cmd_pkt_status & DSI_CMD_PKT_STATUS_GEN_PLD_R_FULL_MASK) != 0U;
}

/** @brief CMD_PKT_STATUS (0x074) -- GEN_RD_CMD_BUSY. */
static inline bool ll_dsi_get_read_command_busy(const dsi_regs_t *dsix)
{
    return (dsix->cmd_pkt_status & DSI_CMD_PKT_STATUS_GEN_RD_CMD_BUSY_MASK) != 0U;
}

/**
 * @brief TO_CNT_CFG (0x078) -- HSTX_TO_CNT/LPRX_TO_CNT.
 * @param hs_tx_timeout HSTX_TO_CNT value, range 0-65535.
 * @param lp_rx_timeout LPRX_TO_CNT value, range 0-65535.
 */
static inline void ll_dsi_set_timeout_counters(dsi_regs_t *dsix, uint16_t hs_tx_timeout,
                                               uint16_t lp_rx_timeout)
{
    uint32_t value = 0U;

    value = im_field_write_32(value,
                              DSI_TO_CNT_CFG_HSTX_TO_CNT_MASK,
                              DSI_TO_CNT_CFG_HSTX_TO_CNT_SHIFT,
                              hs_tx_timeout);
    value = im_field_write_32(value,
                              DSI_TO_CNT_CFG_LPRX_TO_CNT_MASK,
                              DSI_TO_CNT_CFG_LPRX_TO_CNT_SHIFT,
                              lp_rx_timeout);
    dsix->to_cnt_cfg = value;
}

/**
 * @brief HS_RD_TO_CNT (0x07C).
 * @param count Timeout count, range 0-65535.
 */
static inline void ll_dsi_set_hs_read_timeout(dsi_regs_t *dsix, uint16_t count)
{
    dsix->hs_rd_to_cnt = im_field_write_32(dsix->hs_rd_to_cnt, DSI_TIMEOUT_COUNT_MASK, 0U, count);
}

/**
 * @brief LP_RD_TO_CNT (0x080).
 * @param count Timeout count, range 0-65535.
 */
static inline void ll_dsi_set_lp_read_timeout(dsi_regs_t *dsix, uint16_t count)
{
    dsix->lp_rd_to_cnt = im_field_write_32(dsix->lp_rd_to_cnt, DSI_TIMEOUT_COUNT_MASK, 0U, count);
}

/**
 * @brief HS_WR_TO_CNT (0x084).
 * @param count Timeout count, range 0-65535.
 * @param presp_to_mode true to enable peripheral-response timeout mode.
 */
static inline void ll_dsi_set_hs_write_timeout(dsi_regs_t *dsix, uint16_t count, bool presp_to_mode)
{
    dsix->hs_wr_to_cnt = im_field_write_32(dsix->hs_wr_to_cnt, DSI_TIMEOUT_COUNT_MASK,
                                           0U, count);
    if (presp_to_mode) {
        dsix->hs_wr_to_cnt |= DSI_HS_WR_TO_CNT_PRESP_TO_MODE_MASK;
    } else {
        dsix->hs_wr_to_cnt &= ~DSI_HS_WR_TO_CNT_PRESP_TO_MODE_MASK;
    }
}

/**
 * @brief LP_WR_TO_CNT (0x088).
 * @param count Timeout count, range 0-65535.
 */
static inline void ll_dsi_set_lp_write_timeout(dsi_regs_t *dsix, uint16_t count)
{
    dsix->lp_wr_to_cnt = im_field_write_32(dsix->lp_wr_to_cnt, DSI_TIMEOUT_COUNT_MASK, 0U, count);
}

/**
 * @brief BTA_TO_CNT (0x08C).
 * @param count Timeout count, range 0-65535.
 */
static inline void ll_dsi_set_bta_timeout(dsi_regs_t *dsix, uint16_t count)
{
    dsix->bta_to_cnt = im_field_write_32(dsix->bta_to_cnt, DSI_TIMEOUT_COUNT_MASK, 0U, count);
}

/**
 * @brief SDF_3D (0x090) -- MODE.
 * @param mode 3D mode: 0=2D, 1=3D vertical direction, 2=3D horizontal direction,
 *             3=reserved.
 */
static inline void ll_dsi_set_3d_mode(dsi_regs_t *dsix, uint8_t mode)
{
    dsix->sdf_3d = im_field_write_32(dsix->sdf_3d, DSI_SDF_3D_MODE_MASK,
                                     DSI_SDF_3D_MODE_SHIFT, mode);
}

/**
 * @brief SDF_3D (0x090) -- FORMAT.
 * @param format 3D format: 0=line interleaved, 1=frame interleaved,
 *               2=pixel interleaved, 3=reserved.
 */
static inline void ll_dsi_set_3d_format(dsi_regs_t *dsix, uint8_t format)
{
    dsix->sdf_3d = im_field_write_32(dsix->sdf_3d,
                                     DSI_SDF_3D_FORMAT_MASK,
                                     DSI_SDF_3D_FORMAT_SHIFT,
                                     format);
}

/**
 * @brief SDF_3D (0x090) -- SECOND_VSYNC.
 * @param enable true to insert sync pulses between left/right frames.
 */
static inline void ll_dsi_set_3d_second_vsync(dsi_regs_t *dsix, bool enable)
{
    dsix->sdf_3d = (dsix->sdf_3d & ~DSI_SDF_3D_SECOND_VSYNC_MASK) |
                   (enable ? DSI_SDF_3D_SECOND_VSYNC_MASK : 0U);
}

/**
 * @brief SDF_3D (0x090) -- RIGHT_FIRST.
 * @param enable true to send the right-eye image first.
 */
static inline void ll_dsi_set_3d_right_first(dsi_regs_t *dsix, bool enable)
{
    dsix->sdf_3d = (dsix->sdf_3d & ~DSI_SDF_3D_RIGHT_FIRST_MASK) |
                   (enable ? DSI_SDF_3D_RIGHT_FIRST_MASK : 0U);
}

/**
 * @brief SDF_3D (0x090) -- SEND_3D_CFG.
 * @param enable true to include 3D control payload in each VSS packet.
 */
static inline void ll_dsi_set_3d_config_send(dsi_regs_t *dsix, bool enable)
{
    dsix->sdf_3d = (dsix->sdf_3d & ~DSI_SDF_3D_SEND_3D_CFG_MASK) |
                   (enable ? DSI_SDF_3D_SEND_3D_CFG_MASK : 0U);
}

/**
 * @brief LPCLK_CTRL (0x094) -- PHY_TXREQUESTCLKHS.
 * @param enable true to request HS clock transmission.
 */
static inline void ll_dsi_set_dphy_hs_clk_enable(dsi_regs_t *dsix, bool enable)
{
    dsix->lpclk_ctrl = (dsix->lpclk_ctrl & ~DSI_LPCLK_CTRL_PHY_TXREQUESTCLKHS_MASK) |
                       (enable ? DSI_LPCLK_CTRL_PHY_TXREQUESTCLKHS_MASK : 0U);
}

/**
 * @brief LPCLK_CTRL (0x094) -- AUTO_CLKLANE_CTRL.
 * @param enable true to enable automatic clock-lane control.
 */
static inline void ll_dsi_set_dphy_clk_auto_ctrl(dsi_regs_t *dsix, bool enable)
{
    dsix->lpclk_ctrl = (dsix->lpclk_ctrl & ~DSI_LPCLK_CTRL_AUTO_CLKLANE_CTRL_MASK) |
                       (enable ? DSI_LPCLK_CTRL_AUTO_CLKLANE_CTRL_MASK : 0U);
}

/**
 * @brief PHY_TMR_LPCLK_CFG (0x098) -- CLKLP2HS_TIME.
 * @param time CLKLP2HS_TIME value, range 0-1023.
 */
static inline void ll_dsi_set_dphy_clk_lp2hs_time(dsi_regs_t *dsix, uint16_t time)
{
    dsix->phy_tmr_lpclk_cfg = im_field_write_32(dsix->phy_tmr_lpclk_cfg,
                                                DSI_PHY_TMR_LPCLK_CLKLP2HS_TIME_MASK,
                                                DSI_PHY_TMR_LPCLK_CLKLP2HS_TIME_SHIFT,
                                                time);
}

/**
 * @brief PHY_TMR_LPCLK_CFG (0x098) -- CLKHS2LP_TIME.
 * @param time CLKHS2LP_TIME value, range 0-1023.
 */
static inline void ll_dsi_set_dphy_clk_hs2lp_time(dsi_regs_t *dsix, uint16_t time)
{
    dsix->phy_tmr_lpclk_cfg = im_field_write_32(dsix->phy_tmr_lpclk_cfg,
                                                DSI_PHY_TMR_LPCLK_CLKHS2LP_TIME_MASK,
                                                DSI_PHY_TMR_LPCLK_CLKHS2LP_TIME_SHIFT,
                                                time);
}

/**
 * @brief PHY_TMR_CFG (0x09C) -- MAX_RD_TIME.
 * @param time MAX_RD_TIME value, range 0-32767.
 */
static inline void ll_dsi_set_dphy_bta_time(dsi_regs_t *dsix, uint16_t time)
{
    dsix->phy_tmr_cfg = im_field_write_32(dsix->phy_tmr_cfg,
                                          DSI_PHY_TMR_MAX_RD_TIME_MASK,
                                          DSI_PHY_TMR_MAX_RD_TIME_SHIFT,
                                          time);
}

/**
 * @brief PHY_TMR_CFG (0x09C) -- PHY_LP2HS_TIME.
 * @param time PHY_LP2HS_TIME value, range 0-255.
 */
static inline void ll_dsi_set_dphy_lp2hs_time(dsi_regs_t *dsix, uint8_t time)
{
    dsix->phy_tmr_cfg = im_field_write_32(dsix->phy_tmr_cfg,
                                          DSI_PHY_TMR_LP2HS_TIME_MASK,
                                          DSI_PHY_TMR_LP2HS_TIME_SHIFT,
                                          time);
}

/**
 * @brief PHY_TMR_CFG (0x09C) -- PHY_HS2LP_TIME.
 * @param time PHY_HS2LP_TIME value, range 0-255.
 */
static inline void ll_dsi_set_dphy_hs2lp_time(dsi_regs_t *dsix, uint8_t time)
{
    dsix->phy_tmr_cfg = im_field_write_32(dsix->phy_tmr_cfg,
                                          DSI_PHY_TMR_HS2LP_TIME_MASK,
                                          DSI_PHY_TMR_HS2LP_TIME_SHIFT,
                                          time);
}

/**
 * @brief PHY_RSTZ (0x0A0) -- SHUTDOWNZ.
 * @param enable true to release PHY analog shutdown.
 */
static inline void ll_dsi_set_dphy_ana_state(dsi_regs_t *dsix, bool enable)
{
    dsix->phy_rstz = (dsix->phy_rstz & ~DSI_PHY_RSTZ_SHUTDOWNZ_MASK) |
                     (enable ? DSI_PHY_RSTZ_SHUTDOWNZ_MASK : 0U);
}

/**
 * @brief PHY_RSTZ (0x0A0) -- RSTZ.
 * @param enable true to release PHY digital reset.
 */
static inline void ll_dsi_set_dphy_dig_state(dsi_regs_t *dsix, bool enable)
{
    dsix->phy_rstz = (dsix->phy_rstz & ~DSI_PHY_RSTZ_RSTZ_MASK) |
                     (enable ? DSI_PHY_RSTZ_RSTZ_MASK : 0U);
}

/**
 * @brief PHY_RSTZ (0x0A0) -- ENABLECLK.
 * @param enable true to enable the PHY clock.
 */
static inline void ll_dsi_set_dphy_clk_enable(dsi_regs_t *dsix, bool enable)
{
    dsix->phy_rstz = (dsix->phy_rstz & ~DSI_PHY_RSTZ_ENABLECLK_MASK) |
                     (enable ? DSI_PHY_RSTZ_ENABLECLK_MASK : 0U);
}

/**
 * @brief PHY_RSTZ (0x0A0) -- FORCEPLL.
 * @param enable true to force the PHY PLL on.
 */
static inline void ll_dsi_set_dphy_force_pll(dsi_regs_t *dsix, bool enable)
{
    dsix->phy_rstz = (dsix->phy_rstz & ~DSI_PHY_RSTZ_FORCEPLL_MASK) |
                     (enable ? DSI_PHY_RSTZ_FORCEPLL_MASK : 0U);
}

/**
 * @brief PHY_IF_CFG (0x0A4) -- N_LANES.
 * @param lane_count Number of data lanes, range 1-2.
 */
static inline void ll_dsi_set_dphy_lane_count(dsi_regs_t *dsix, uint8_t lane_count)
{
    dsix->phy_if_cfg = im_field_write_32(dsix->phy_if_cfg,
                                         DSI_PHY_IF_CFG_N_LANES_MASK,
                                         DSI_PHY_IF_CFG_N_LANES_SHIFT,
                                         (uint32_t)lane_count - 1U);
}

/**
 * @brief PHY_IF_CFG (0x0A4) -- PHY_STOP_WAIT_TIME.
 * @param wait_time STOP_WAIT_TIME value, range 0-255.
 */
static inline void ll_dsi_set_dphy_stop_wait_time(dsi_regs_t *dsix, uint8_t wait_time)
{
    dsix->phy_if_cfg = im_field_write_32(dsix->phy_if_cfg,
                                         DSI_PHY_IF_CFG_STOP_WAIT_TIME_MASK,
                                         DSI_PHY_IF_CFG_STOP_WAIT_TIME_SHIFT,
                                         wait_time);
}

/**
 * @brief PHY_ULPS_CTRL (0x0A8) -- TXREQULPSCLK.
 * @param enable true to request clock-lane ULPS entry.
 */
static inline void ll_dsi_set_dphy_ulps_clk_request(dsi_regs_t *dsix, bool enable)
{
    dsix->phy_ulps_ctrl = (dsix->phy_ulps_ctrl & ~DSI_PHY_ULPS_CTRL_TXREQULPSCLK_MASK) |
                          (enable ? DSI_PHY_ULPS_CTRL_TXREQULPSCLK_MASK : 0U);
}

/**
 * @brief PHY_ULPS_CTRL (0x0A8) -- TXEXITULPSCLK.
 * @param enable true to request clock-lane ULPS exit.
 */
static inline void ll_dsi_set_dphy_ulps_clk_exit(dsi_regs_t *dsix, bool enable)
{
    dsix->phy_ulps_ctrl = (dsix->phy_ulps_ctrl & ~DSI_PHY_ULPS_CTRL_TXEXITULPSCLK_MASK) |
                          (enable ? DSI_PHY_ULPS_CTRL_TXEXITULPSCLK_MASK : 0U);
}

/**
 * @brief PHY_ULPS_CTRL (0x0A8) -- TXREQULPSLAN.
 * @param enable true to request data-lane ULPS entry.
 */
static inline void ll_dsi_set_dphy_ulps_lane_request(dsi_regs_t *dsix, bool enable)
{
    dsix->phy_ulps_ctrl = (dsix->phy_ulps_ctrl & ~DSI_PHY_ULPS_CTRL_TXREQULPSLAN_MASK) |
                          (enable ? DSI_PHY_ULPS_CTRL_TXREQULPSLAN_MASK : 0U);
}

/**
 * @brief PHY_ULPS_CTRL (0x0A8) -- TXEXITULPSLAN.
 * @param enable true to request data-lane ULPS exit.
 */
static inline void ll_dsi_set_dphy_ulps_lane_exit(dsi_regs_t *dsix, bool enable)
{
    dsix->phy_ulps_ctrl = (dsix->phy_ulps_ctrl & ~DSI_PHY_ULPS_CTRL_TXEXITULPSLAN_MASK) |
                          (enable ? DSI_PHY_ULPS_CTRL_TXEXITULPSLAN_MASK : 0U);
}

/**
 * @brief PHY_ULPS_CTRL (0x0A8).
 * @param mask Bitmask of DSI_PHY_ULPS_CTRL_*_MASK.
 */
static inline void ll_dsi_set_dphy_ulps_ctrl(dsi_regs_t *dsix, uint32_t mask)
{
    dsix->phy_ulps_ctrl = mask & DSI_PHY_ULPS_CTRL_MASK_ALL;
}

/**
 * @brief PHY_TX_TRIGGERS (0x0AC).
 * @param triggers PHY_TX_TRIGGERS value, range 0-15.
 */
static inline void ll_dsi_set_dphy_tx_triggers(dsi_regs_t *dsix, uint8_t triggers)
{
    dsix->phy_tx_triggers = im_field_write_32(dsix->phy_tx_triggers, DSI_PHY_TX_TRIGGERS_MASK,
                                              DSI_PHY_TX_TRIGGERS_SHIFT, triggers);
}

/** @brief PHY_STATUS (0x0B0). */
static inline uint32_t ll_dsi_get_dphy_status(const dsi_regs_t *dsix)
{
    return dsix->phy_status;
}

/**
 * @brief PHY_TST_CTRL0 (0x0B4) -- TESTCLR.
 * @param reset true to assert PHY test reset, false to release it.
 */
static inline void ll_dsi_phy_test_reset(dsi_regs_t *dsix, bool reset)
{
    dsix->phy_tst_ctrl0 = (dsix->phy_tst_ctrl0 & ~DSI_PHY_TST_CTRL0_TESTCLR_MASK) |
                          (reset ? DSI_PHY_TST_CTRL0_TESTCLR_MASK : 0U);
}

/**
 * @brief PHY_TST_CTRL0 (0x0B4) -- TESTCLK.
 * @param clock true to drive TESTCLK high, false to drive it low.
 */
static inline void ll_dsi_phy_test_clock(dsi_regs_t *dsix, bool clock)
{
    dsix->phy_tst_ctrl0 = (dsix->phy_tst_ctrl0 & ~DSI_PHY_TST_CTRL0_TESTCLK_MASK) |
                          (clock ? DSI_PHY_TST_CTRL0_TESTCLK_MASK : 0U);
}

/**
 * @brief PHY_TST_CTRL1 (0x0B8) -- TESTEN.
 * @param enable true to enable PHY test access.
 */
static inline void ll_dsi_phy_test_enable(dsi_regs_t *dsix, bool enable)
{
    dsix->phy_tst_ctrl1 = (dsix->phy_tst_ctrl1 & ~DSI_PHY_TST_CTRL1_TESTEN_MASK) |
                          (enable ? DSI_PHY_TST_CTRL1_TESTEN_MASK : 0U);
}

/**
 * @brief PHY_TST_CTRL1 (0x0B8) -- TESTDIN.
 * @param data TESTDIN value, range 0-255.
 */
static inline void ll_dsi_phy_test_write_data(dsi_regs_t *dsix, uint8_t data)
{
    dsix->phy_tst_ctrl1 = im_field_write_32(dsix->phy_tst_ctrl1,
                                            DSI_PHY_TST_CTRL1_TESTDIN_MASK,
                                            DSI_PHY_TST_CTRL1_TESTDIN_SHIFT,
                                            data);
}

/** @brief PHY_TST_CTRL1 (0x0B8) -- TESTDOUT. */
static inline uint8_t ll_dsi_phy_test_read_data(const dsi_regs_t *dsix)
{
    return (uint8_t)im_field_read_32(dsix->phy_tst_ctrl1,
                                     DSI_PHY_TST_CTRL1_TESTDOUT_MASK,
                                     DSI_PHY_TST_CTRL1_TESTDOUT_SHIFT);
}

/** @brief INT_ST0 (0x0BC). */
static inline uint32_t ll_dsi_get_irq_status0(const dsi_regs_t *dsix)
{
    return dsix->int_st0;
}

/** @brief INT_ST1 (0x0C0). */
static inline uint32_t ll_dsi_get_irq_status1(const dsi_regs_t *dsix)
{
    return dsix->int_st1;
}

/**
 * @brief INT_MSK0 (0x0C4).
 * @param mask Bitmask of DSI_INT0_*_MASK.
 */
static inline void ll_dsi_set_irq_mask0(dsi_regs_t *dsix, uint32_t mask)
{
    dsix->int_msk0 = mask & DSI_INT0_MASK_ALL;
}

/**
 * @brief INT_MSK1 (0x0C8).
 * @param mask Bitmask of DSI_INT1_*_MASK.
 */
static inline void ll_dsi_set_irq_mask1(dsi_regs_t *dsix, uint32_t mask)
{
    dsix->int_msk1 = mask & DSI_INT1_MASK_ALL;
}

/** @brief INT_MSK0 (0x0C4). */
static inline uint32_t ll_dsi_get_irq_mask0(const dsi_regs_t *dsix)
{
    return dsix->int_msk0;
}

/** @brief INT_MSK1 (0x0C8). */
static inline uint32_t ll_dsi_get_irq_mask1(const dsi_regs_t *dsix)
{
    return dsix->int_msk1;
}

/**
 * @brief INT_FORCE0 (0x0D8).
 * @param mask Bitmask of DSI_INT0_*_MASK.
 */
static inline void ll_dsi_force_irq0(dsi_regs_t *dsix, uint32_t mask)
{
    dsix->int_force0 = mask & DSI_INT0_MASK_ALL;
}

/**
 * @brief INT_FORCE1 (0x0DC).
 * @param mask Bitmask of DSI_INT1_*_MASK.
 */
static inline void ll_dsi_force_irq1(dsi_regs_t *dsix, uint32_t mask)
{
    dsix->int_force1 = mask & DSI_INT1_MASK_ALL;
}

/**
 * @brief VID_SHADOW_CTRL (0x100).
 * @param value Bitmask of DSI_VID_SHADOW_CTRL_*_MASK.
 */
static inline void ll_dsi_set_video_shadow_ctrl(dsi_regs_t *dsix, uint32_t value)
{
    dsix->vid_shadow_ctrl = value & DSI_VID_SHADOW_CTRL_MASK_ALL;
}

/**
 * @brief VID_SHADOW_CTRL (0x100) -- EN.
 * @param enable true to enable video shadow registers.
 */
static inline void ll_dsi_set_video_shadow_enable(dsi_regs_t *dsix, bool enable)
{
    dsix->vid_shadow_ctrl = (dsix->vid_shadow_ctrl & ~DSI_VID_SHADOW_CTRL_EN_MASK) |
                            (enable ? DSI_VID_SHADOW_CTRL_EN_MASK : 0U);
}

/** @brief VID_SHADOW_CTRL (0x100) -- REQ. */
static inline void ll_dsi_request_video_shadow_update(dsi_regs_t *dsix)
{
    dsix->vid_shadow_ctrl |= DSI_VID_SHADOW_CTRL_REQ_MASK;
}

/** @brief VID_SHADOW_CTRL (0x100) -- PIN_REQ. */
static inline void ll_dsi_request_video_shadow_pin_update(dsi_regs_t *dsix)
{
    dsix->vid_shadow_ctrl |= DSI_VID_SHADOW_CTRL_PIN_REQ_MASK;
}

#ifdef __cplusplus
}
#endif

#endif /* LL_DSI_H */
