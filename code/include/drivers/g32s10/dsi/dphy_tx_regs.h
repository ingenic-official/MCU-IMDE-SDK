/**
 * @file dphy_tx_regs.h
 * @brief G32S10 MIPI D-PHY TX register layout.
 */
#ifndef G32S10_DPHY_TX_REGS_H
#define G32S10_DPHY_TX_REGS_H

#include "base.h"
#include "im_reg.h"
#include "im_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief G32S10 MIPI D-PHY TX lane register layout.
 */
struct dphy_tx_lane_regs {
    __IO uint32_t lane_reg00; /**< 0x000 Lane register 00. */
    uint32_t reserved_0[4];   /**< 0x004-0x010 Reserved. */
    __IO uint32_t lane_reg05; /**< 0x014 Lane register 05. */
    __IO uint32_t lane_reg06; /**< 0x018 Lane register 06. */
    __IO uint32_t lane_reg07; /**< 0x01C Lane register 07. */
    __IO uint32_t lane_reg08; /**< 0x020 Lane register 08. */
    __IO uint32_t lane_reg09; /**< 0x024 Lane register 09. */
    __IO uint32_t lane_reg0a; /**< 0x028 Lane register 0A. */
    uint32_t reserved_1[1];   /**< 0x02C Reserved. */
    __IO uint32_t lane_reg0c; /**< 0x030 Lane register 0C. */
    uint32_t reserved_2[1];   /**< 0x034 Reserved. */
    __IO uint32_t lane_reg0e; /**< 0x038 Lane register 0E. */
    uint32_t reserved_3[1];   /**< 0x03C Reserved. */
    __IO uint32_t lane_reg10; /**< 0x040 Lane register 10. */
    __IO uint32_t lane_reg11; /**< 0x044 Lane register 11. */
    __IO uint32_t lane_reg12; /**< 0x048 Lane register 12. */
    uint32_t reserved_4[9];   /**< 0x04C-0x06C Reserved. */
    __IO uint32_t lane_reg1c; /**< 0x070 Lane register 1C. */
    uint32_t reserved_5[2];   /**< 0x074-0x078 Reserved. */
    __IO uint32_t lane_reg1f; /**< 0x07C Lane register 1F. */
};

/** @brief MIPI D-PHY TX lane register block type. */
typedef struct dphy_tx_lane_regs dphy_tx_lane_regs_t;

/**
 * @brief G32S10 MIPI D-PHY TX register layout.
 */
struct dphy_tx_regs {
    __IO uint32_t ana_reg00;        /**< 0x000 Analog register 00. */
    __IO uint32_t ana_reg01;        /**< 0x004 Analog register 01. */
    uint32_t reserved_0[1];         /**< 0x008 Reserved. */
    __IO uint32_t ana_reg03;        /**< 0x00C Analog register 03. */
    __IO uint32_t ana_reg04;        /**< 0x010 Analog register 04. */
    __IO uint32_t ana_reg05;        /**< 0x014 Analog register 05. */
    __IO uint32_t ana_reg06;        /**< 0x018 Analog register 06. */
    uint32_t reserved_1[1];         /**< 0x01C Reserved. */
    __IO uint32_t ana_reg08;        /**< 0x020 Analog register 08. */
    __IO uint32_t ana_reg09;        /**< 0x024 Analog register 09. */
    uint32_t reserved_2[1];         /**< 0x028 Reserved. */
    __IO uint32_t ana_reg0b;        /**< 0x02C Analog register 0B. */
    uint32_t reserved_3[5];         /**< 0x030-0x040 Reserved. */
    __IO uint32_t ana_reg11;        /**< 0x044 Analog register 11. */
    uint32_t reserved_4[5];         /**< 0x048-0x058 Reserved. */
    __IO uint32_t ana_reg17;        /**< 0x05C Analog register 17. */
    __IO uint32_t ana_reg18;        /**< 0x060 Analog register 18. */
    __IO uint32_t ana_reg19;        /**< 0x064 Analog register 19. */
    __IO uint32_t ana_reg1a;        /**< 0x068 Analog register 1A. */
    __IO uint32_t ana_reg1b;        /**< 0x06C Analog register 1B. */
    uint32_t reserved_5[2];         /**< 0x070-0x074 Reserved. */
    __IO uint32_t ana_reg1e;        /**< 0x078 Analog register 1E. */
    uint32_t reserved_6[1];         /**< 0x07C Reserved. */
    __IO uint32_t dig_reg00;        /**< 0x080 Digital register 00. */
    uint32_t reserved_7[19];        /**< 0x084-0x0CC Reserved. */
    __IO uint32_t dig_reg14;        /**< 0x0D0 Digital register 14. */
    __IO uint32_t dig_reg15;        /**< 0x0D4 Digital register 15. */
    uint32_t reserved_8[10];        /**< 0x0D8-0x0FC Reserved. */
    dphy_tx_lane_regs_t clk_lane;   /**< 0x100 Clock lane registers, i=2. */
    dphy_tx_lane_regs_t data_lane0; /**< 0x180 Data lane 0 registers, i=3. */
    dphy_tx_lane_regs_t data_lane1; /**< 0x200 Data lane 1 registers, i=4. */
    uint32_t reserved_9[64];        /**< 0x280-0x37C Reserved. */
    __IO uint32_t ttl_reg00;        /**< 0x380 TTL register 00. */
    uint32_t reserved_10[2];        /**< 0x384-0x388 Reserved. */
    __IO uint32_t ttl_reg03;        /**< 0x38C TTL register 03. */
    uint32_t reserved_11[1];        /**< 0x390 Reserved. */
    __IO uint32_t ttl_reg05;        /**< 0x394 TTL register 05. */
    uint32_t reserved_12[5];        /**< 0x398-0x3A8 Reserved. */
    __IO uint32_t ttl_reg0b;        /**< 0x3AC TTL register 0B. */
    __IO uint32_t ttl_reg0c;        /**< 0x3B0 TTL register 0C. */
    __IO uint32_t ttl_reg0d;        /**< 0x3B4 TTL register 0D. */
};

/** @brief MIPI D-PHY TX register block type. */
typedef struct dphy_tx_regs dphy_tx_regs_t;

/** @brief MIPI D-PHY TX register instance. */
#define MIPI_DPHY_TX ((dphy_tx_regs_t *)(uintptr_t)DSI_PHY_IOBASE)

/** @name ANA_REG00(0x000)
 *  @{ */
#define DPHY_TX_ANA_REG00_POWER_WORK_MASK    ((uint32_t)1U << 0U)
#define DPHY_TX_ANA_REG00_POWER_WORK_BP_MASK ((uint32_t)1U << 1U)
#define DPHY_TX_ANA_REG00_LANE_EN_0_MASK     ((uint32_t)1U << 2U)
#define DPHY_TX_ANA_REG00_LANE_EN_1_MASK     ((uint32_t)1U << 3U)
#define DPHY_TX_ANA_REG00_LANE_EN_CLK_MASK   ((uint32_t)1U << 6U)
#define DPHY_TX_ANA_REG00_BANDGAP_PD_EN_MASK ((uint32_t)1U << 7U)
/** @} */

/** @name ANA_REG01(0x004)
 *  @{ */
#define DPHY_TX_ANA_REG01_PLLPD_MASK   ((uint32_t)1U << 0U)
#define DPHY_TX_ANA_REG01_LDOPD_MASK   ((uint32_t)1U << 1U)
#define DPHY_TX_ANA_REG01_SYNCRST_MASK ((uint32_t)1U << 2U) /**< 1 = analog reset asserted. */
/** @} */

/** @name ANA_REG03(0x00C)
 *  @{ */
#define DPHY_TX_ANA_REG03_PREDIV_SHIFT 0U
#define DPHY_TX_ANA_REG03_PREDIV_MASK  ((uint32_t)0x1FU << DPHY_TX_ANA_REG03_PREDIV_SHIFT)
#define DPHY_TX_ANA_REG03_FBDIV_8_MASK ((uint32_t)1U << 5U)
/** @} */

/** @name ANA_REG04(0x010)
 *  @{ */
#define DPHY_TX_ANA_REG04_FBDIV_7_0_SHIFT 0U
#define DPHY_TX_ANA_REG04_FBDIV_7_0_MASK  ((uint32_t)0xFFU << DPHY_TX_ANA_REG04_FBDIV_7_0_SHIFT)
/** @} */

/** @name ANA_REG05(0x014)
 *  @{ */
#define DPHY_TX_ANA_REG05_PHASE_SHIFT 0U
#define DPHY_TX_ANA_REG05_PHASE_MASK  ((uint32_t)0x7U << DPHY_TX_ANA_REG05_PHASE_SHIFT)
/** @} */

/** @name ANA_REG06(0x018)
 *  @{ */
#define DPHY_TX_ANA_REG06_LDO_REF_SEL_0_MASK ((uint32_t)1U << 3U)
#define DPHY_TX_ANA_REG06_LDO_REF_SEL_1_MASK ((uint32_t)1U << 7U)
/** @} */

/** @name ANA_REG08(0x020)
 *  @{ */
#define DPHY_TX_ANA_REG08_DATA_LANE_VOD_SHIFT 0U
#define DPHY_TX_ANA_REG08_DATA_LANE_VOD_MASK \
    ((uint32_t)0xFU << DPHY_TX_ANA_REG08_DATA_LANE_VOD_SHIFT)
#define DPHY_TX_ANA_REG08_PLL_LOWCLKEN_MASK ((uint32_t)1U << 5U)
/** @} */

/** @name ANA_REG09(0x024)
 *  @{ */
#define DPHY_TX_ANA_REG09_LPTX_DRIVE_ZP_SHIFT 0U
#define DPHY_TX_ANA_REG09_LPTX_DRIVE_ZP_MASK \
    ((uint32_t)0xFU << DPHY_TX_ANA_REG09_LPTX_DRIVE_ZP_SHIFT)
#define DPHY_TX_ANA_REG09_LPTX_DRIVE_ZN_SHIFT 4U
#define DPHY_TX_ANA_REG09_LPTX_DRIVE_ZN_MASK \
    ((uint32_t)0xFU << DPHY_TX_ANA_REG09_LPTX_DRIVE_ZN_SHIFT)
/** @} */

/** @name ANA_REG0B(0x02C)
 *  @{ */
#define DPHY_TX_ANA_REG0B_CLK_LANE_VOD_SHIFT 0U
#define DPHY_TX_ANA_REG0B_CLK_LANE_VOD_MASK ((uint32_t)0xFU << DPHY_TX_ANA_REG0B_CLK_LANE_VOD_SHIFT)
/** @} */

/** @name ANA_REG11(0x044)
 *  @{ */
#define DPHY_TX_ANA_REG11_DL_PHASE_SHIFT 6U
#define DPHY_TX_ANA_REG11_DL_PHASE_MASK  ((uint32_t)0x3U << DPHY_TX_ANA_REG11_DL_PHASE_SHIFT)
/** @} */

/** @name ANA_REG17(0x05C)
 *  @{ */
#define DPHY_TX_ANA_REG17_LDO_1V2_SHIFT 0U
#define DPHY_TX_ANA_REG17_LDO_1V2_MASK  ((uint32_t)0xFFU << DPHY_TX_ANA_REG17_LDO_1V2_SHIFT)
/** @} */

/** @name ANA_REG18(0x060)
 *  @{ */
#define DPHY_TX_ANA_REG18_CK_LANE_PRE_EMPHASIS_MASK ((uint32_t)1U << 7U)
#define DPHY_TX_ANA_REG18_LANE0_PRE_EMPHASIS_MASK   ((uint32_t)1U << 6U)
#define DPHY_TX_ANA_REG18_LANE1_PRE_EMPHASIS_MASK   ((uint32_t)1U << 5U)
/** @} */

/** @name ANA_REG19(0x064)
 *  @{ */
#define DPHY_TX_ANA_REG19_CK_LANE_PRE_EMPHASIS_SHIFT 6U
#define DPHY_TX_ANA_REG19_CK_LANE_PRE_EMPHASIS_MASK \
    ((uint32_t)0x3U << DPHY_TX_ANA_REG19_CK_LANE_PRE_EMPHASIS_SHIFT)
/** @} */

/** @name ANA_REG1A(0x068)
 *  @{ */
#define DPHY_TX_ANA_REG1A_LANE0_PRE_EMPHASIS_SHIFT 6U
#define DPHY_TX_ANA_REG1A_LANE0_PRE_EMPHASIS_MASK \
    ((uint32_t)0x3U << DPHY_TX_ANA_REG1A_LANE0_PRE_EMPHASIS_SHIFT)
/** @} */

/** @name ANA_REG1B(0x06C)
 *  @{ */
#define DPHY_TX_ANA_REG1B_LANE1_PRE_EMPHASIS_SHIFT 3U
#define DPHY_TX_ANA_REG1B_LANE1_PRE_EMPHASIS_MASK \
    ((uint32_t)0x3U << DPHY_TX_ANA_REG1B_LANE1_PRE_EMPHASIS_SHIFT)
/** @} */

/** @name ANA_REG1E(0x078)
 *  @{ */
#define DPHY_TX_ANA_REG1E_POST_DIV_SHIFT 0U
#define DPHY_TX_ANA_REG1E_POST_DIV_MASK  ((uint32_t)0x1FU << DPHY_TX_ANA_REG1E_POST_DIV_SHIFT)
#define DPHY_TX_ANA_REG1E_PLL_MODE_SHIFT 5U
#define DPHY_TX_ANA_REG1E_PLL_MODE_MASK  ((uint32_t)0x3U << DPHY_TX_ANA_REG1E_PLL_MODE_SHIFT)
/** @} */

/** @name DIG_REG00(0x080)
 *  @{ */
#define DPHY_TX_DIG_REG00_RESET_MASK ((uint32_t)1U << 0U)
/** @} */

/** @name DIG_REG14(0x0D0)
 *  @{ */
#define DPHY_TX_DIG_REG14_TCLKPRE_SHIFT 0U
#define DPHY_TX_DIG_REG14_TCLKPRE_MASK  ((uint32_t)0xFFU << DPHY_TX_DIG_REG14_TCLKPRE_SHIFT)
/** @} */

/** @name DIG_REG15(0x0D4)
 *  @{ */
#define DPHY_TX_DIG_REG15_TCLKPRE_SHIFT 0U
#define DPHY_TX_DIG_REG15_TCLKPRE_MASK  ((uint32_t)0x3U << DPHY_TX_DIG_REG15_TCLKPRE_SHIFT)
/** @} */

/** @name LANE_REG00(0x000)
 *  @{ */
#define DPHY_TX_LANE_REG00_SWAP_EN_MASK ((uint32_t)1U << 4U)
/** @} */

/** @name LANE_REG05(0x014)
 *  @{ */
#define DPHY_TX_LANE_REG05_HS_TLPX_SHIFT 0U
#define DPHY_TX_LANE_REG05_HS_TLPX_MASK  ((uint32_t)0x3FU << DPHY_TX_LANE_REG05_HS_TLPX_SHIFT)
/** @} */

/** @name LANE_REG06(0x018)
 *  @{ */
#define DPHY_TX_LANE_REG06_HS_THS_PREPARE_SHIFT 0U
#define DPHY_TX_LANE_REG06_HS_THS_PREPARE_MASK \
    ((uint32_t)0x7FU << DPHY_TX_LANE_REG06_HS_THS_PREPARE_SHIFT)
#define DPHY_TX_LANE_REG06_HS_THS_ZERO_6_MASK ((uint32_t)1U << 7U)
/** @} */

/** @name LANE_REG07(0x01C)
 *  @{ */
#define DPHY_TX_LANE_REG07_HS_THS_ZERO_5_0_SHIFT 0U
#define DPHY_TX_LANE_REG07_HS_THS_ZERO_5_0_MASK \
    ((uint32_t)0x3FU << DPHY_TX_LANE_REG07_HS_THS_ZERO_5_0_SHIFT)
/** @} */

/** @name LANE_REG08(0x020)
 *  @{ */
#define DPHY_TX_LANE_REG08_HS_THS_TRAIL_SHIFT 0U
#define DPHY_TX_LANE_REG08_HS_THS_TRAIL_MASK \
    ((uint32_t)0x7FU << DPHY_TX_LANE_REG08_HS_THS_TRAIL_SHIFT)
/** @} */

/** @name LANE_REG09(0x024)
 *  @{ */
#define DPHY_TX_LANE_REG09_HS_THS_EXIT_4_0_SHIFT 0U
#define DPHY_TX_LANE_REG09_HS_THS_EXIT_4_0_MASK \
    ((uint32_t)0x1FU << DPHY_TX_LANE_REG09_HS_THS_EXIT_4_0_SHIFT)
#define DPHY_TX_LANE_REG09_TCLKPRE_SHIFT 5U
#define DPHY_TX_LANE_REG09_TCLKPRE_MASK  ((uint32_t)0x7U << DPHY_TX_LANE_REG09_TCLKPRE_SHIFT)
/** @} */

/** @name LANE_REG0A(0x028)
 *  @{ */
#define DPHY_TX_LANE_REG0A_HS_TCLK_POST_3_0_SHIFT 0U
#define DPHY_TX_LANE_REG0A_HS_TCLK_POST_3_0_MASK \
    ((uint32_t)0xFU << DPHY_TX_LANE_REG0A_HS_TCLK_POST_3_0_SHIFT)
/** @} */

/** @name LANE_REG0C(0x030)
 *  @{ */
#define DPHY_TX_LANE_REG0C_TX_PPI_SYNC_EN_MASK ((uint32_t)1U << 2U)
/** @} */

/** @name LANE_REG0E(0x038)
 *  @{ */
#define DPHY_TX_LANE_REG0E_HS_TCLK_PRE_SHIFT 0U
#define DPHY_TX_LANE_REG0E_HS_TCLK_PRE_MASK ((uint32_t)0xFU << DPHY_TX_LANE_REG0E_HS_TCLK_PRE_SHIFT)
/** @} */

/** @name LANE_REG10(0x040)
 *  @{ */
#define DPHY_TX_LANE_REG10_HS_TCLK_POST_5_4_SHIFT 6U
#define DPHY_TX_LANE_REG10_HS_TCLK_POST_5_4_MASK \
    ((uint32_t)0x3U << DPHY_TX_LANE_REG10_HS_TCLK_POST_5_4_SHIFT)
#define DPHY_TX_LANE_REG10_HS_TTA_GO_SHIFT 0U
#define DPHY_TX_LANE_REG10_HS_TTA_GO_MASK  ((uint32_t)0x3FU << DPHY_TX_LANE_REG10_HS_TTA_GO_SHIFT)
/** @} */

/** @name LANE_REG11(0x044)
 *  @{ */
#define DPHY_TX_LANE_REG11_HS_THS_EXIT_5_MASK ((uint32_t)1U << 6U)
#define DPHY_TX_LANE_REG11_HS_TTA_SURE_SHIFT  0U
#define DPHY_TX_LANE_REG11_HS_TTA_SURE_MASK \
    ((uint32_t)0x3FU << DPHY_TX_LANE_REG11_HS_TTA_SURE_SHIFT)
/** @} */

/** @name LANE_REG12(0x048)
 *  @{ */
#define DPHY_TX_LANE_REG12_HS_TTA_WAIT_SHIFT 0U
#define DPHY_TX_LANE_REG12_HS_TTA_WAIT_MASK \
    ((uint32_t)0x3FU << DPHY_TX_LANE_REG12_HS_TTA_WAIT_SHIFT)
/** @} */

/** @name LANE_REG1C(0x070)
 *  @{ */
#define DPHY_TX_LANE_REG1C_TCLKPRE_LOW_SHIFT 0U
#define DPHY_TX_LANE_REG1C_TCLKPRE_LOW_MASK ((uint32_t)0x7U << DPHY_TX_LANE_REG1C_TCLKPRE_LOW_SHIFT)
#define DPHY_TX_LANE_REG1C_TCLKPRE_HIGH_SHIFT 3U
#define DPHY_TX_LANE_REG1C_TCLKPRE_HIGH_MASK \
    ((uint32_t)0x7U << DPHY_TX_LANE_REG1C_TCLKPRE_HIGH_SHIFT)
/** @} */

/** @name LANE_REG1F(0x07C)
 *  @{ */
#define DPHY_TX_LANE_REG1F_TCLKPRE_SHIFT 0U
#define DPHY_TX_LANE_REG1F_TCLKPRE_MASK  ((uint32_t)0xFU << DPHY_TX_LANE_REG1F_TCLKPRE_SHIFT)
/** @} */

/** @name TTL_REG00(0x380)
 *  @{ */
#define DPHY_TX_TTL_REG00_TTL_RST_MASK ((uint32_t)1U << 2U)
/** @} */

/** @name TTL_REG03(0x38C)
 *  @{ */
#define DPHY_TX_TTL_REG03_MIPI_MODE_MASK ((uint32_t)1U << 0U)
#define DPHY_TX_TTL_REG03_TTL_MODE_MASK  ((uint32_t)1U << 2U)
/** @} */

/** @name TTL_REG05(0x394)
 *  @{ */
#define DPHY_TX_TTL_REG05_CLKN_IMPEDANCE_SHIFT 4U
#define DPHY_TX_TTL_REG05_CLKN_IMPEDANCE_MASK \
    ((uint32_t)0xFU << DPHY_TX_TTL_REG05_CLKN_IMPEDANCE_SHIFT)
#define DPHY_TX_TTL_REG05_CLKP_IMPEDANCE_SHIFT 0U
#define DPHY_TX_TTL_REG05_CLKP_IMPEDANCE_MASK \
    ((uint32_t)0xFU << DPHY_TX_TTL_REG05_CLKP_IMPEDANCE_SHIFT)
/** @} */

/** @name TTL_REG0B(0x3AC)
 *  @{ */
#define DPHY_TX_TTL_REG0B_CLK_LANE_MASK   ((uint32_t)1U << 3U)
#define DPHY_TX_TTL_REG0B_DATA_LANE1_MASK ((uint32_t)1U << 6U)
#define DPHY_TX_TTL_REG0B_DATA_LANE0_MASK ((uint32_t)1U << 7U)
/** @} */

/** @name TTL_REG0C(0x3B0)
 *  @{ */
#define DPHY_TX_TTL_REG0C_DATAN0_IMPEDANCE_SHIFT 4U
#define DPHY_TX_TTL_REG0C_DATAN0_IMPEDANCE_MASK \
    ((uint32_t)0xFU << DPHY_TX_TTL_REG0C_DATAN0_IMPEDANCE_SHIFT)
#define DPHY_TX_TTL_REG0C_DATAP0_IMPEDANCE_SHIFT 0U
#define DPHY_TX_TTL_REG0C_DATAP0_IMPEDANCE_MASK \
    ((uint32_t)0xFU << DPHY_TX_TTL_REG0C_DATAP0_IMPEDANCE_SHIFT)
/** @} */

/** @name TTL_REG0D(0x3B4)
 *  @{ */
#define DPHY_TX_TTL_REG0D_DATAN1_IMPEDANCE_SHIFT 4U
#define DPHY_TX_TTL_REG0D_DATAN1_IMPEDANCE_MASK \
    ((uint32_t)0xFU << DPHY_TX_TTL_REG0D_DATAN1_IMPEDANCE_SHIFT)
#define DPHY_TX_TTL_REG0D_DATAP1_IMPEDANCE_SHIFT 0U
#define DPHY_TX_TTL_REG0D_DATAP1_IMPEDANCE_MASK \
    ((uint32_t)0xFU << DPHY_TX_TTL_REG0D_DATAP1_IMPEDANCE_SHIFT)
/** @} */

#ifdef __cplusplus
}
#endif

#endif /* G32S10_DPHY_TX_REGS_H */
