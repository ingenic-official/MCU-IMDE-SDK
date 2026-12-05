/**
 * @file dphy_rx_regs.h
 * @brief G32S10 MIPI D-PHY RX register layout and field helpers.
 */
#ifndef G32S10_DPHY_RX_REGS_H
#define G32S10_DPHY_RX_REGS_H

#include "base.h"
#include "im_reg.h"
#include "im_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief G32S10 MIPI D-PHY RX register layout.
 * @note D-PHY RX registers are accessed as 32-bit words. Defined fields occupy
 *       the low byte unless a register description states otherwise.
 * @note CSI host control registers live in csi_regs.h at CSI_IOBASE.
 * @note D-PHY register access helpers live in ll_dphy_rx.h.
 */
struct dphy_rx_regs {
    __IO uint32_t phy_enable;             /**< 0x000 D-PHY lane enable control. */
    uint32_t reserved_0[12];              /**< 0x004-0x030 Reserved. */
    __IO uint32_t phy_sample_config0;     /**< 0x034 Digital clock sample phase. */
    __IO uint32_t phy_sample_config1;     /**< 0x038 Clock lane sample phase. */
    __IO uint32_t phy_sample_config2;     /**< 0x03C Data lane 0 sample phase. */
    uint32_t reserved_1[2];               /**< 0x040-0x044 Reserved. */
    __IO uint32_t phy_reverse_ck;         /**< 0x048 Digital sample clock reverse. */
    uint32_t reserved_2[13];              /**< 0x04C-0x07C Reserved. */
    __IO uint32_t phy_digital_config;     /**< 0x080 Digital reset and TTL config. */
    uint32_t reserved_3[41];              /**< 0x084-0x124 Reserved. */
    __IO uint32_t phy_ck0_lane_config;    /**< 0x128 Clock lane 0 configuration. */
    uint32_t reserved_4[13];              /**< 0x12C-0x15C Reserved. */
    __IO uint32_t phy_ck0_settle_time;    /**< 0x160 Clock lane 0 settle time. */
    uint32_t reserved_5[1];               /**< 0x164 Reserved. */
    __IO uint32_t phy_ck0_calibration_en; /**< 0x168 Clock lane 0 calibration enable. */
    uint32_t reserved_6[19];              /**< 0x16C-0x1B4 Reserved. */
    __IO uint32_t phy_dl0_msb_en;         /**< 0x1B8 Data lane 0 MSB enable. */
    uint32_t reserved_7[9];               /**< 0x1BC-0x1DC Reserved. */
    __IO uint32_t phy_dl0_settle_time;    /**< 0x1E0 Data lane 0 settle time. */
    uint32_t reserved_8[1];               /**< 0x1E4 Reserved. */
    __IO uint32_t phy_dl0_calibration_en; /**< 0x1E8 Data lane 0 calibration enable. */
    uint32_t reserved_9[56];              /**< 0x1EC-0x2C8 Reserved. */
    __IO uint32_t phy_mode_cfg;           /**< 0x2CC MIPI/TTL mode selection. */
    uint32_t reserved_10[4];              /**< 0x2D0-0x2DC Reserved. */
    __IO uint32_t phy_ttl_vol;            /**< 0x2E0 TTL input voltage selection. */
};

/** @brief D-PHY RX register block type. */
typedef struct dphy_rx_regs dphy_rx_regs_t;

/** @name D-PHY RX instances
 *  @{
 */
#define DPHY_RX0  ((dphy_rx_regs_t *)(uintptr_t)CSI_PHY_IOBASE)
/** @} */

/** @brief PHY_ENABLE reset and documented initialization values. */
#define DPHY_RX_ENABLE_RESET_VALUE                  ((uint32_t)0x01U)
#define DPHY_RX_ENABLE_DPHY_VALUE                   ((uint32_t)0x7DU)
#define DPHY_RX_ENABLE_MIPI_VALUE                   DPHY_RX_ENABLE_DPHY_VALUE
#define DPHY_RX_ENABLE_CLOCK_LANE_SHIFT             6U
#define DPHY_RX_ENABLE_CLOCK_LANE_MASK              ((uint32_t)(1U << DPHY_RX_ENABLE_CLOCK_LANE_SHIFT))
#define DPHY_RX_ENABLE_DATA0_LANE_SHIFT             2U
#define DPHY_RX_ENABLE_DATA0_LANE_MASK              ((uint32_t)(1U << DPHY_RX_ENABLE_DATA0_LANE_SHIFT))
#define DPHY_RX_ENABLE_RESERVED_LOW_MASK            ((uint32_t)0x03U)

/** @brief PHY_SAMPLE_CONFIG0 (0x034) digital clock sample phase. */
#define DPHY_RX_SAMPLE_CONFIG0_DCP_SHIFT            0U
#define DPHY_RX_SAMPLE_CONFIG0_DCP_MASK             ((uint32_t)(0x7U << DPHY_RX_SAMPLE_CONFIG0_DCP_SHIFT))

/** @brief PHY_SAMPLE_CONFIG1 (0x038) clock lane sample phase. */
#define DPHY_RX_SAMPLE_CONFIG1_CLP_SHIFT            4U
#define DPHY_RX_SAMPLE_CONFIG1_CLP_MASK             ((uint32_t)(0x7U << DPHY_RX_SAMPLE_CONFIG1_CLP_SHIFT))

/** @brief PHY_SAMPLE_CONFIG2 (0x03C) data lane 0 sample phase. */
#define DPHY_RX_SAMPLE_CONFIG2_DLP0_SHIFT           0U
#define DPHY_RX_SAMPLE_CONFIG2_DLP0_MASK            ((uint32_t)(0x7U << DPHY_RX_SAMPLE_CONFIG2_DLP0_SHIFT))

/** @brief PHY_REVERSE_CK (0x048) digital sample clock reverse control. */
#define DPHY_RX_REVERSE_CK_RVDC_SHIFT               7U
#define DPHY_RX_REVERSE_CK_RVDC_MASK                ((uint32_t)(1U << DPHY_RX_REVERSE_CK_RVDC_SHIFT))

/** @brief PHY_DIGITAL_CONFIG (0x080) digital reset and TTL control. */
#define DPHY_RX_DIGITAL_CONFIG_TTL_REG_EN_SHIFT     5U
#define DPHY_RX_DIGITAL_CONFIG_TTL_REG_EN_MASK      ((uint32_t)(1U << DPHY_RX_DIGITAL_CONFIG_TTL_REG_EN_SHIFT))
#define DPHY_RX_DIGITAL_CONFIG_RST_N_SHIFT          0U
#define DPHY_RX_DIGITAL_CONFIG_RST_N_MASK           ((uint32_t)(1U << DPHY_RX_DIGITAL_CONFIG_RST_N_SHIFT))
#define DPHY_RX_DIGITAL_CONFIG_TTL_VALUE            ((uint32_t)0x3FU)

/** @brief PHY_CK0_LANE_CONFIG (0x128) clock lane 0 continuous mode. */
#define DPHY_RX_CK0_LANE_CONFIG_CK0CM_SHIFT         4U
#define DPHY_RX_CK0_LANE_CONFIG_CK0CM_MASK          ((uint32_t)(0x3U << DPHY_RX_CK0_LANE_CONFIG_CK0CM_SHIFT))
#define DPHY_RX_CK0_CONTINUOUS_MODE_DISABLE         (0U)
#define DPHY_RX_CK0_CONTINUOUS_MODE_ENABLE          (1U)

/** @brief PHY_CK0_LANE_SETTLE_TIME (0x160) clock lane 0 settle time. */
#define DPHY_RX_CK0_SETTLE_TIME_SHIFT               0U
#define DPHY_RX_CK0_SETTLE_TIME_MASK                ((uint32_t)(0xFFU << DPHY_RX_CK0_SETTLE_TIME_SHIFT))

/** @brief PHY_CK0_CALIBRATION_EN (0x168) clock lane 0 calibration enable. */
#define DPHY_RX_CK0_CALIBRATION_EN_SHIFT            7U
#define DPHY_RX_CK0_CALIBRATION_EN_MASK             ((uint32_t)(1U << DPHY_RX_CK0_CALIBRATION_EN_SHIFT))

/** @brief PHY_DL0_MSB_EN (0x1B8) data lane 0 MSB enable. */
#define DPHY_RX_DL0_MSB_EN_SHIFT                    6U
#define DPHY_RX_DL0_MSB_EN_MASK                     ((uint32_t)(1U << DPHY_RX_DL0_MSB_EN_SHIFT))

/** @brief PHY_DL0_LANE_SETTLE_TIME (0x1E0) data lane 0 settle time. */
#define DPHY_RX_DL0_SETTLE_TIME_SHIFT               0U
#define DPHY_RX_DL0_SETTLE_TIME_MASK                ((uint32_t)(0xFFU << DPHY_RX_DL0_SETTLE_TIME_SHIFT))

/** @brief PHY_DL0_CALIBRATION_EN (0x1E8) data lane 0 calibration enable. */
#define DPHY_RX_DL0_CALIBRATION_EN_SHIFT            7U
#define DPHY_RX_DL0_CALIBRATION_EN_MASK             ((uint32_t)(1U << DPHY_RX_DL0_CALIBRATION_EN_SHIFT))

/** @brief PHY_MODE_CFG (0x2CC) MIPI/TTL mode selection. */
#define DPHY_RX_MODE_CFG_MIPI_MODE_SHIFT            1U
#define DPHY_RX_MODE_CFG_MIPI_MODE_MASK             ((uint32_t)(1U << DPHY_RX_MODE_CFG_MIPI_MODE_SHIFT))
#define DPHY_RX_MODE_CFG_TTL_MODE_SHIFT             0U
#define DPHY_RX_MODE_CFG_TTL_MODE_MASK              ((uint32_t)(1U << DPHY_RX_MODE_CFG_TTL_MODE_SHIFT))
#define DPHY_RX_MODE_CFG_MIPI_VALUE                 DPHY_RX_MODE_CFG_MIPI_MODE_MASK
#define DPHY_RX_MODE_CFG_TTL_VALUE                  DPHY_RX_MODE_CFG_TTL_MODE_MASK
#define DPHY_RX_MODE_MIPI_VALUE                     DPHY_RX_MODE_CFG_MIPI_VALUE
#define DPHY_RX_MODE_TTL_VALUE                      DPHY_RX_MODE_CFG_TTL_VALUE

/** @brief PHY_TTL_VOL (0x2E0) TTL input voltage selection. */
#define DPHY_RX_TTL_VOL_SHIFT                       0U
#define DPHY_RX_TTL_VOL_MASK                        ((uint32_t)(0x1FU << DPHY_RX_TTL_VOL_SHIFT))
#define DPHY_RX_TTL_VOL_3V3                         ((uint32_t)0x04U)
#define DPHY_RX_TTL_VOL_1V8                         ((uint32_t)0x10U)

/** @brief THS-SETTLE recommended values by lane frequency. */
#define DPHY_RX_SETTLE_80_110MHZ                    ((uint32_t)0x02U)
#define DPHY_RX_SETTLE_110_150MHZ                   ((uint32_t)0x03U)
#define DPHY_RX_SETTLE_150_300MHZ                   ((uint32_t)0x06U)
#define DPHY_RX_SETTLE_300_400MHZ                   ((uint32_t)0x08U)
#define DPHY_RX_SETTLE_400_500MHZ                   ((uint32_t)0x0BU)
#define DPHY_RX_SETTLE_500_600MHZ                   ((uint32_t)0x0EU)
#define DPHY_RX_SETTLE_600_700MHZ                   ((uint32_t)0x10U)
#define DPHY_RX_SETTLE_700_800MHZ                   ((uint32_t)0x12U)
#define DPHY_RX_SETTLE_800_1000MHZ                  ((uint32_t)0x16U)
#define DPHY_RX_SETTLE_1000_1200MHZ                 ((uint32_t)0x1EU)
#define DPHY_RX_SETTLE_1200_1400MHZ                 ((uint32_t)0x23U)
#define DPHY_RX_SETTLE_1400_1600MHZ                 ((uint32_t)0x2DU)
#define DPHY_RX_SETTLE_1600_1800MHZ                 ((uint32_t)0x32U)
#define DPHY_RX_SETTLE_1800_2000MHZ                 ((uint32_t)0x37U)
#define DPHY_RX_SETTLE_2000_2200MHZ                 ((uint32_t)0x3CU)
#define DPHY_RX_SETTLE_2200_2400MHZ                 ((uint32_t)0x41U)
#define DPHY_RX_SETTLE_2400_2500MHZ                 ((uint32_t)0x46U)

#ifdef __cplusplus
}
#endif

#endif /* G32S10_DPHY_RX_REGS_H */
