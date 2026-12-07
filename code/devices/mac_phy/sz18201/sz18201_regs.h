/**
 * @file sz18201_regs.h
 * @brief SZ18201 PHY register definitions.
 *
 * Definitions follow the MotorComm SZ18201 datasheet (REV V1.10), IEEE
 * 802.3 Clause 22 register set plus the vendor PHY specific status register.
 */
#ifndef SZ18201_REGS_H
#define SZ18201_REGS_H

#include "im_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @name BMCR(0x00) Basic Control Register @{ */
#define SZ18201_BMCR_REG_ADDR               0x00U
#define SZ18201_BMCR_RESET                  ((uint16_t)1U << 15U)
#define SZ18201_BMCR_LOOPBACK               ((uint16_t)1U << 14U)
#define SZ18201_BMCR_SPEED_SELECT_LSB       ((uint16_t)1U << 13U)
#define SZ18201_BMCR_AUTONEG_ENABLE         ((uint16_t)1U << 12U)
#define SZ18201_BMCR_POWER_DOWN             ((uint16_t)1U << 11U)
#define SZ18201_BMCR_ISOLATE                ((uint16_t)1U << 10U)
#define SZ18201_BMCR_RESTART_AUTONEG        ((uint16_t)1U << 9U)
#define SZ18201_BMCR_DUPLEX_MODE            ((uint16_t)1U << 8U)
#define SZ18201_BMCR_COLLISION_TEST         ((uint16_t)1U << 7U)
#define SZ18201_BMCR_SPEED_SELECT_MSB       ((uint16_t)1U << 6U)
/* BMCR[5:0] are reserved on this PHY. */
#define SZ18201_BMCR_RESERVED               ((uint16_t)0x003FU)
/** @} */

/** @name BMSR(0x01) Basic Status Register @{ */
#define SZ18201_BMSR_REG_ADDR               0x01U
#define SZ18201_BMSR_100BASE_T4             ((uint16_t)1U << 15U)
#define SZ18201_BMSR_100BASE_X_FULL         ((uint16_t)1U << 14U)
#define SZ18201_BMSR_100BASE_X_HALF         ((uint16_t)1U << 13U)
#define SZ18201_BMSR_10MBPS_FULL            ((uint16_t)1U << 12U)
#define SZ18201_BMSR_10MBPS_HALF            ((uint16_t)1U << 11U)
#define SZ18201_BMSR_100BASE_T2_FULL        ((uint16_t)1U << 10U)
#define SZ18201_BMSR_100BASE_T2_HALF        ((uint16_t)1U << 9U)
#define SZ18201_BMSR_EXTENDED_STATUS        ((uint16_t)1U << 8U)
#define SZ18201_BMSR_UNIDIRECT_ABILITY      ((uint16_t)1U << 7U)
#define SZ18201_BMSR_MF_PREAMBLE_SUPPRESS   ((uint16_t)1U << 6U)
#define SZ18201_BMSR_AUTONEG_COMPLETE       ((uint16_t)1U << 5U)
#define SZ18201_BMSR_REMOTE_FAULT           ((uint16_t)1U << 4U)
#define SZ18201_BMSR_AUTONEG_ABILITY        ((uint16_t)1U << 3U)
/* Link status is latch-low: link-down transitions stay latched until read. */
#define SZ18201_BMSR_LINK_STATUS            ((uint16_t)1U << 2U)
#define SZ18201_BMSR_JABBER_DETECT          ((uint16_t)1U << 1U)
#define SZ18201_BMSR_EXTENDED_CAPABILITY    ((uint16_t)1U << 0U)
/** @} */

/** @name PHYID1(0x02) PHY Identifier 1 Register @{ */
#define SZ18201_PHYID1_REG_ADDR             0x02U
#define SZ18201_PHYID1_DEFAULT              ((uint16_t)0x0000U)
/** @} */

/** @name PHYID2(0x03) PHY Identifier 2 Register @{ */
#define SZ18201_PHYID2_REG_ADDR             0x03U
#define SZ18201_PHYID2_OUI_SHIFT            10U
#define SZ18201_PHYID2_OUI_MASK             ((uint16_t)0x3FU << SZ18201_PHYID2_OUI_SHIFT)
#define SZ18201_PHYID2_TYPE_SHIFT           4U
#define SZ18201_PHYID2_TYPE_MASK            ((uint16_t)0x3FU << SZ18201_PHYID2_TYPE_SHIFT)
#define SZ18201_PHYID2_REVISION_SHIFT       0U
#define SZ18201_PHYID2_REVISION_MASK        ((uint16_t)0xFU << SZ18201_PHYID2_REVISION_SHIFT)
#define SZ18201_PHYID2_OUI_DEFAULT          ((uint16_t)0x00U)
#define SZ18201_PHYID2_TYPE_DEFAULT         ((uint16_t)0x12U)
#define SZ18201_PHYID2_REVISION_DEFAULT     ((uint16_t)0x08U)
#define SZ18201_PHYID2_ID_MASK              (SZ18201_PHYID2_OUI_MASK | \
                                             SZ18201_PHYID2_TYPE_MASK)
#define SZ18201_PHYID2_ID_DEFAULT           ((SZ18201_PHYID2_OUI_DEFAULT << \
                                              SZ18201_PHYID2_OUI_SHIFT) | \
                                             (SZ18201_PHYID2_TYPE_DEFAULT << \
                                              SZ18201_PHYID2_TYPE_SHIFT))
/** @} */

/** @name ANAR(0x04) Auto-Negotiation Advertisement Register @{ */
#define SZ18201_ANAR_REG_ADDR               0x04U
#define SZ18201_ANAR_NEXT_PAGE              ((uint16_t)1U << 15U)
#define SZ18201_ANAR_REMOTE_FAULT           ((uint16_t)1U << 13U)
#define SZ18201_ANAR_EXTENDED_NEXT_PAGE     ((uint16_t)1U << 12U)
#define SZ18201_ANAR_ASYM_PAUSE             ((uint16_t)1U << 11U)
#define SZ18201_ANAR_PAUSE                  ((uint16_t)1U << 10U)
#define SZ18201_ANAR_100BASE_T4             ((uint16_t)1U << 9U)
#define SZ18201_ANAR_100BASE_TX_FULL        ((uint16_t)1U << 8U)
#define SZ18201_ANAR_100BASE_TX_HALF        ((uint16_t)1U << 7U)
#define SZ18201_ANAR_10BASE_TE_FULL         ((uint16_t)1U << 6U)
#define SZ18201_ANAR_10BASE_TE_HALF         ((uint16_t)1U << 5U)
#define SZ18201_ANAR_PAUSE_SHIFT            10U
#define SZ18201_ANAR_PAUSE_MASK             ((uint16_t)0x3U << SZ18201_ANAR_PAUSE_SHIFT)
#define SZ18201_ANAR_PAUSE_NONE             ((uint16_t)0x0U << SZ18201_ANAR_PAUSE_SHIFT)
#define SZ18201_ANAR_PAUSE_SYMMETRIC        ((uint16_t)0x1U << SZ18201_ANAR_PAUSE_SHIFT)
#define SZ18201_ANAR_PAUSE_ASYMMETRIC       ((uint16_t)0x2U << SZ18201_ANAR_PAUSE_SHIFT)
#define SZ18201_ANAR_PAUSE_SYM_ASYM         ((uint16_t)0x3U << SZ18201_ANAR_PAUSE_SHIFT)
#define SZ18201_ANAR_SELECTOR_MASK          ((uint16_t)0x1FU)
#define SZ18201_ANAR_SELECTOR_IEEE8023      ((uint16_t)0x01U)
/** @} */

/** @name ANLPAR(0x05) Auto-Negotiation Link Partner Ability Register @{ */
#define SZ18201_ANLPAR_REG_ADDR             0x05U
#define SZ18201_ANLPAR_NEXT_PAGE            ((uint16_t)1U << 15U)
#define SZ18201_ANLPAR_ACKNOWLEDGE          ((uint16_t)1U << 14U)
#define SZ18201_ANLPAR_REMOTE_FAULT         ((uint16_t)1U << 13U)
#define SZ18201_ANLPAR_ASYM_PAUSE           ((uint16_t)1U << 11U)
#define SZ18201_ANLPAR_PAUSE                ((uint16_t)1U << 10U)
#define SZ18201_ANLPAR_100BASE_T4           ((uint16_t)1U << 9U)
#define SZ18201_ANLPAR_100BASE_TX_FULL      ((uint16_t)1U << 8U)
#define SZ18201_ANLPAR_100BASE_TX_HALF      ((uint16_t)1U << 7U)
#define SZ18201_ANLPAR_10BASE_TE_FULL       ((uint16_t)1U << 6U)
#define SZ18201_ANLPAR_10BASE_TE_HALF       ((uint16_t)1U << 5U)
#define SZ18201_ANLPAR_SELECTOR_MASK        ((uint16_t)0x1FU)
#define SZ18201_ANLPAR_SELECTOR_IEEE8023    ((uint16_t)0x01U)
/** @} */

/** @name ANER(0x06) Auto-Negotiation Expansion Register @{ */
#define SZ18201_ANER_REG_ADDR               0x06U
#define SZ18201_ANER_PARALLEL_DET_FAULT     ((uint16_t)1U << 4U)
#define SZ18201_ANER_LP_NEXT_PAGE_ABLE      ((uint16_t)1U << 3U)
#define SZ18201_ANER_NEXT_PAGE_ABLE         ((uint16_t)1U << 2U)
#define SZ18201_ANER_PAGE_RECEIVED          ((uint16_t)1U << 1U)
#define SZ18201_ANER_LP_AUTONEG_ABLE        ((uint16_t)1U << 0U)
/** @} */

/** @name PSFCR(0x10) PHY Specific Function Control Register @{ */
#define SZ18201_PSFCR_REG_ADDR              0x10U
#define SZ18201_PSFCR_CROSS_MD_SHIFT        5U
#define SZ18201_PSFCR_CROSS_MD_MASK         ((uint16_t)0x3U << SZ18201_PSFCR_CROSS_MD_SHIFT)
#define SZ18201_PSFCR_CROSS_MD_MANUAL       ((uint16_t)0x0U << SZ18201_PSFCR_CROSS_MD_SHIFT)
#define SZ18201_PSFCR_CROSS_MD_MANUAL_MDIX  ((uint16_t)0x1U << SZ18201_PSFCR_CROSS_MD_SHIFT)
#define SZ18201_PSFCR_CROSS_MD_AUTO         ((uint16_t)0x3U << SZ18201_PSFCR_CROSS_MD_SHIFT)
#define SZ18201_PSFCR_CRS_ON_TX             ((uint16_t)1U << 3U)
#define SZ18201_PSFCR_EN_SQE_TEST           ((uint16_t)1U << 2U)
#define SZ18201_PSFCR_EN_POL_INV            ((uint16_t)1U << 1U)
#define SZ18201_PSFCR_DIS_JAB               ((uint16_t)1U << 0U)
/** @} */

/** @name PSSR(0x11) PHY Specific Status Register @{ */
#define SZ18201_PSSR_REG_ADDR               0x11U
#define SZ18201_PSSR_SPEED_MODE_SHIFT       14U
#define SZ18201_PSSR_SPEED_MODE_MASK        ((uint16_t)0x3U << SZ18201_PSSR_SPEED_MODE_SHIFT)
#define SZ18201_PSSR_SPEED_MODE_10M         ((uint16_t)0x0U << SZ18201_PSSR_SPEED_MODE_SHIFT)
#define SZ18201_PSSR_SPEED_MODE_100M        ((uint16_t)0x1U << SZ18201_PSSR_SPEED_MODE_SHIFT)
#define SZ18201_PSSR_SPEED_MODE_1000M       ((uint16_t)0x2U << SZ18201_PSSR_SPEED_MODE_SHIFT)
#define SZ18201_PSSR_DUPLEX                 ((uint16_t)1U << 13U)
#define SZ18201_PSSR_PAGE_RECEIVED          ((uint16_t)1U << 12U)
#define SZ18201_PSSR_SPEED_DUPLEX_RESOLVED  ((uint16_t)1U << 11U)
#define SZ18201_PSSR_LINK_REALTIME          ((uint16_t)1U << 10U)
#define SZ18201_PSSR_MDI_CROSSOVER          ((uint16_t)1U << 6U)
#define SZ18201_PSSR_WIRESPEED_DOWNGRADE    ((uint16_t)1U << 5U)
#define SZ18201_PSSR_POLARITY               ((uint16_t)1U << 1U)
#define SZ18201_PSSR_JABBER                 ((uint16_t)1U << 0U)
/** @} */

#ifdef __cplusplus
}
#endif

#endif /* SZ18201_REGS_H */
