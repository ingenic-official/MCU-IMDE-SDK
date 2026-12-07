/**
 * @file lan8720a_regs.h
 * @brief LAN8720A PHY register definitions.
 */
#ifndef LAN8720A_REGS_H
#define LAN8720A_REGS_H

#include "im_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @name BMCR(0x00) Basic Control Register @{ */
#define LAN8720A_BMCR_REG_ADDR              0x00U
#define LAN8720A_BMCR_RESET                 ((uint16_t)1U << 15U)
#define LAN8720A_BMCR_LOOPBACK              ((uint16_t)1U << 14U)
#define LAN8720A_BMCR_SPEED_SELECT          ((uint16_t)1U << 13U)
#define LAN8720A_BMCR_AUTONEG_ENABLE        ((uint16_t)1U << 12U)
#define LAN8720A_BMCR_POWER_DOWN            ((uint16_t)1U << 11U)
#define LAN8720A_BMCR_ISOLATE               ((uint16_t)1U << 10U)
#define LAN8720A_BMCR_RESTART_AUTONEG       ((uint16_t)1U << 9U)
#define LAN8720A_BMCR_DUPLEX_MODE           ((uint16_t)1U << 8U)
/* LAN8720A datasheet defines BMCR[7:0] as reserved/RO for this PHY. */
#define LAN8720A_BMCR_RESERVED              ((uint16_t)0x00FFU)
/** @} */

/** @name BMSR(0x01) Basic Status Register @{ */
#define LAN8720A_BMSR_REG_ADDR              0x01U
#define LAN8720A_BMSR_100BASE_T4            ((uint16_t)1U << 15U)
#define LAN8720A_BMSR_100BASE_TX_FULL       ((uint16_t)1U << 14U)
#define LAN8720A_BMSR_100BASE_TX_HALF       ((uint16_t)1U << 13U)
#define LAN8720A_BMSR_10BASE_T_FULL         ((uint16_t)1U << 12U)
#define LAN8720A_BMSR_10BASE_T_HALF         ((uint16_t)1U << 11U)
#define LAN8720A_BMSR_100BASE_T2_FULL       ((uint16_t)1U << 10U)
#define LAN8720A_BMSR_100BASE_T2_HALF       ((uint16_t)1U << 9U)
#define LAN8720A_BMSR_EXTENDED_STATUS       ((uint16_t)1U << 8U)
#define LAN8720A_BMSR_RESERVED              ((uint16_t)0x00C0U)
#define LAN8720A_BMSR_AUTONEG_COMPLETE      ((uint16_t)1U << 5U)
#define LAN8720A_BMSR_REMOTE_FAULT          ((uint16_t)1U << 4U)
#define LAN8720A_BMSR_AUTONEG_ABILITY       ((uint16_t)1U << 3U)
#define LAN8720A_BMSR_LINK_STATUS           ((uint16_t)1U << 2U)
#define LAN8720A_BMSR_JABBER_DETECT         ((uint16_t)1U << 1U)
#define LAN8720A_BMSR_EXTENDED_CAPABILITY   ((uint16_t)1U << 0U)
/** @} */

/** @name PHYID1(0x02) PHY Identifier 1 Register @{ */
#define LAN8720A_PHYID1_REG_ADDR            0x02U
#define LAN8720A_PHYID1_PHY_ID_MASK         ((uint16_t)0xFFFFU)
#define LAN8720A_PHYID1_DEFAULT             ((uint16_t)0x0007U)
/** @} */

/** @name PHYID2(0x03) PHY Identifier 2 Register @{ */
#define LAN8720A_PHYID2_REG_ADDR            0x03U
#define LAN8720A_PHYID2_PHY_ID_SHIFT        10U
#define LAN8720A_PHYID2_PHY_ID_MASK         ((uint16_t)0x3FU << LAN8720A_PHYID2_PHY_ID_SHIFT)
#define LAN8720A_PHYID2_MODEL_SHIFT         4U
#define LAN8720A_PHYID2_MODEL_MASK          ((uint16_t)0x3FU << LAN8720A_PHYID2_MODEL_SHIFT)
#define LAN8720A_PHYID2_REVISION_SHIFT      0U
#define LAN8720A_PHYID2_REVISION_MASK       ((uint16_t)0xFU << LAN8720A_PHYID2_REVISION_SHIFT)
#define LAN8720A_PHYID2_PHY_ID_DEFAULT      ((uint16_t)0x30U << LAN8720A_PHYID2_PHY_ID_SHIFT)
#define LAN8720A_PHYID2_MODEL_DEFAULT       ((uint16_t)0x0FU << LAN8720A_PHYID2_MODEL_SHIFT)
#define LAN8720A_PHYID2_ID_MASK             (LAN8720A_PHYID2_PHY_ID_MASK | LAN8720A_PHYID2_MODEL_MASK)
#define LAN8720A_PHYID2_ID_DEFAULT          (LAN8720A_PHYID2_PHY_ID_DEFAULT | LAN8720A_PHYID2_MODEL_DEFAULT)
/** @} */

/** @name ANAR(0x04) Auto Negotiation Advertisement Register @{ */
#define LAN8720A_ANAR_REG_ADDR              0x04U
#define LAN8720A_ANAR_RESERVED              ((uint16_t)0xD200U)
#define LAN8720A_ANAR_REMOTE_FAULT          ((uint16_t)1U << 13U)
#define LAN8720A_ANAR_PAUSE_SHIFT           10U
#define LAN8720A_ANAR_PAUSE_MASK            ((uint16_t)0x3U << LAN8720A_ANAR_PAUSE_SHIFT)
#define LAN8720A_ANAR_PAUSE_NONE            ((uint16_t)0x0U << LAN8720A_ANAR_PAUSE_SHIFT)
#define LAN8720A_ANAR_PAUSE_SYMMETRIC       ((uint16_t)0x1U << LAN8720A_ANAR_PAUSE_SHIFT)
#define LAN8720A_ANAR_PAUSE_ASYMMETRIC      ((uint16_t)0x2U << LAN8720A_ANAR_PAUSE_SHIFT)
#define LAN8720A_ANAR_PAUSE_SYM_ASYM        ((uint16_t)0x3U << LAN8720A_ANAR_PAUSE_SHIFT)
#define LAN8720A_ANAR_100BASE_TX_FULL       ((uint16_t)1U << 8U)
#define LAN8720A_ANAR_100BASE_TX_HALF       ((uint16_t)1U << 7U)
#define LAN8720A_ANAR_10BASE_T_FULL         ((uint16_t)1U << 6U)
#define LAN8720A_ANAR_10BASE_T_HALF         ((uint16_t)1U << 5U)
#define LAN8720A_ANAR_SELECTOR_MASK         ((uint16_t)0x1FU)
#define LAN8720A_ANAR_SELECTOR_IEEE8023     ((uint16_t)0x01U)
/** @} */

/** @name ANLPAR(0x05) Auto Negotiation Link Partner Ability Register @{ */
#define LAN8720A_ANLPAR_REG_ADDR            0x05U
#define LAN8720A_ANLPAR_NEXT_PAGE           ((uint16_t)1U << 15U)
#define LAN8720A_ANLPAR_ACKNOWLEDGE         ((uint16_t)1U << 14U)
#define LAN8720A_ANLPAR_REMOTE_FAULT        ((uint16_t)1U << 13U)
/* LAN8720A datasheet defines ANLPAR[12:11] as reserved/RO for this PHY. */
#define LAN8720A_ANLPAR_RESERVED            ((uint16_t)0x1800U)
#define LAN8720A_ANLPAR_PAUSE               ((uint16_t)1U << 10U)
#define LAN8720A_ANLPAR_100BASE_T4          ((uint16_t)1U << 9U)
#define LAN8720A_ANLPAR_100BASE_TX_FULL     ((uint16_t)1U << 8U)
#define LAN8720A_ANLPAR_100BASE_TX_HALF     ((uint16_t)1U << 7U)
#define LAN8720A_ANLPAR_10BASE_T_FULL       ((uint16_t)1U << 6U)
#define LAN8720A_ANLPAR_10BASE_T_HALF       ((uint16_t)1U << 5U)
#define LAN8720A_ANLPAR_SELECTOR_MASK       ((uint16_t)0x1FU)
#define LAN8720A_ANLPAR_SELECTOR_IEEE8023   ((uint16_t)0x01U)
/** @} */

/** @name ANER(0x06) Auto Negotiation Expansion Register @{ */
#define LAN8720A_ANER_REG_ADDR              0x06U
#define LAN8720A_ANER_RESERVED              ((uint16_t)0xFFE0U)
#define LAN8720A_ANER_PARALLEL_DET_FAULT    ((uint16_t)1U << 4U)
#define LAN8720A_ANER_LP_NEXT_PAGE_ABLE     ((uint16_t)1U << 3U)
#define LAN8720A_ANER_NEXT_PAGE_ABLE        ((uint16_t)1U << 2U)
#define LAN8720A_ANER_PAGE_RECEIVED         ((uint16_t)1U << 1U)
#define LAN8720A_ANER_LP_AUTONEG_ABLE       ((uint16_t)1U << 0U)
/** @} */

/** @name MCSR(0x11) Mode Control/Status Register @{ */
#define LAN8720A_MCSR_REG_ADDR              0x11U
#define LAN8720A_MCSR_RESERVED              ((uint16_t)0xDDBDU)
#define LAN8720A_MCSR_EDPWRDOWN             ((uint16_t)1U << 13U)
#define LAN8720A_MCSR_FARLOOPBACK           ((uint16_t)1U << 9U)
#define LAN8720A_MCSR_ALTINT                ((uint16_t)1U << 6U)
#define LAN8720A_MCSR_ENERGYON              ((uint16_t)1U << 1U)
#define LAN8720A_MCSR_WRITABLE_MASK         (LAN8720A_MCSR_EDPWRDOWN | LAN8720A_MCSR_FARLOOPBACK | LAN8720A_MCSR_ALTINT)
/** @} */

/** @name SMR(0x12) Special Modes Register @{ */
#define LAN8720A_SMR_REG_ADDR               0x12U
#define LAN8720A_SMR_RESERVED_WRITE_ONE     ((uint16_t)1U << 14U)
#define LAN8720A_SMR_RESERVED               ((uint16_t)0xBF00U)
#define LAN8720A_SMR_MODE_SHIFT             5U
#define LAN8720A_SMR_MODE_MASK              ((uint16_t)0x7U << LAN8720A_SMR_MODE_SHIFT)
#define LAN8720A_SMR_PHYAD_SHIFT            0U
#define LAN8720A_SMR_PHYAD_MASK             ((uint16_t)0x1FU << LAN8720A_SMR_PHYAD_SHIFT)
/** @} */

/** @name SECR(0x1A) Symbol Error Counter Register @{ */
#define LAN8720A_SECR_REG_ADDR              0x1AU
#define LAN8720A_SECR_SYM_ERR_CNT_MASK      ((uint16_t)0xFFFFU)
/** @} */

/** @name SCSIR(0x1B) Special Control/Status Indications Register @{ */
#define LAN8720A_SCSIR_REG_ADDR             0x1BU
#define LAN8720A_SCSIR_AMDIXCTRL            ((uint16_t)1U << 15U)
#define LAN8720A_SCSIR_CH_SELECT            ((uint16_t)1U << 13U)
#define LAN8720A_SCSIR_SQEOFF               ((uint16_t)1U << 11U)
#define LAN8720A_SCSIR_XPOL                 ((uint16_t)1U << 4U)
#define LAN8720A_SCSIR_RESERVED             ((uint16_t)0x57EFU)
#define LAN8720A_SCSIR_WRITABLE_MASK        (LAN8720A_SCSIR_AMDIXCTRL | LAN8720A_SCSIR_CH_SELECT | LAN8720A_SCSIR_SQEOFF)
/** @} */

/** @name ISFR(0x1D) Interrupt Source Flag Register @{ */
#define LAN8720A_ISFR_REG_ADDR              0x1DU
#define LAN8720A_ISFR_RESERVED              ((uint16_t)0xFF01U)
#define LAN8720A_ISFR_INT7_ENERGYON         ((uint16_t)1U << 7U)
#define LAN8720A_ISFR_INT6_AUTONEG_COMPLETE ((uint16_t)1U << 6U)
#define LAN8720A_ISFR_INT5_REMOTE_FAULT     ((uint16_t)1U << 5U)
#define LAN8720A_ISFR_INT4_LINK_DOWN        ((uint16_t)1U << 4U)
#define LAN8720A_ISFR_INT3_LP_ACK           ((uint16_t)1U << 3U)
#define LAN8720A_ISFR_INT2_PAR_DET_FAULT    ((uint16_t)1U << 2U)
#define LAN8720A_ISFR_INT1_PAGE_RECEIVED    ((uint16_t)1U << 1U)
#define LAN8720A_ISFR_INT_MASK              ((uint16_t)0x00FEU)
/** @} */

/** @name IMR(0x1E) Interrupt Mask Register @{ */
#define LAN8720A_IMR_REG_ADDR               0x1EU
#define LAN8720A_IMR_RESERVED               ((uint16_t)0xFF01U)
#define LAN8720A_IMR_INT7_ENERGYON          ((uint16_t)1U << 7U)
#define LAN8720A_IMR_INT6_AUTONEG_COMPLETE  ((uint16_t)1U << 6U)
#define LAN8720A_IMR_INT5_REMOTE_FAULT      ((uint16_t)1U << 5U)
#define LAN8720A_IMR_INT4_LINK_DOWN         ((uint16_t)1U << 4U)
#define LAN8720A_IMR_INT3_LP_ACK            ((uint16_t)1U << 3U)
#define LAN8720A_IMR_INT2_PAR_DET_FAULT     ((uint16_t)1U << 2U)
#define LAN8720A_IMR_INT1_PAGE_RECEIVED     ((uint16_t)1U << 1U)
#define LAN8720A_IMR_INT_MASK               ((uint16_t)0x00FEU)
/** @} */

/** @name PSCSR(0x1F) PHY Special Control/Status Register @{ */
#define LAN8720A_PSCSR_REG_ADDR             0x1FU
#define LAN8720A_PSCSR_AUTODONE             ((uint16_t)1U << 12U)
#define LAN8720A_PSCSR_RESERVED_WRITE_VALUE ((uint16_t)0x02U << 5U)
#define LAN8720A_PSCSR_RESERVED_WRITE_MASK  ((uint16_t)0x7FU << 5U)
#define LAN8720A_PSCSR_HCDSPEED_SHIFT       2U
#define LAN8720A_PSCSR_HCDSPEED_MASK        ((uint16_t)0x7U << LAN8720A_PSCSR_HCDSPEED_SHIFT)
#define LAN8720A_PSCSR_HCDSPEED_10HD        ((uint16_t)0x1U << LAN8720A_PSCSR_HCDSPEED_SHIFT)
#define LAN8720A_PSCSR_HCDSPEED_100HD       ((uint16_t)0x2U << LAN8720A_PSCSR_HCDSPEED_SHIFT)
#define LAN8720A_PSCSR_HCDSPEED_10FD        ((uint16_t)0x5U << LAN8720A_PSCSR_HCDSPEED_SHIFT)
#define LAN8720A_PSCSR_HCDSPEED_100FD       ((uint16_t)0x6U << LAN8720A_PSCSR_HCDSPEED_SHIFT)
#define LAN8720A_PSCSR_RESERVED             ((uint16_t)0xEFE3U)
/** @} */

#ifdef __cplusplus
}
#endif

#endif /* LAN8720A_REGS_H */
