/**
 * @file ll_dphy_tx.h
 * @brief Low-level register field helpers for the G32S10 MIPI D-PHY TX.
 */
#ifndef LL_DPHY_TX_H
#define LL_DPHY_TX_H

#include "dphy_tx_regs.h"
#include "im_field.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief D-PHY TX lane register block selector. */
typedef enum {
    DPHY_TX_CLK_LANE = 0,
    DPHY_TX_DATA_LANE0,
    DPHY_TX_DATA_LANE1,
} dphy_tx_lane_t;

/** @brief Check whether the register base is MIPI_DPHY_TX. */
static inline bool ll_dphy_tx_is_instance(const dphy_tx_regs_t *phyx)
{
    return phyx == MIPI_DPHY_TX;
}

/** @brief Select clock lane or data lane register block. */
static inline dphy_tx_lane_regs_t *ll_dphy_tx_get_lane(dphy_tx_regs_t *phyx, dphy_tx_lane_t lane)
{
    switch (lane) {
    case DPHY_TX_CLK_LANE:
        return &phyx->clk_lane;
    case DPHY_TX_DATA_LANE0:
        return &phyx->data_lane0;
    case DPHY_TX_DATA_LANE1:
        return &phyx->data_lane1;
    default:
        return NULL;
    }
}

/**
 * @brief ANA_REG00 (0x000).
 * @param value Full ANA_REG00 value, including required default bits.
 */
static inline void ll_dphy_tx_write_ana_reg00(dphy_tx_regs_t *phyx, uint32_t value)
{
    phyx->ana_reg00 = value;
}

/** @brief ANA_REG00 (0x000). */
static inline uint32_t ll_dphy_tx_read_ana_reg00(const dphy_tx_regs_t *phyx)
{
    return phyx->ana_reg00;
}

/**
 * @brief ANA_REG01 (0x004).
 * @param value Full ANA_REG01 value, including required default bits.
 */
static inline void ll_dphy_tx_write_ana_reg01(dphy_tx_regs_t *phyx, uint32_t value)
{
    phyx->ana_reg01 = value;
}

/** @brief ANA_REG01 (0x004). */
static inline uint32_t ll_dphy_tx_read_ana_reg01(const dphy_tx_regs_t *phyx)
{
    return phyx->ana_reg01;
}

/**
 * @brief ANA_REG03 (0x00C) -- PREDIV.
 * @param value PREDIV value, range 0-31.
 */
static inline void ll_dphy_tx_set_prediv(dphy_tx_regs_t *phyx, uint8_t value)
{
    phyx->ana_reg03 = im_field_write_32(phyx->ana_reg03,
                                        DPHY_TX_ANA_REG03_PREDIV_MASK,
                                        DPHY_TX_ANA_REG03_PREDIV_SHIFT,
                                        value);
}

/**
 * @brief ANA_REG03 (0x00C)/ANA_REG04 (0x010) -- FBDIV.
 * @param value FBDIV value, range 0-511.
 */
static inline void ll_dphy_tx_set_fbdiv(dphy_tx_regs_t *phyx, uint16_t value)
{
    phyx->ana_reg03 = (phyx->ana_reg03 & ~DPHY_TX_ANA_REG03_FBDIV_8_MASK) |
                      (((uint32_t)value >> 3U) & DPHY_TX_ANA_REG03_FBDIV_8_MASK);
    phyx->ana_reg04 = im_field_write_32(phyx->ana_reg04,
                                        DPHY_TX_ANA_REG04_FBDIV_7_0_MASK,
                                        DPHY_TX_ANA_REG04_FBDIV_7_0_SHIFT,
                                        value);
}

/**
 * @brief ANA_REG05 (0x014) -- PHASE.
 * @param value PHASE value, range 0-7.
 */
static inline void ll_dphy_tx_set_clk_phase(dphy_tx_regs_t *phyx, uint8_t value)
{
    phyx->ana_reg05 = im_field_write_32(phyx->ana_reg05,
                                        DPHY_TX_ANA_REG05_PHASE_MASK,
                                        DPHY_TX_ANA_REG05_PHASE_SHIFT,
                                        value);
}

/**
 * @brief ANA_REG06 (0x018) -- LDO_REF_SEL.
 * @param value LDO_REF_SEL value, range 0-3.
 */
static inline void ll_dphy_tx_set_ldo_ref_sel(dphy_tx_regs_t *phyx, uint8_t value)
{
    uint32_t reg;

    reg = phyx->ana_reg06 & ~(DPHY_TX_ANA_REG06_LDO_REF_SEL_0_MASK |
                              DPHY_TX_ANA_REG06_LDO_REF_SEL_1_MASK);
    if ((value & 0x1U) != 0U) {
        reg |= DPHY_TX_ANA_REG06_LDO_REF_SEL_0_MASK;
    }
    if ((value & 0x2U) != 0U) {
        reg |= DPHY_TX_ANA_REG06_LDO_REF_SEL_1_MASK;
    }
    phyx->ana_reg06 = reg;
}

/**
 * @brief ANA_REG08 (0x020) -- DATA_LANE_VOD.
 * @param value DATA_LANE_VOD value, range 0-15.
 */
static inline void ll_dphy_tx_set_data_lane_vod(dphy_tx_regs_t *phyx, uint8_t value)
{
    phyx->ana_reg08 = im_field_write_32(phyx->ana_reg08,
                                        DPHY_TX_ANA_REG08_DATA_LANE_VOD_MASK,
                                        DPHY_TX_ANA_REG08_DATA_LANE_VOD_SHIFT,
                                        value);
}

/**
 * @brief ANA_REG08 (0x020) -- PLL_LOWCLKEN.
 * @param enable true to enable PLL low-clock mode.
 */
static inline void ll_dphy_tx_set_pll_lowclk_enable(dphy_tx_regs_t *phyx, bool enable)
{
    if (enable) {
        phyx->ana_reg08 |= DPHY_TX_ANA_REG08_PLL_LOWCLKEN_MASK;
    } else {
        phyx->ana_reg08 &= ~DPHY_TX_ANA_REG08_PLL_LOWCLKEN_MASK;
    }
}

/**
 * @brief ANA_REG09 (0x024) -- LPTX_DRIVE_ZP/LPTX_DRIVE_ZN.
 * @param zp LPTX_DRIVE_ZP value, range 0-15.
 * @param zn LPTX_DRIVE_ZN value, range 0-15.
 */
static inline void ll_dphy_tx_set_lptx_drive(dphy_tx_regs_t *phyx, uint8_t zp, uint8_t zn)
{
    uint32_t reg = phyx->ana_reg09;

    reg = im_field_write_32(reg,
                            DPHY_TX_ANA_REG09_LPTX_DRIVE_ZP_MASK,
                            DPHY_TX_ANA_REG09_LPTX_DRIVE_ZP_SHIFT,
                            zp);
    reg = im_field_write_32(reg,
                            DPHY_TX_ANA_REG09_LPTX_DRIVE_ZN_MASK,
                            DPHY_TX_ANA_REG09_LPTX_DRIVE_ZN_SHIFT,
                            zn);
    phyx->ana_reg09 = reg;
}

/**
 * @brief ANA_REG0B (0x02C) -- CLK_LANE_VOD.
 * @param value CLK_LANE_VOD value, range 0-15.
 */
static inline void ll_dphy_tx_set_clk_lane_vod(dphy_tx_regs_t *phyx, uint8_t value)
{
    phyx->ana_reg0b = im_field_write_32(phyx->ana_reg0b,
                                        DPHY_TX_ANA_REG0B_CLK_LANE_VOD_MASK,
                                        DPHY_TX_ANA_REG0B_CLK_LANE_VOD_SHIFT,
                                        value);
}

/**
 * @brief ANA_REG11 (0x044) -- DL_PHASE.
 * @param value DL_PHASE value, range 0-3.
 */
static inline void ll_dphy_tx_set_data_lane_phase(dphy_tx_regs_t *phyx, uint8_t value)
{
    phyx->ana_reg11 = im_field_write_32(phyx->ana_reg11,
                                        DPHY_TX_ANA_REG11_DL_PHASE_MASK,
                                        DPHY_TX_ANA_REG11_DL_PHASE_SHIFT,
                                        value);
}

/**
 * @brief ANA_REG17 (0x05C) -- LDO_1V2.
 * @param value LDO_1V2 value, range 0-255.
 */
static inline void ll_dphy_tx_set_ldo_1v2(dphy_tx_regs_t *phyx, uint8_t value)
{
    phyx->ana_reg17 = im_field_write_32(phyx->ana_reg17,
                                        DPHY_TX_ANA_REG17_LDO_1V2_MASK,
                                        DPHY_TX_ANA_REG17_LDO_1V2_SHIFT,
                                        value);
}

/**
 * @brief ANA_REG18 (0x060) -- CK_LANE/LANE0/LANE1 PRE_EMPHASIS enable.
 * @param clk_lane true to enable clock-lane pre-emphasis.
 * @param data_lane0 true to enable data-lane 0 pre-emphasis.
 * @param data_lane1 true to enable data-lane 1 pre-emphasis.
 */
static inline void ll_dphy_tx_set_pre_emphasis_enable(dphy_tx_regs_t *phyx, bool clk_lane,
                                                      bool data_lane0, bool data_lane1)
{
    uint32_t reg;

    reg = phyx->ana_reg18 & ~(DPHY_TX_ANA_REG18_CK_LANE_PRE_EMPHASIS_MASK |
                              DPHY_TX_ANA_REG18_LANE0_PRE_EMPHASIS_MASK |
                              DPHY_TX_ANA_REG18_LANE1_PRE_EMPHASIS_MASK);
    if (clk_lane) {
        reg |= DPHY_TX_ANA_REG18_CK_LANE_PRE_EMPHASIS_MASK;
    }
    if (data_lane0) {
        reg |= DPHY_TX_ANA_REG18_LANE0_PRE_EMPHASIS_MASK;
    }
    if (data_lane1) {
        reg |= DPHY_TX_ANA_REG18_LANE1_PRE_EMPHASIS_MASK;
    }
    phyx->ana_reg18 = reg;
}

/**
 * @brief ANA_REG19 (0x064) -- CK_LANE_PRE_EMPHASIS.
 * @param value CK_LANE_PRE_EMPHASIS value, range 0-3.
 */
static inline void ll_dphy_tx_set_clk_lane_pre_emphasis(dphy_tx_regs_t *phyx, uint8_t value)
{
    phyx->ana_reg19 = im_field_write_32(phyx->ana_reg19,
                                        DPHY_TX_ANA_REG19_CK_LANE_PRE_EMPHASIS_MASK,
                                        DPHY_TX_ANA_REG19_CK_LANE_PRE_EMPHASIS_SHIFT,
                                        value);
}

/**
 * @brief ANA_REG1A (0x068) -- LANE0_PRE_EMPHASIS.
 * @param value LANE0_PRE_EMPHASIS value, range 0-3.
 */
static inline void ll_dphy_tx_set_data_lane0_pre_emphasis(dphy_tx_regs_t *phyx, uint8_t value)
{
    phyx->ana_reg1a = im_field_write_32(phyx->ana_reg1a,
                                        DPHY_TX_ANA_REG1A_LANE0_PRE_EMPHASIS_MASK,
                                        DPHY_TX_ANA_REG1A_LANE0_PRE_EMPHASIS_SHIFT,
                                        value);
}

/**
 * @brief ANA_REG1B (0x06C) -- LANE1_PRE_EMPHASIS.
 * @param value LANE1_PRE_EMPHASIS value, range 0-3.
 */
static inline void ll_dphy_tx_set_data_lane1_pre_emphasis(dphy_tx_regs_t *phyx, uint8_t value)
{
    phyx->ana_reg1b = im_field_write_32(phyx->ana_reg1b,
                                        DPHY_TX_ANA_REG1B_LANE1_PRE_EMPHASIS_MASK,
                                        DPHY_TX_ANA_REG1B_LANE1_PRE_EMPHASIS_SHIFT,
                                        value);
}

/**
 * @brief ANA_REG1E (0x078) -- POST_DIV.
 * @param value POST_DIV value, range 0-31.
 */
static inline void ll_dphy_tx_set_post_divider(dphy_tx_regs_t *phyx, uint8_t value)
{
    phyx->ana_reg1e = im_field_write_32(phyx->ana_reg1e,
                                        DPHY_TX_ANA_REG1E_POST_DIV_MASK,
                                        DPHY_TX_ANA_REG1E_POST_DIV_SHIFT,
                                        value);
}

/**
 * @brief ANA_REG1E (0x078) -- PLL_MODE.
 * @param value PLL_MODE value, range 0-3.
 */
static inline void ll_dphy_tx_set_pll_mode(dphy_tx_regs_t *phyx, uint8_t value)
{
    phyx->ana_reg1e = im_field_write_32(phyx->ana_reg1e,
                                        DPHY_TX_ANA_REG1E_PLL_MODE_MASK,
                                        DPHY_TX_ANA_REG1E_PLL_MODE_SHIFT,
                                        value);
}

/**
 * @brief DIG_REG00 (0x080) -- RESET release.
 * @param release true to release digital reset.
 */
static inline void ll_dphy_tx_set_digital_reset_release(dphy_tx_regs_t *phyx, bool release)
{
    if (release) {
        phyx->dig_reg00 |= DPHY_TX_DIG_REG00_RESET_MASK;
    } else {
        phyx->dig_reg00 &= ~DPHY_TX_DIG_REG00_RESET_MASK;
    }
}

/**
 * @brief DIG_REG14 (0x0D0) -- TCLKPRE.
 * @param value TCLKPRE value, range 0-255.
 */
static inline void ll_dphy_tx_set_dig_reg14_tclkpre(dphy_tx_regs_t *phyx, uint8_t value)
{
    phyx->dig_reg14 = im_field_write_32(phyx->dig_reg14,
                                        DPHY_TX_DIG_REG14_TCLKPRE_MASK,
                                        DPHY_TX_DIG_REG14_TCLKPRE_SHIFT,
                                        value);
}

/**
 * @brief DIG_REG15 (0x0D4) -- TCLKPRE.
 * @param value TCLKPRE value, range 0-3.
 */
static inline void ll_dphy_tx_set_dig_reg15_tclkpre(dphy_tx_regs_t *phyx, uint8_t value)
{
    phyx->dig_reg15 = im_field_write_32(phyx->dig_reg15,
                                        DPHY_TX_DIG_REG15_TCLKPRE_MASK,
                                        DPHY_TX_DIG_REG15_TCLKPRE_SHIFT,
                                        value);
}

/**
 * @brief LANE_REG00 (0x000) -- SWAP_EN.
 * @param enable true to enable P/N lane swap.
 */
static inline void ll_dphy_tx_set_lane_swap(dphy_tx_lane_regs_t *lane, bool enable)
{
    if (enable) {
        lane->lane_reg00 |= DPHY_TX_LANE_REG00_SWAP_EN_MASK;
    } else {
        lane->lane_reg00 &= ~DPHY_TX_LANE_REG00_SWAP_EN_MASK;
    }
}

/**
 * @brief LANE_REG05 (0x014) -- HS_TLPX.
 * @param value HS_TLPX value, range 0-63.
 */
static inline void ll_dphy_tx_set_lane_tlpx(dphy_tx_lane_regs_t *lane, uint8_t value)
{
    lane->lane_reg05 = im_field_write_32(lane->lane_reg05,
                                         DPHY_TX_LANE_REG05_HS_TLPX_MASK,
                                         DPHY_TX_LANE_REG05_HS_TLPX_SHIFT,
                                         value);
}

/**
 * @brief LANE_REG06 (0x018) -- HS_THS_PREPARE.
 * @param value HS_THS_PREPARE value, range 0-127.
 */
static inline void ll_dphy_tx_set_lane_ths_prepare(dphy_tx_lane_regs_t *lane, uint8_t value)
{
    lane->lane_reg06 = im_field_write_32(lane->lane_reg06,
                                         DPHY_TX_LANE_REG06_HS_THS_PREPARE_MASK,
                                         DPHY_TX_LANE_REG06_HS_THS_PREPARE_SHIFT,
                                         value);
}

/**
 * @brief LANE_REG06 (0x018)/LANE_REG07 (0x01C) -- HS_THS_ZERO.
 * @param value HS_THS_ZERO value, range 0-127.
 */
static inline void ll_dphy_tx_set_lane_ths_zero(dphy_tx_lane_regs_t *lane, uint8_t value)
{
    lane->lane_reg06 = (lane->lane_reg06 & ~DPHY_TX_LANE_REG06_HS_THS_ZERO_6_MASK) |
                       (((uint32_t)value << 1U) & DPHY_TX_LANE_REG06_HS_THS_ZERO_6_MASK);
    lane->lane_reg07 = (lane->lane_reg07 & ~DPHY_TX_LANE_REG07_HS_THS_ZERO_5_0_MASK) |
                       ((uint32_t)value & DPHY_TX_LANE_REG07_HS_THS_ZERO_5_0_MASK);
}

/**
 * @brief LANE_REG08 (0x020) -- HS_THS_TRAIL.
 * @param value HS_THS_TRAIL value, range 0-127.
 */
static inline void ll_dphy_tx_set_lane_ths_trail(dphy_tx_lane_regs_t *lane, uint8_t value)
{
    lane->lane_reg08 = im_field_write_32(lane->lane_reg08,
                                         DPHY_TX_LANE_REG08_HS_THS_TRAIL_MASK,
                                         DPHY_TX_LANE_REG08_HS_THS_TRAIL_SHIFT,
                                         value);
}

/**
 * @brief LANE_REG09 (0x024)/LANE_REG11 (0x044) -- HS_THS_EXIT.
 * @param value HS_THS_EXIT value, range 0-63.
 */
static inline void ll_dphy_tx_set_lane_ths_exit(dphy_tx_lane_regs_t *lane, uint8_t value)
{
    lane->lane_reg09 = (lane->lane_reg09 & ~DPHY_TX_LANE_REG09_HS_THS_EXIT_4_0_MASK) |
                       ((uint32_t)value & DPHY_TX_LANE_REG09_HS_THS_EXIT_4_0_MASK);
    lane->lane_reg11 = (lane->lane_reg11 & ~DPHY_TX_LANE_REG11_HS_THS_EXIT_5_MASK) |
                       (((uint32_t)value << 1U) & DPHY_TX_LANE_REG11_HS_THS_EXIT_5_MASK);
}

/**
 * @brief LANE_REG09 (0x024) -- TCLKPRE.
 * @param value TCLKPRE value, range 0-7.
 */
static inline void ll_dphy_tx_set_lane_reg09_tclkpre(dphy_tx_lane_regs_t *lane, uint8_t value)
{
    lane->lane_reg09 = im_field_write_32(lane->lane_reg09,
                                         DPHY_TX_LANE_REG09_TCLKPRE_MASK,
                                         DPHY_TX_LANE_REG09_TCLKPRE_SHIFT,
                                         value);
}

/**
 * @brief LANE_REG0C (0x030) -- TX_PPI_SYNC_EN.
 * @param enable true to enable lane PPI sync.
 */
static inline void ll_dphy_tx_set_lane_ppi_sync_enable(dphy_tx_lane_regs_t *lane, bool enable)
{
    if (enable) {
        lane->lane_reg0c |= DPHY_TX_LANE_REG0C_TX_PPI_SYNC_EN_MASK;
    } else {
        lane->lane_reg0c &= ~DPHY_TX_LANE_REG0C_TX_PPI_SYNC_EN_MASK;
    }
}

/**
 * @brief LANE_REG0E (0x038) -- HS_TCLK_PRE.
 * @param value HS_TCLK_PRE value, range 0-15.
 */
static inline void ll_dphy_tx_set_lane_hs_tclk_pre(dphy_tx_lane_regs_t *lane, uint8_t value)
{
    lane->lane_reg0e = im_field_write_32(lane->lane_reg0e,
                                         DPHY_TX_LANE_REG0E_HS_TCLK_PRE_MASK,
                                         DPHY_TX_LANE_REG0E_HS_TCLK_PRE_SHIFT,
                                         value);
}

/**
 * @brief LANE_REG0A (0x028)/LANE_REG10 (0x040) -- HS_TCLK_POST.
 * @param value HS_TCLK_POST value, range 0-63.
 */
static inline void ll_dphy_tx_set_lane_tclk_post(dphy_tx_lane_regs_t *lane, uint8_t value)
{
    lane->lane_reg0a = (lane->lane_reg0a & ~DPHY_TX_LANE_REG0A_HS_TCLK_POST_3_0_MASK) |
                       ((uint32_t)value & DPHY_TX_LANE_REG0A_HS_TCLK_POST_3_0_MASK);
    lane->lane_reg10 = (lane->lane_reg10 & ~DPHY_TX_LANE_REG10_HS_TCLK_POST_5_4_MASK) |
                       (((uint32_t)value << 2U) & DPHY_TX_LANE_REG10_HS_TCLK_POST_5_4_MASK);
}

/**
 * @brief LANE_REG10 (0x040) -- HS_TTA_GO.
 * @param value HS_TTA_GO value, range 0-63.
 */
static inline void ll_dphy_tx_set_lane_tta_go(dphy_tx_lane_regs_t *lane, uint8_t value)
{
    lane->lane_reg10 = im_field_write_32(lane->lane_reg10,
                                         DPHY_TX_LANE_REG10_HS_TTA_GO_MASK,
                                         DPHY_TX_LANE_REG10_HS_TTA_GO_SHIFT,
                                         value);
}

/**
 * @brief LANE_REG11 (0x044) -- HS_TTA_SURE.
 * @param value HS_TTA_SURE value, range 0-63.
 */
static inline void ll_dphy_tx_set_lane_tta_sure(dphy_tx_lane_regs_t *lane, uint8_t value)
{
    lane->lane_reg11 = im_field_write_32(lane->lane_reg11,
                                         DPHY_TX_LANE_REG11_HS_TTA_SURE_MASK,
                                         DPHY_TX_LANE_REG11_HS_TTA_SURE_SHIFT,
                                         value);
}

/**
 * @brief LANE_REG12 (0x048) -- HS_TTA_WAIT.
 * @param value HS_TTA_WAIT value, range 0-63.
 */
static inline void ll_dphy_tx_set_lane_tta_wait(dphy_tx_lane_regs_t *lane, uint8_t value)
{
    lane->lane_reg12 = im_field_write_32(lane->lane_reg12,
                                         DPHY_TX_LANE_REG12_HS_TTA_WAIT_MASK,
                                         DPHY_TX_LANE_REG12_HS_TTA_WAIT_SHIFT,
                                         value);
}

/**
 * @brief LANE_REG1C (0x070) -- TCLKPRE_LOW.
 * @param value TCLKPRE_LOW value, range 0-7.
 */
static inline void ll_dphy_tx_set_lane_tclkpre_low(dphy_tx_lane_regs_t *lane, uint8_t value)
{
    lane->lane_reg1c = im_field_write_32(lane->lane_reg1c,
                                         DPHY_TX_LANE_REG1C_TCLKPRE_LOW_MASK,
                                         DPHY_TX_LANE_REG1C_TCLKPRE_LOW_SHIFT,
                                         value);
}

/**
 * @brief LANE_REG1C (0x070) -- TCLKPRE_HIGH.
 * @param value TCLKPRE_HIGH value, range 0-7.
 */
static inline void ll_dphy_tx_set_lane_tclkpre_high(dphy_tx_lane_regs_t *lane, uint8_t value)
{
    lane->lane_reg1c = im_field_write_32(lane->lane_reg1c,
                                         DPHY_TX_LANE_REG1C_TCLKPRE_HIGH_MASK,
                                         DPHY_TX_LANE_REG1C_TCLKPRE_HIGH_SHIFT,
                                         value);
}

/**
 * @brief LANE_REG1F (0x07C) -- TCLKPRE.
 * @param value TCLKPRE value, range 0-15.
 */
static inline void ll_dphy_tx_set_lane_tclkpre_tail(dphy_tx_lane_regs_t *lane, uint8_t value)
{
    lane->lane_reg1f = im_field_write_32(lane->lane_reg1f,
                                         DPHY_TX_LANE_REG1F_TCLKPRE_MASK,
                                         DPHY_TX_LANE_REG1F_TCLKPRE_SHIFT,
                                         value);
}

/**
 * @brief TTL_REG00 (0x380) -- TTL_RST release.
 * @param release true to release TTL reset.
 */
static inline void ll_dphy_tx_set_ttl_reset_release(dphy_tx_regs_t *phyx, bool release)
{
    if (release) {
        phyx->ttl_reg00 |= DPHY_TX_TTL_REG00_TTL_RST_MASK;
    } else {
        phyx->ttl_reg00 &= ~DPHY_TX_TTL_REG00_TTL_RST_MASK;
    }
}

/**
 * @brief TTL_REG03 (0x38C).
 * @param value Full TTL_REG03 value, including required default bits.
 */
static inline void ll_dphy_tx_write_ttl_reg03(dphy_tx_regs_t *phyx, uint32_t value)
{
    phyx->ttl_reg03 = value;
}

/** @brief TTL_REG03 (0x38C). */
static inline uint32_t ll_dphy_tx_read_ttl_reg03(const dphy_tx_regs_t *phyx)
{
    return phyx->ttl_reg03;
}

/**
 * @brief TTL_REG05 (0x394) -- CLKP/CLKN_IMPEDANCE.
 * @param clkp CLKP_IMPEDANCE value, range 0-15.
 * @param clkn CLKN_IMPEDANCE value, range 0-15.
 */
static inline void ll_dphy_tx_set_ttl_clk_impedance(dphy_tx_regs_t *phyx, uint8_t clkp,
                                                    uint8_t clkn)
{
    uint32_t reg = phyx->ttl_reg05;

    reg = im_field_write_32(reg,
                            DPHY_TX_TTL_REG05_CLKP_IMPEDANCE_MASK,
                            DPHY_TX_TTL_REG05_CLKP_IMPEDANCE_SHIFT,
                            clkp);
    reg = im_field_write_32(reg,
                            DPHY_TX_TTL_REG05_CLKN_IMPEDANCE_MASK,
                            DPHY_TX_TTL_REG05_CLKN_IMPEDANCE_SHIFT,
                            clkn);
    phyx->ttl_reg05 = reg;
}

/**
 * @brief TTL_REG0B (0x3AC).
 * @param value Full TTL_REG0B value, including required default bits.
 */
static inline void ll_dphy_tx_write_ttl_reg0b(dphy_tx_regs_t *phyx, uint32_t value)
{
    phyx->ttl_reg0b = value;
}

/** @brief TTL_REG0B (0x3AC). */
static inline uint32_t ll_dphy_tx_read_ttl_reg0b(const dphy_tx_regs_t *phyx)
{
    return phyx->ttl_reg0b;
}

/**
 * @brief TTL_REG0C (0x3B0) -- DATAP0/DATAN0_IMPEDANCE.
 * @param datap DATAP0_IMPEDANCE value, range 0-15.
 * @param datan DATAN0_IMPEDANCE value, range 0-15.
 */
static inline void ll_dphy_tx_set_ttl_data0_impedance(dphy_tx_regs_t *phyx, uint8_t datap,
                                                      uint8_t datan)
{
    uint32_t reg = phyx->ttl_reg0c;

    reg = im_field_write_32(reg,
                            DPHY_TX_TTL_REG0C_DATAP0_IMPEDANCE_MASK,
                            DPHY_TX_TTL_REG0C_DATAP0_IMPEDANCE_SHIFT,
                            datap);
    reg = im_field_write_32(reg,
                            DPHY_TX_TTL_REG0C_DATAN0_IMPEDANCE_MASK,
                            DPHY_TX_TTL_REG0C_DATAN0_IMPEDANCE_SHIFT,
                            datan);
    phyx->ttl_reg0c = reg;
}

/**
 * @brief TTL_REG0D (0x3B4) -- DATAP1/DATAN1_IMPEDANCE.
 * @param datap DATAP1_IMPEDANCE value, range 0-15.
 * @param datan DATAN1_IMPEDANCE value, range 0-15.
 */
static inline void ll_dphy_tx_set_ttl_data1_impedance(dphy_tx_regs_t *phyx, uint8_t datap,
                                                      uint8_t datan)
{
    uint32_t reg = phyx->ttl_reg0d;

    reg = im_field_write_32(reg,
                            DPHY_TX_TTL_REG0D_DATAP1_IMPEDANCE_MASK,
                            DPHY_TX_TTL_REG0D_DATAP1_IMPEDANCE_SHIFT,
                            datap);
    reg = im_field_write_32(reg,
                            DPHY_TX_TTL_REG0D_DATAN1_IMPEDANCE_MASK,
                            DPHY_TX_TTL_REG0D_DATAN1_IMPEDANCE_SHIFT,
                            datan);
    phyx->ttl_reg0d = reg;
}

#ifdef __cplusplus
}
#endif

#endif /* LL_DPHY_TX_H */
