/**
 * @file can_regs.h
 * @brief G32S10 CAN FD register layout, bitfield macros, and instance macros.
 */
#ifndef G32S10_CAN_REGS_H
#define G32S10_CAN_REGS_H

#include "base.h"
#include "im_reg.h"
#include "im_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief G32S10 CAN FD peripheral register layout.
 */
struct can_regs {
    __IO uint32_t mode;                        /**< 0x00 Mode register. */
    __O  uint32_t cmd;                         /**< 0x04 Command register. */
    __I  uint32_t stat;                        /**< 0x08 Status register. */
    __IO uint32_t intr;                        /**< 0x0C Interrupt register. */
    __IO uint32_t btr;                         /**< 0x10 Bit timing register (arbitration). */
    __IO uint32_t fdtr;                        /**< 0x14 Bit timing register (data phase / FD). */
    __IO uint32_t flt;                         /**< 0x18 Filter control register. */
    __IO uint32_t err;                         /**< 0x1C Error register. */
    struct {
        __IO uint32_t id;                      /**< 0x20+8n Acceptance filter n identifier. */
        __IO uint32_t mk;                      /**< 0x24+8n Acceptance filter n mask. */
    } af[4];                                   /**< 0x20-0x3C Acceptance filter array. */
    __IO uint32_t tfir;                        /**< 0x40 TX frame information register. */
    __IO uint32_t txid;                        /**< 0x44 TX identifier register. */
    __O  uint32_t txdata[16];                  /**< 0x48-0x84 TX data buffer. */
    uint32_t reserved_0[2];                    /**< 0x88-0x8C Reserved. */
    __I  uint32_t rfir;                        /**< 0x90 RX frame information register. */
    __I  uint32_t rxid;                        /**< 0x94 RX identifier register. */
    __I  uint32_t rxdata[16];                  /**< 0x98-0xD4 RX data buffer. */
    uint32_t reserved_1[9];                    /**< 0xD8-0xF8 Reserved. */
    __IO uint32_t sl;                          /**< 0xFC Self-loop register. */
};

/** @brief CAN FD register block type. */
typedef struct can_regs can_regs_t;

/** @name CAN instance macros
 *  @{
 */
#define CAN0  ((can_regs_t *)(uintptr_t)CAN0_IOBASE)
#define CAN1  ((can_regs_t *)(uintptr_t)CAN1_IOBASE)
/** @} */

/* ==========================================================================
 * MODE register (0x00)
 * ========================================================================== */
#define CAN_MODE_RXCNT4_SHIFT              14U
#define CAN_MODE_RXCNT4_MASK               ((uint32_t)(1UL << CAN_MODE_RXCNT4_SHIFT))
#define CAN_MODE_TX_AUTO_REQUEST_SHIFT     13U
#define CAN_MODE_TX_AUTO_REQUEST_MASK      ((uint32_t)(1UL << CAN_MODE_TX_AUTO_REQUEST_SHIFT))
#define CAN_MODE_SLEEP_SHIFT               9U
#define CAN_MODE_SLEEP_MASK                ((uint32_t)(1UL << CAN_MODE_SLEEP_SHIFT))
#define CAN_MODE_DMA_SHIFT                 8U
#define CAN_MODE_DMA_MASK                  ((uint32_t)(1UL << CAN_MODE_DMA_SHIFT))
#define CAN_MODE_FD_SHIFT                  7U
#define CAN_MODE_FD_MASK                   ((uint32_t)(1UL << CAN_MODE_FD_SHIFT))
#define CAN_MODE_FD_TOL_SHIFT              6U
#define CAN_MODE_FD_TOL_MASK               ((uint32_t)(1UL << CAN_MODE_FD_TOL_SHIFT))
#define CAN_MODE_PROT_EXCP_SHIFT           5U
#define CAN_MODE_PROT_EXCP_MASK            ((uint32_t)(1UL << CAN_MODE_PROT_EXCP_SHIFT))
#define CAN_MODE_AUTO_RECOVERY_SHIFT       3U
#define CAN_MODE_AUTO_RECOVERY_MASK        ((uint32_t)(1UL << CAN_MODE_AUTO_RECOVERY_SHIFT))
#define CAN_MODE_SELF_TEST_SHIFT           2U
#define CAN_MODE_SELF_TEST_MASK            ((uint32_t)(1UL << CAN_MODE_SELF_TEST_SHIFT))
#define CAN_MODE_LISTEN_ONLY_SHIFT         1U
#define CAN_MODE_LISTEN_ONLY_MASK          ((uint32_t)(1UL << CAN_MODE_LISTEN_ONLY_SHIFT))
#define CAN_MODE_RESET_SHIFT               0U
#define CAN_MODE_RESET_MASK                ((uint32_t)(1UL << CAN_MODE_RESET_SHIFT))

/* ==========================================================================
 * CMD register (0x04)
 * ========================================================================== */
#define CAN_CMD_CLEAR_TX_BUF_SHIFT         6U
#define CAN_CMD_CLEAR_TX_BUF_MASK          ((uint32_t)(1UL << CAN_CMD_CLEAR_TX_BUF_SHIFT))
#define CAN_CMD_OVERLOAD_REQ_SHIFT         5U
#define CAN_CMD_OVERLOAD_REQ_MASK          ((uint32_t)(1UL << CAN_CMD_OVERLOAD_REQ_SHIFT))
#define CAN_CMD_SELF_RX_REQ_SHIFT          4U
#define CAN_CMD_SELF_RX_REQ_MASK           ((uint32_t)(1UL << CAN_CMD_SELF_RX_REQ_SHIFT))
#define CAN_CMD_CLEAR_OVERRUN_SHIFT        3U
#define CAN_CMD_CLEAR_OVERRUN_MASK         ((uint32_t)(1UL << CAN_CMD_CLEAR_OVERRUN_SHIFT))
#define CAN_CMD_RELEASE_RX_BUF_SHIFT       2U
#define CAN_CMD_RELEASE_RX_BUF_MASK        ((uint32_t)(1UL << CAN_CMD_RELEASE_RX_BUF_SHIFT))
#define CAN_CMD_ABORT_TX_SHIFT             1U
#define CAN_CMD_ABORT_TX_MASK              ((uint32_t)(1UL << CAN_CMD_ABORT_TX_SHIFT))
#define CAN_CMD_TX_REQ_SHIFT               0U
#define CAN_CMD_TX_REQ_MASK                ((uint32_t)(1UL << CAN_CMD_TX_REQ_SHIFT))

/* ==========================================================================
 * STAT register (0x08)
 * ========================================================================== */
#define CAN_STAT_TX_FREE_SHIFT             8U
#define CAN_STAT_TX_FREE_MASK              ((uint32_t)(1UL << CAN_STAT_TX_FREE_SHIFT))
#define CAN_STAT_BUS_OFF_SHIFT             7U
#define CAN_STAT_BUS_OFF_MASK              ((uint32_t)(1UL << CAN_STAT_BUS_OFF_SHIFT))
#define CAN_STAT_ERROR_STATE_SHIFT         6U
#define CAN_STAT_ERROR_STATE_MASK          ((uint32_t)(1UL << CAN_STAT_ERROR_STATE_SHIFT))
#define CAN_STAT_TX_STATE_SHIFT            5U
#define CAN_STAT_TX_STATE_MASK             ((uint32_t)(1UL << CAN_STAT_TX_STATE_SHIFT))
#define CAN_STAT_RX_STATE_SHIFT            4U
#define CAN_STAT_RX_STATE_MASK             ((uint32_t)(1UL << CAN_STAT_RX_STATE_SHIFT))
#define CAN_STAT_TX_COMPLETE_SHIFT         3U
#define CAN_STAT_TX_COMPLETE_MASK          ((uint32_t)(1UL << CAN_STAT_TX_COMPLETE_SHIFT))
#define CAN_STAT_TX_BUF_STATUS_SHIFT       2U
#define CAN_STAT_TX_BUF_STATUS_MASK        ((uint32_t)(1UL << CAN_STAT_TX_BUF_STATUS_SHIFT))
#define CAN_STAT_OVERRUN_SHIFT             1U
#define CAN_STAT_OVERRUN_MASK              ((uint32_t)(1UL << CAN_STAT_OVERRUN_SHIFT))
#define CAN_STAT_RX_BUF_STATUS_SHIFT       0U
#define CAN_STAT_RX_BUF_STATUS_MASK        ((uint32_t)(1UL << CAN_STAT_RX_BUF_STATUS_SHIFT))

/* ==========================================================================
 * INT register (0x0C)
 * ========================================================================== */
#define CAN_INT_OVERLOAD_FRAME_IRQ_EN_SHIFT    27U
#define CAN_INT_OVERLOAD_FRAME_IRQ_EN_MASK     ((uint32_t)(1UL << CAN_INT_OVERLOAD_FRAME_IRQ_EN_SHIFT))
#define CAN_INT_TX_BUF_FREE_IRQ_EN_SHIFT       26U
#define CAN_INT_TX_BUF_FREE_IRQ_EN_MASK        ((uint32_t)(1UL << CAN_INT_TX_BUF_FREE_IRQ_EN_SHIFT))
#define CAN_INT_DMA_IRQ_EN_SHIFT               25U
#define CAN_INT_DMA_IRQ_EN_MASK                ((uint32_t)(1UL << CAN_INT_DMA_IRQ_EN_SHIFT))
#define CAN_INT_WAKEUP_IRQ_EN_SHIFT            24U
#define CAN_INT_WAKEUP_IRQ_EN_MASK             ((uint32_t)(1UL << CAN_INT_WAKEUP_IRQ_EN_SHIFT))
#define CAN_INT_BUS_ERR_IRQ_EN_SHIFT           23U
#define CAN_INT_BUS_ERR_IRQ_EN_MASK            ((uint32_t)(1UL << CAN_INT_BUS_ERR_IRQ_EN_SHIFT))
#define CAN_INT_ARB_LOST_IRQ_EN_SHIFT          22U
#define CAN_INT_ARB_LOST_IRQ_EN_MASK           ((uint32_t)(1UL << CAN_INT_ARB_LOST_IRQ_EN_SHIFT))
#define CAN_INT_ERR_PASSIVE_IRQ_EN_SHIFT       21U
#define CAN_INT_ERR_PASSIVE_IRQ_EN_MASK        ((uint32_t)(1UL << CAN_INT_ERR_PASSIVE_IRQ_EN_SHIFT))
#define CAN_INT_BUSOFF_IRQ_EN_SHIFT            20U
#define CAN_INT_BUSOFF_IRQ_EN_MASK             ((uint32_t)(1UL << CAN_INT_BUSOFF_IRQ_EN_SHIFT))
#define CAN_INT_OVERRUN_IRQ_EN_SHIFT           19U
#define CAN_INT_OVERRUN_IRQ_EN_MASK            ((uint32_t)(1UL << CAN_INT_OVERRUN_IRQ_EN_SHIFT))
#define CAN_INT_ERR_WARNING_IRQ_EN_SHIFT       18U
#define CAN_INT_ERR_WARNING_IRQ_EN_MASK        ((uint32_t)(1UL << CAN_INT_ERR_WARNING_IRQ_EN_SHIFT))
#define CAN_INT_TX_IRQ_EN_SHIFT                17U
#define CAN_INT_TX_IRQ_EN_MASK                 ((uint32_t)(1UL << CAN_INT_TX_IRQ_EN_SHIFT))
#define CAN_INT_RX_IRQ_EN_SHIFT                16U
#define CAN_INT_RX_IRQ_EN_MASK                 ((uint32_t)(1UL << CAN_INT_RX_IRQ_EN_SHIFT))

#define CAN_INT_ENABLE_SHIFT  16U
#define CAN_INT_ENABLE_MASK   ((uint32_t)0x0FFF0000U)

#define CAN_INT_OVERLOAD_FRAME_IRQ_FLAG_SHIFT   11U
#define CAN_INT_OVERLOAD_FRAME_IRQ_FLAG_MASK    ((uint32_t)(1UL << CAN_INT_OVERLOAD_FRAME_IRQ_FLAG_SHIFT))
#define CAN_INT_TX_BUF_FREE_IRQ_FLAG_SHIFT      10U
#define CAN_INT_TX_BUF_FREE_IRQ_FLAG_MASK       ((uint32_t)(1UL << CAN_INT_TX_BUF_FREE_IRQ_FLAG_SHIFT))
#define CAN_INT_DMA_IRQ_FLAG_SHIFT              9U
#define CAN_INT_DMA_IRQ_FLAG_MASK               ((uint32_t)(1UL << CAN_INT_DMA_IRQ_FLAG_SHIFT))
#define CAN_INT_WAKEUP_IRQ_FLAG_SHIFT           8U
#define CAN_INT_WAKEUP_IRQ_FLAG_MASK            ((uint32_t)(1UL << CAN_INT_WAKEUP_IRQ_FLAG_SHIFT))
#define CAN_INT_BUS_ERR_IRQ_FLAG_SHIFT          7U
#define CAN_INT_BUS_ERR_IRQ_FLAG_MASK           ((uint32_t)(1UL << CAN_INT_BUS_ERR_IRQ_FLAG_SHIFT))
#define CAN_INT_ARB_LOST_IRQ_FLAG_SHIFT         6U
#define CAN_INT_ARB_LOST_IRQ_FLAG_MASK          ((uint32_t)(1UL << CAN_INT_ARB_LOST_IRQ_FLAG_SHIFT))
#define CAN_INT_ERR_PASSIVE_IRQ_FLAG_SHIFT      5U
#define CAN_INT_ERR_PASSIVE_IRQ_FLAG_MASK       ((uint32_t)(1UL << CAN_INT_ERR_PASSIVE_IRQ_FLAG_SHIFT))
#define CAN_INT_BUSOFF_IRQ_FLAG_SHIFT           4U
#define CAN_INT_BUSOFF_IRQ_FLAG_MASK            ((uint32_t)(1UL << CAN_INT_BUSOFF_IRQ_FLAG_SHIFT))
#define CAN_INT_OVERRUN_IRQ_FLAG_SHIFT          3U
#define CAN_INT_OVERRUN_IRQ_FLAG_MASK           ((uint32_t)(1UL << CAN_INT_OVERRUN_IRQ_FLAG_SHIFT))
#define CAN_INT_ERR_WARNING_IRQ_FLAG_SHIFT      2U
#define CAN_INT_ERR_WARNING_IRQ_FLAG_MASK       ((uint32_t)(1UL << CAN_INT_ERR_WARNING_IRQ_FLAG_SHIFT))
#define CAN_INT_TX_IRQ_FLAG_SHIFT               1U
#define CAN_INT_TX_IRQ_FLAG_MASK                ((uint32_t)(1UL << CAN_INT_TX_IRQ_FLAG_SHIFT))
#define CAN_INT_RX_IRQ_FLAG_SHIFT               0U
#define CAN_INT_RX_IRQ_FLAG_MASK                ((uint32_t)(1UL << CAN_INT_RX_IRQ_FLAG_SHIFT))

#define CAN_INT_FLAGS_MASK  ((uint32_t)0x00000FFFU)

/* ==========================================================================
 * BTR register (0x10)
 * ========================================================================== */
#define CAN_BTR_SAW_SHIFT      15U
#define CAN_BTR_SAW_MASK       ((uint32_t)(1UL << CAN_BTR_SAW_SHIFT))
#define CAN_BTR_TSEG2_SHIFT    12U
#define CAN_BTR_TSEG2_MASK     ((uint32_t)(0x7UL << CAN_BTR_TSEG2_SHIFT))
#define CAN_BTR_TSEG1_SHIFT    8U
#define CAN_BTR_TSEG1_MASK     ((uint32_t)(0xFUL << CAN_BTR_TSEG1_SHIFT))
#define CAN_BTR_SJW_SHIFT      6U
#define CAN_BTR_SJW_MASK       ((uint32_t)(0x3UL << CAN_BTR_SJW_SHIFT))
#define CAN_BTR_CANCS_SHIFT    0U
#define CAN_BTR_CANCS_MASK     ((uint32_t)(0x3FUL << CAN_BTR_CANCS_SHIFT))

/* ==========================================================================
 * FDTR register (0x14)
 * ========================================================================== */
#define CAN_FDTR_SW_SSP_SHIFT      31U
#define CAN_FDTR_SW_SSP_MASK       ((uint32_t)(1UL << CAN_FDTR_SW_SSP_SHIFT))
#define CAN_FDTR_SSP_SEL_SHIFT     28U
#define CAN_FDTR_SSP_SEL_MASK      ((uint32_t)(0x7UL << CAN_FDTR_SSP_SEL_SHIFT))
#define CAN_FDTR_FDTSEG2_SHIFT     12U
#define CAN_FDTR_FDTSEG2_MASK      ((uint32_t)(0x7UL << CAN_FDTR_FDTSEG2_SHIFT))
#define CAN_FDTR_FDTSEG1_SHIFT     8U
#define CAN_FDTR_FDTSEG1_MASK      ((uint32_t)(0xFUL << CAN_FDTR_FDTSEG1_SHIFT))
#define CAN_FDTR_FDSJW_SHIFT       6U
#define CAN_FDTR_FDSJW_MASK        ((uint32_t)(0x3UL << CAN_FDTR_FDSJW_SHIFT))
#define CAN_FDTR_CANFDCS_SHIFT     0U
#define CAN_FDTR_CANFDCS_MASK      ((uint32_t)(0x3FUL << CAN_FDTR_CANFDCS_SHIFT))

/* ==========================================================================
 * FLT register (0x18)
 * ========================================================================== */
#define CAN_FLT_ARB_LOST_CAPTURE_SHIFT  16U
#define CAN_FLT_ARB_LOST_CAPTURE_MASK   ((uint32_t)(0x1FUL << CAN_FLT_ARB_LOST_CAPTURE_SHIFT))
#define CAN_FLT_FILTER_MATCH_SHIFT      8U
#define CAN_FLT_FILTER_MATCH_MASK       ((uint32_t)(0xFUL << CAN_FLT_FILTER_MATCH_SHIFT))
#define CAN_FLT_FILTER_EN_SHIFT         0U
#define CAN_FLT_FILTER_EN_MASK          ((uint32_t)(0xFUL << CAN_FLT_FILTER_EN_SHIFT))

/* ==========================================================================
 * ERR register (0x1C)
 * ========================================================================== */
#define CAN_ERR_TX_ERR_CNT_SHIFT    24U
#define CAN_ERR_TX_ERR_CNT_MASK     ((uint32_t)(0xFFUL << CAN_ERR_TX_ERR_CNT_SHIFT))
#define CAN_ERR_RX_ERR_CNT_SHIFT    16U
#define CAN_ERR_RX_ERR_CNT_MASK     ((uint32_t)(0xFFUL << CAN_ERR_RX_ERR_CNT_SHIFT))
#define CAN_ERR_ERR_LIMIT_SHIFT     8U
#define CAN_ERR_ERR_LIMIT_MASK      ((uint32_t)(0xFFUL << CAN_ERR_ERR_LIMIT_SHIFT))
#define CAN_ERR_ERR_CODE_SHIFT      6U
#define CAN_ERR_ERR_CODE_MASK       ((uint32_t)(0x3UL << CAN_ERR_ERR_CODE_SHIFT))
#define CAN_ERR_ERR_DIR_SHIFT       5U
#define CAN_ERR_ERR_DIR_MASK        ((uint32_t)(1UL << CAN_ERR_ERR_DIR_SHIFT))
#define CAN_ERR_ERR_SEG_SHIFT       0U
#define CAN_ERR_ERR_SEG_MASK        ((uint32_t)(0x1FUL << CAN_ERR_ERR_SEG_SHIFT))

/* ==========================================================================
 * TFIR register (0x40)
 * ========================================================================== */
#define CAN_TFIR_FRAME_FORMAT_SHIFT     7U
#define CAN_TFIR_FRAME_FORMAT_MASK      ((uint32_t)(1UL << CAN_TFIR_FRAME_FORMAT_SHIFT))
#define CAN_TFIR_REMOTE_FRAME_SHIFT     6U
#define CAN_TFIR_REMOTE_FRAME_MASK      ((uint32_t)(1UL << CAN_TFIR_REMOTE_FRAME_SHIFT))
#define CAN_TFIR_FD_SHIFT               5U
#define CAN_TFIR_FD_MASK                ((uint32_t)(1UL << CAN_TFIR_FD_SHIFT))
#define CAN_TFIR_BRS_SHIFT              4U
#define CAN_TFIR_BRS_MASK               ((uint32_t)(1UL << CAN_TFIR_BRS_SHIFT))
#define CAN_TFIR_DLC_SHIFT              0U
#define CAN_TFIR_DLC_MASK               ((uint32_t)(0xFUL << CAN_TFIR_DLC_SHIFT))

/* ==========================================================================
 * TXID register (0x44)
 * ========================================================================== */
#define CAN_TXID_MASK  ((uint32_t)0x1FFFFFFFU)

/* ==========================================================================
 * RFIR register (0x90)
 * ========================================================================== */
#define CAN_RFIR_RX_FILTER_SHIFT                16U
#define CAN_RFIR_RX_FILTER_MASK                 ((uint32_t)(0xFUL << CAN_RFIR_RX_FILTER_SHIFT))
#define CAN_RFIR_ESI_SHIFT                      8U
#define CAN_RFIR_ESI_MASK                       ((uint32_t)(1UL << CAN_RFIR_ESI_SHIFT))
#define CAN_RFIR_FRAME_FORMAT_SHIFT             7U
#define CAN_RFIR_FRAME_FORMAT_MASK              ((uint32_t)(1UL << CAN_RFIR_FRAME_FORMAT_SHIFT))
#define CAN_RFIR_REMOTE_FRAME_TRANS_REQ_SHIFT   6U
#define CAN_RFIR_REMOTE_FRAME_TRANS_REQ_MASK    ((uint32_t)(1UL << CAN_RFIR_REMOTE_FRAME_TRANS_REQ_SHIFT))
#define CAN_RFIR_FD_FORMAT_SHIFT                5U
#define CAN_RFIR_FD_FORMAT_MASK                 ((uint32_t)(1UL << CAN_RFIR_FD_FORMAT_SHIFT))
#define CAN_RFIR_BRS_SHIFT                      4U
#define CAN_RFIR_BRS_MASK                       ((uint32_t)(1UL << CAN_RFIR_BRS_SHIFT))
#define CAN_RFIR_DLC_SHIFT                      0U
#define CAN_RFIR_DLC_MASK                       ((uint32_t)(0xFUL << CAN_RFIR_DLC_SHIFT))

/* ==========================================================================
 * RXID register (0x94)
 * ========================================================================== */
#define CAN_RXID_MASK  ((uint32_t)0x1FFFFFFFU)

/* ==========================================================================
 * SL register (0xFC)
 * ========================================================================== */
#define CAN_SL_IP_RESET_SHIFT   31U
#define CAN_SL_IP_RESET_MASK    ((uint32_t)(1UL << CAN_SL_IP_RESET_SHIFT))
#define CAN_SL_TX_OFF_SHIFT     25U
#define CAN_SL_TX_OFF_MASK      ((uint32_t)(1UL << CAN_SL_TX_OFF_SHIFT))
#define CAN_SL_SELFLOOP_SHIFT   24U
#define CAN_SL_SELFLOOP_MASK    ((uint32_t)(1UL << CAN_SL_SELFLOOP_SHIFT))
#define CAN_SL_KEY_SHIFT        16U
#define CAN_SL_KEY_MASK         ((uint32_t)(0xFUL << CAN_SL_KEY_SHIFT))

/* ==========================================================================
 * AF filter field masks
 * ========================================================================== */
#define CAN_AF_ID_MASK  ((uint32_t)0x1FFFFFFFU)
#define CAN_AF_MK_MASK  ((uint32_t)0x1FFFFFFFU)

#ifdef __cplusplus
}
#endif

#endif /* G32S10_CAN_REGS_H */
