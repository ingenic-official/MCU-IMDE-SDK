/**
 * @file csi_regs.h
 * @brief G32S10 MIPI CSI-2 host register layout and field helpers.
 */
#ifndef G32S10_CSI_REGS_H
#define G32S10_CSI_REGS_H

#include "base.h"
#include "im_reg.h"
#include "im_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief G32S10 MIPI CSI-2 host register layout.
 * @note This block models the CSI host only. The D-PHY RX analog/digital
 *       registers live in the separate dphy_rx register block at CSI_PHY_IOBASE.
 * @note CSI register access helpers live in ll_csi.h.
 */
struct csi_regs {
    __I  uint32_t version;          /**< 0x000 CSI host version. */
    __IO uint32_t n_lanes;          /**< 0x004 Active data lane count encoding. */
    __IO uint32_t phy_shutdownz;    /**< 0x008 Low-active D-PHY shutdown control. */
    __IO uint32_t dphy_rstz;        /**< 0x00C Low-active D-PHY reset control. */
    __IO uint32_t csi2_resetn;      /**< 0x010 Low-active CSI-2 host reset control. */
    __IO uint32_t phy_state;        /**< 0x014 D-PHY state and bypass test control. */
    __IO uint32_t data_ids_1;       /**< 0x018 Data ID entries 0 through 3. */
    __IO uint32_t data_ids_2;       /**< 0x01C Data ID entries 4 through 7. */
    __I  uint32_t err1;             /**< 0x020 Error status register 1. */
    __I  uint32_t err2;             /**< 0x024 Error status register 2. */
    __IO uint32_t mask1;            /**< 0x028 Error interrupt mask register 1. */
    __IO uint32_t mask2;            /**< 0x02C Error interrupt mask register 2. */
    __IO uint32_t phy_tst_ctrl0;    /**< 0x030 D-PHY test interface control 0. */
    __IO uint32_t phy_tst_ctrl1;    /**< 0x034 D-PHY test interface control 1. */
    uint32_t reserved_0[2];         /**< 0x038-0x03C Reserved. */
    __I  uint32_t vc_frame_num[4];  /**< 0x040-0x04C VC0-VC3 FS/FE counters. */
};

/** @brief CSI host register block type. */
typedef struct csi_regs csi_regs_t;

/** @name CSI host instances
 *  @{
 */
#define CSI0  ((csi_regs_t *)(uintptr_t)CSI_IOBASE)
/** @} */

/** @brief Expected VERSION register value. */
#define CSI_VERSION_VALUE                         ((uint32_t)0x3130322AUL)

/** @brief Hardware-supported data lane count on G32S10. */
#define CSI_DATA_LANE_COUNT                       (1U)

/**
 * @brief N_LANES (0x004) active data lane count field.
 * @note The hardware field encodes one data lane as 0. Other values are
 *       reserved on G32S10.
 */
#define CSI_N_LANES_SHIFT                         0U
#define CSI_N_LANES_MASK                          ((uint32_t)(0x3UL << CSI_N_LANES_SHIFT))
#define CSI_N_LANES_1_DATA_LANE                   (0U)

/** @brief PHY_SHUTDOWNZ (0x008) low-active D-PHY shutdown control. */
#define CSI_PHY_SHUTDOWNZ_SHIFT                   0U
#define CSI_PHY_SHUTDOWNZ_MASK                    ((uint32_t)(1UL << CSI_PHY_SHUTDOWNZ_SHIFT))

/** @brief DPHY_RSTZ (0x00C) low-active D-PHY reset control. */
#define CSI_DPHY_RSTZ_SHIFT                       0U
#define CSI_DPHY_RSTZ_MASK                        ((uint32_t)(1UL << CSI_DPHY_RSTZ_SHIFT))

/** @brief CSI2_RESETN (0x010) low-active CSI-2 host reset control. */
#define CSI_CSI2_RESETN_SHIFT                     0U
#define CSI_CSI2_RESETN_MASK                      ((uint32_t)(1UL << CSI_CSI2_RESETN_SHIFT))

/**
 * @brief PHY_STATE (0x014) D-PHY state and bypass test masks.
 * @note CLK_ULPS_NOT is active high for not-in-ULPS. DATA0_ULPS_ESC is active
 *       high for data lane 0 ULPS escape mode.
 */
#define CSI_PHY_STATE_BYPASS_2ECC_TST_SHIFT       11U
#define CSI_PHY_STATE_BYPASS_2ECC_TST_MASK        ((uint32_t)(1UL << CSI_PHY_STATE_BYPASS_2ECC_TST_SHIFT))
#define CSI_PHY_STATE_CLK_STOP_SHIFT              10U
#define CSI_PHY_STATE_CLK_STOP_MASK               ((uint32_t)(1UL << CSI_PHY_STATE_CLK_STOP_SHIFT))
#define CSI_PHY_STATE_CLK_ULPS_NOT_SHIFT          9U
#define CSI_PHY_STATE_CLK_ULPS_NOT_MASK           ((uint32_t)(1UL << CSI_PHY_STATE_CLK_ULPS_NOT_SHIFT))
#define CSI_PHY_STATE_CLK_ACTIVE_HS_SHIFT         8U
#define CSI_PHY_STATE_CLK_ACTIVE_HS_MASK          ((uint32_t)(1UL << CSI_PHY_STATE_CLK_ACTIVE_HS_SHIFT))
#define CSI_PHY_STATE_DATA0_STOP_SHIFT            4U
#define CSI_PHY_STATE_DATA0_STOP_MASK             ((uint32_t)(1UL << CSI_PHY_STATE_DATA0_STOP_SHIFT))
#define CSI_PHY_STATE_DATA0_ULPS_ESC_SHIFT        0U
#define CSI_PHY_STATE_DATA0_ULPS_ESC_MASK         ((uint32_t)(1UL << CSI_PHY_STATE_DATA0_ULPS_ESC_SHIFT))

/**
 * @brief DATA_IDS_1/2 (0x018/0x01C) data ID entry layout.
 * @note Each 8-bit entry contains data type in bits 5:0 and virtual channel in
 *       bits 7:6.
 * @note The CSI-2 host can describe virtual channels in DATA_IDS and VC frame
 *       counters, but the G32S10 VIC pipeline only supports channel 0.
 */
#define CSI_DATA_ID_ENTRY_COUNT                    (8U)
#define CSI_DATA_ID_ENTRY_STRIDE                   8U
#define CSI_DATA_ID_ENTRY_MASK                     ((uint32_t)0xFFUL)
#define CSI_DATA_ID_DT_SHIFT                       0U
#define CSI_DATA_ID_DT_MASK                        ((uint32_t)(0x3FUL << CSI_DATA_ID_DT_SHIFT))
#define CSI_DATA_ID_VC_SHIFT                       6U
#define CSI_DATA_ID_VC_MASK                        ((uint32_t)(0x3UL << CSI_DATA_ID_VC_SHIFT))

/** @brief ERR1/MASK1 (0x020/0x028) error bit groups. */
#define CSI_ERR1_PHY_ERRSOTSYNCHS0_SHIFT           0U
#define CSI_ERR1_PHY_ERRSOTSYNCHS0_MASK            ((uint32_t)(1UL << CSI_ERR1_PHY_ERRSOTSYNCHS0_SHIFT))
#define CSI_ERR1_FRAME_BOUNDARY_MATCH_VC_SHIFT     4U
#define CSI_ERR1_FRAME_BOUNDARY_MATCH_VC_MASK      ((uint32_t)(0xFUL << CSI_ERR1_FRAME_BOUNDARY_MATCH_VC_SHIFT))
#define CSI_ERR1_FRAME_SEQUENCE_VC_SHIFT           8U
#define CSI_ERR1_FRAME_SEQUENCE_VC_MASK            ((uint32_t)(0xFUL << CSI_ERR1_FRAME_SEQUENCE_VC_SHIFT))
#define CSI_ERR1_FRAME_DATA_VC_SHIFT               12U
#define CSI_ERR1_FRAME_DATA_VC_MASK                ((uint32_t)(0xFUL << CSI_ERR1_FRAME_DATA_VC_SHIFT))
#define CSI_ERR1_LINE_BOUNDARY_MATCH_DI0_3_SHIFT   16U
#define CSI_ERR1_LINE_BOUNDARY_MATCH_DI0_3_MASK    ((uint32_t)(0xFUL << CSI_ERR1_LINE_BOUNDARY_MATCH_DI0_3_SHIFT))
#define CSI_ERR1_LINE_SEQUENCE_DI0_3_SHIFT         20U
#define CSI_ERR1_LINE_SEQUENCE_DI0_3_MASK          ((uint32_t)(0xFUL << CSI_ERR1_LINE_SEQUENCE_DI0_3_SHIFT))
#define CSI_ERR1_CRC_VC_SHIFT                      24U
#define CSI_ERR1_CRC_VC_MASK                       ((uint32_t)(0xFUL << CSI_ERR1_CRC_VC_SHIFT))
#define CSI_ERR1_ECC_DOUBLE_SHIFT                  28U
#define CSI_ERR1_ECC_DOUBLE_MASK                   ((uint32_t)(1UL << CSI_ERR1_ECC_DOUBLE_SHIFT))
#define CSI_ERR1_VALID_MASK                        (CSI_ERR1_PHY_ERRSOTSYNCHS0_MASK | \
                                                    CSI_ERR1_FRAME_BOUNDARY_MATCH_VC_MASK | \
                                                    CSI_ERR1_FRAME_SEQUENCE_VC_MASK | \
                                                    CSI_ERR1_FRAME_DATA_VC_MASK | \
                                                    CSI_ERR1_LINE_BOUNDARY_MATCH_DI0_3_MASK | \
                                                    CSI_ERR1_LINE_SEQUENCE_DI0_3_MASK | \
                                                    CSI_ERR1_CRC_VC_MASK | \
                                                    CSI_ERR1_ECC_DOUBLE_MASK)

/** @brief ERR2/MASK2 (0x024/0x02C) error bit groups. */
#define CSI_ERR2_PHY_ERRESC0_SHIFT                 0U
#define CSI_ERR2_PHY_ERRESC0_MASK                  ((uint32_t)(1UL << CSI_ERR2_PHY_ERRESC0_SHIFT))
#define CSI_ERR2_PHY_ERRSOTHS0_SHIFT               4U
#define CSI_ERR2_PHY_ERRSOTHS0_MASK                ((uint32_t)(1UL << CSI_ERR2_PHY_ERRSOTHS0_SHIFT))
#define CSI_ERR2_ECC_CORRECTED_VC_SHIFT            8U
#define CSI_ERR2_ECC_CORRECTED_VC_MASK             ((uint32_t)(0xFUL << CSI_ERR2_ECC_CORRECTED_VC_SHIFT))
#define CSI_ERR2_ID_VC_SHIFT                       12U
#define CSI_ERR2_ID_VC_MASK                        ((uint32_t)(0xFUL << CSI_ERR2_ID_VC_SHIFT))
#define CSI_ERR2_LINE_BOUNDARY_MATCH_DI4_7_SHIFT   16U
#define CSI_ERR2_LINE_BOUNDARY_MATCH_DI4_7_MASK    ((uint32_t)(0xFUL << CSI_ERR2_LINE_BOUNDARY_MATCH_DI4_7_SHIFT))
#define CSI_ERR2_LINE_SEQUENCE_DI4_7_SHIFT         20U
#define CSI_ERR2_LINE_SEQUENCE_DI4_7_MASK          ((uint32_t)(0xFUL << CSI_ERR2_LINE_SEQUENCE_DI4_7_SHIFT))
#define CSI_ERR2_VALID_MASK                        (CSI_ERR2_PHY_ERRESC0_MASK | \
                                                    CSI_ERR2_PHY_ERRSOTHS0_MASK | \
                                                    CSI_ERR2_ECC_CORRECTED_VC_MASK | \
                                                    CSI_ERR2_ID_VC_MASK | \
                                                    CSI_ERR2_LINE_BOUNDARY_MATCH_DI4_7_MASK | \
                                                    CSI_ERR2_LINE_SEQUENCE_DI4_7_MASK)

/** @brief PHY_TST_CTRL0 (0x030) D-PHY test interface control 0. */
#define CSI_PHY_TST_CTRL0_TESTCLR_SHIFT            0U
#define CSI_PHY_TST_CTRL0_TESTCLR_MASK             ((uint32_t)(1UL << CSI_PHY_TST_CTRL0_TESTCLR_SHIFT))
#define CSI_PHY_TST_CTRL0_TESTCLK_SHIFT            1U
#define CSI_PHY_TST_CTRL0_TESTCLK_MASK             ((uint32_t)(1UL << CSI_PHY_TST_CTRL0_TESTCLK_SHIFT))

/** @brief PHY_TST_CTRL1 (0x034) D-PHY test interface control 1. */
#define CSI_PHY_TST_CTRL1_TESTDIN_SHIFT            0U
#define CSI_PHY_TST_CTRL1_TESTDIN_MASK             ((uint32_t)(0xFFUL << CSI_PHY_TST_CTRL1_TESTDIN_SHIFT))
#define CSI_PHY_TST_CTRL1_TESTDOUT_SHIFT           8U
#define CSI_PHY_TST_CTRL1_TESTDOUT_MASK            ((uint32_t)(0xFFUL << CSI_PHY_TST_CTRL1_TESTDOUT_SHIFT))
#define CSI_PHY_TST_CTRL1_TESTEN_SHIFT             16U
#define CSI_PHY_TST_CTRL1_TESTEN_MASK              ((uint32_t)(1UL << CSI_PHY_TST_CTRL1_TESTEN_SHIFT))

/** @brief VCx_FRAM_NUM (0x040-0x04C) frame start/end counters. */
#define CSI_VC_FRAME_NUM_FS_SHIFT                  0U
#define CSI_VC_FRAME_NUM_FS_MASK                   ((uint32_t)(0xFFFFUL << CSI_VC_FRAME_NUM_FS_SHIFT))
#define CSI_VC_FRAME_NUM_FE_SHIFT                  16U
#define CSI_VC_FRAME_NUM_FE_MASK                   ((uint32_t)(0xFFFFUL << CSI_VC_FRAME_NUM_FE_SHIFT))

#ifdef __cplusplus
}
#endif

#endif /* G32S10_CSI_REGS_H */
