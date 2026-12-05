/**
 * @file i2c_regs.h
 * @brief G32S10 I2C register layout, bitfield macros, and instance macros.
 */
#ifndef G32S10_I2C_REGS_H
#define G32S10_I2C_REGS_H

#include "base.h"
#include "im_reg.h"
#include "im_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief G32S10 I2C peripheral register layout.
 *
 * Registers are modeled as 32-bit words. Offset 0x084 is reserved on G32S10.
 */
struct i2c_regs {
    __IO uint32_t con;                /**< 0x000 Control register. */
    __IO uint32_t tar;                /**< 0x004 Target address register. */
    __IO uint32_t sar;                /**< 0x008 Slave address register. */
    __IO uint32_t hs_maddr;           /**< 0x00C High-speed master code address register. */
    __IO uint32_t data_cmd;           /**< 0x010 TX/RX data command register. */
    __IO uint32_t ss_scl_hcnt;        /**< 0x014 Standard-speed SCL high count register. */
    __IO uint32_t ss_scl_lcnt;        /**< 0x018 Standard-speed SCL low count register. */
    __IO uint32_t fs_scl_hcnt;        /**< 0x01C Fast/Fast-plus SCL high count register. */
    __IO uint32_t fs_scl_lcnt;        /**< 0x020 Fast/Fast-plus SCL low count register. */
    __IO uint32_t hs_scl_hcnt;        /**< 0x024 High-speed SCL high count register. */
    __IO uint32_t hs_scl_lcnt;        /**< 0x028 High-speed SCL low count register. */
    __I  uint32_t intr_stat;          /**< 0x02C Masked interrupt status register. */
    __IO uint32_t intr_mask;          /**< 0x030 Interrupt mask register. */
    __I  uint32_t raw_intr_stat;      /**< 0x034 Raw interrupt status register. */
    __IO uint32_t rx_tl;              /**< 0x038 RX FIFO threshold level register. */
    __IO uint32_t tx_tl;              /**< 0x03C TX FIFO threshold level register. */
    __I  uint32_t clr_intr;           /**< 0x040 Clear combined interrupt register. */
    __I  uint32_t clr_rx_under;       /**< 0x044 Clear RX underflow interrupt register. */
    __I  uint32_t clr_rx_over;        /**< 0x048 Clear RX overflow interrupt register. */
    __I  uint32_t clr_tx_over;        /**< 0x04C Clear TX overflow interrupt register. */
    __I  uint32_t clr_rd_req;         /**< 0x050 Clear read-request interrupt register. */
    __I  uint32_t clr_tx_abrt;        /**< 0x054 Clear TX abort interrupt register. */
    __I  uint32_t clr_rx_done;        /**< 0x058 Clear RX done interrupt register. */
    __I  uint32_t clr_activity;       /**< 0x05C Clear activity interrupt register. */
    __I  uint32_t clr_stop_det;       /**< 0x060 Clear stop-detect interrupt register. */
    __I  uint32_t clr_start_det;      /**< 0x064 Clear start-detect interrupt register. */
    __I  uint32_t clr_gen_call;       /**< 0x068 Clear general-call interrupt register. */
    __IO uint32_t enable;             /**< 0x06C Enable/abort register. */
    __I  uint32_t status;             /**< 0x070 Status register. */
    __I  uint32_t txflr;              /**< 0x074 TX FIFO level register. */
    __I  uint32_t rxflr;              /**< 0x078 RX FIFO level register. */
    __IO uint32_t sda_hold;           /**< 0x07C SDA hold register. */
    __I  uint32_t tx_abrt_source;     /**< 0x080 TX abort source register. */
    uint32_t reserved_0[1];           /**< 0x084 Reserved. */
    __IO uint32_t dma_cr;             /**< 0x088 DMA control register. */
    __IO uint32_t dma_tdlr;           /**< 0x08C DMA TX data level register. */
    __IO uint32_t dma_rdlr;           /**< 0x090 DMA RX data level register. */
    __IO uint32_t sda_setup;          /**< 0x094 SDA setup register. */
    __IO uint32_t ack_general_call;   /**< 0x098 ACK general call register. */
    __I  uint32_t enable_status;      /**< 0x09C Enable status register. */
    __IO uint32_t fs_spklen;          /**< 0x0A0 Standard/Fast spike suppression length register. */
    __IO uint32_t hs_spklen;          /**< 0x0A4 High-speed spike suppression length register. */
};

/** @brief I2C register block type. */
typedef struct i2c_regs i2c_regs_t;

/** @name I2C instance macros
 *  @{
 */
#define I2C0  ((i2c_regs_t *)(uintptr_t)I2C0_IOBASE)
#define I2C1  ((i2c_regs_t *)(uintptr_t)I2C1_IOBASE)
#define I2C2  ((i2c_regs_t *)(uintptr_t)I2C2_IOBASE)
/** @} */

/* ==========================================================================
 * CON register (0x000)
 * ========================================================================== */
#define I2C_CON_MASTER_MODE_SHIFT               0U
#define I2C_CON_MASTER_MODE_MASK                ((uint32_t)(1UL << I2C_CON_MASTER_MODE_SHIFT))
#define I2C_CON_SPEED_SHIFT                     1U
#define I2C_CON_SPEED_MASK                      ((uint32_t)(0x3UL << I2C_CON_SPEED_SHIFT))
#define I2C_CON_SPEED_STANDARD                  ((uint32_t)(1UL << I2C_CON_SPEED_SHIFT))
#define I2C_CON_SPEED_FAST                      ((uint32_t)(2UL << I2C_CON_SPEED_SHIFT))
#define I2C_CON_SPEED_HIGH                      ((uint32_t)(3UL << I2C_CON_SPEED_SHIFT))
#define I2C_CON_10BITADDR_SLAVE_SHIFT           3U
#define I2C_CON_10BITADDR_SLAVE_MASK            ((uint32_t)(1UL << I2C_CON_10BITADDR_SLAVE_SHIFT))
#define I2C_CON_10BITADDR_MASTER_STATUS_SHIFT   4U
#define I2C_CON_10BITADDR_MASTER_STATUS_MASK    ((uint32_t)(1UL << I2C_CON_10BITADDR_MASTER_STATUS_SHIFT))
#define I2C_CON_RESTART_EN_SHIFT                5U
#define I2C_CON_RESTART_EN_MASK                 ((uint32_t)(1UL << I2C_CON_RESTART_EN_SHIFT))
#define I2C_CON_SLAVE_DISABLE_SHIFT             6U
#define I2C_CON_SLAVE_DISABLE_MASK              ((uint32_t)(1UL << I2C_CON_SLAVE_DISABLE_SHIFT))

/* ==========================================================================
 * TAR register (0x004)
 * ========================================================================== */
#define I2C_TAR_ADDRESS_SHIFT                0U
#define I2C_TAR_ADDRESS_MASK                 ((uint32_t)(0x3FFUL << I2C_TAR_ADDRESS_SHIFT))
#define I2C_TAR_ADDRESS_7BIT_MASK            ((uint32_t)(0x7FUL << I2C_TAR_ADDRESS_SHIFT))
#define I2C_TAR_GC_OR_START_SHIFT            10U
#define I2C_TAR_GC_OR_START_MASK             ((uint32_t)(1UL << I2C_TAR_GC_OR_START_SHIFT))
#define I2C_TAR_SPECIAL_SHIFT                11U
#define I2C_TAR_SPECIAL_MASK                 ((uint32_t)(1UL << I2C_TAR_SPECIAL_SHIFT))
#define I2C_TAR_10BITADDR_MASTER_SHIFT       12U
#define I2C_TAR_10BITADDR_MASTER_MASK        ((uint32_t)(1UL << I2C_TAR_10BITADDR_MASTER_SHIFT))

/* ==========================================================================
 * SAR register (0x008)
 * ========================================================================== */
#define I2C_SAR_ADDRESS_SHIFT  0U
#define I2C_SAR_ADDRESS_MASK   ((uint32_t)(0x3FFUL << I2C_SAR_ADDRESS_SHIFT))

/* ==========================================================================
 * HS_MADDR register (0x00C)
 * ========================================================================== */
#define I2C_HS_MADDR_CODE_SHIFT  0U
#define I2C_HS_MADDR_CODE_MASK   ((uint32_t)(0x7UL << I2C_HS_MADDR_CODE_SHIFT))

/* ==========================================================================
 * DATA_CMD register (0x010)
 * ========================================================================== */
#define I2C_DATA_CMD_DATA_SHIFT     0U
#define I2C_DATA_CMD_DATA_MASK      ((uint32_t)(0xFFUL << I2C_DATA_CMD_DATA_SHIFT))
#define I2C_DATA_CMD_READ_SHIFT     8U
#define I2C_DATA_CMD_READ_MASK      ((uint32_t)(1UL << I2C_DATA_CMD_READ_SHIFT))
#define I2C_DATA_CMD_STOP_SHIFT     9U
#define I2C_DATA_CMD_STOP_MASK      ((uint32_t)(1UL << I2C_DATA_CMD_STOP_SHIFT))
#define I2C_DATA_CMD_RESTART_SHIFT  10U
#define I2C_DATA_CMD_RESTART_MASK   ((uint32_t)(1UL << I2C_DATA_CMD_RESTART_SHIFT))

/* ==========================================================================
 * SS_SCL_HCNT register (0x014)
 * ========================================================================== */
#define I2C_SS_SCL_HCNT_SHIFT  0U
#define I2C_SS_SCL_HCNT_MASK   ((uint32_t)0xFFFFUL)

/* ==========================================================================
 * SS_SCL_LCNT register (0x018)
 * ========================================================================== */
#define I2C_SS_SCL_LCNT_SHIFT  0U
#define I2C_SS_SCL_LCNT_MASK   ((uint32_t)0xFFFFUL)

/* ==========================================================================
 * FS_SCL_HCNT register (0x01C)
 * ========================================================================== */
#define I2C_FS_SCL_HCNT_SHIFT  0U
#define I2C_FS_SCL_HCNT_MASK   ((uint32_t)0xFFFFUL)

/* ==========================================================================
 * FS_SCL_LCNT register (0x020)
 * ========================================================================== */
#define I2C_FS_SCL_LCNT_SHIFT  0U
#define I2C_FS_SCL_LCNT_MASK   ((uint32_t)0xFFFFUL)

/* ==========================================================================
 * HS_SCL_HCNT register (0x024)
 * ========================================================================== */
#define I2C_HS_SCL_HCNT_SHIFT  0U
#define I2C_HS_SCL_HCNT_MASK   ((uint32_t)0xFFFFUL)

/* ==========================================================================
 * HS_SCL_LCNT register (0x028)
 * ========================================================================== */
#define I2C_HS_SCL_LCNT_SHIFT  0U
#define I2C_HS_SCL_LCNT_MASK   ((uint32_t)0xFFFFUL)

/* ==========================================================================
 * INTR_STAT register (0x02C)
 * INTR_MASK register (0x030)
 * RAW_INTR_STAT register (0x034)
 * ========================================================================== */
#define I2C_INT_RX_UNDER_SHIFT      0U
#define I2C_INT_RX_UNDER_MASK       ((uint32_t)(1UL << I2C_INT_RX_UNDER_SHIFT))
#define I2C_INT_RX_OVER_SHIFT       1U
#define I2C_INT_RX_OVER_MASK        ((uint32_t)(1UL << I2C_INT_RX_OVER_SHIFT))
#define I2C_INT_RX_FULL_SHIFT       2U
#define I2C_INT_RX_FULL_MASK        ((uint32_t)(1UL << I2C_INT_RX_FULL_SHIFT))
#define I2C_INT_TX_OVER_SHIFT       3U
#define I2C_INT_TX_OVER_MASK        ((uint32_t)(1UL << I2C_INT_TX_OVER_SHIFT))
#define I2C_INT_TX_EMPTY_SHIFT      4U
#define I2C_INT_TX_EMPTY_MASK       ((uint32_t)(1UL << I2C_INT_TX_EMPTY_SHIFT))
#define I2C_INT_RD_REQ_SHIFT        5U
#define I2C_INT_RD_REQ_MASK         ((uint32_t)(1UL << I2C_INT_RD_REQ_SHIFT))
#define I2C_INT_TX_ABRT_SHIFT       6U
#define I2C_INT_TX_ABRT_MASK        ((uint32_t)(1UL << I2C_INT_TX_ABRT_SHIFT))
#define I2C_INT_RX_DONE_SHIFT       7U
#define I2C_INT_RX_DONE_MASK        ((uint32_t)(1UL << I2C_INT_RX_DONE_SHIFT))
#define I2C_INT_ACTIVITY_SHIFT      8U
#define I2C_INT_ACTIVITY_MASK       ((uint32_t)(1UL << I2C_INT_ACTIVITY_SHIFT))
#define I2C_INT_STOP_DET_SHIFT      9U
#define I2C_INT_STOP_DET_MASK       ((uint32_t)(1UL << I2C_INT_STOP_DET_SHIFT))
#define I2C_INT_START_DET_SHIFT     10U
#define I2C_INT_START_DET_MASK      ((uint32_t)(1UL << I2C_INT_START_DET_SHIFT))
#define I2C_INT_GEN_CALL_SHIFT      11U
#define I2C_INT_GEN_CALL_MASK       ((uint32_t)(1UL << I2C_INT_GEN_CALL_SHIFT))
#define I2C_INT_MST_ON_HOLD_SHIFT   13U
#define I2C_INT_MST_ON_HOLD_MASK    ((uint32_t)(1UL << I2C_INT_MST_ON_HOLD_SHIFT))

#define I2C_INT_ALL_MASK  ((uint32_t)(I2C_INT_RX_UNDER_MASK | \
                                      I2C_INT_RX_OVER_MASK | \
                                      I2C_INT_RX_FULL_MASK | \
                                      I2C_INT_TX_OVER_MASK | \
                                      I2C_INT_TX_EMPTY_MASK | \
                                      I2C_INT_RD_REQ_MASK | \
                                      I2C_INT_TX_ABRT_MASK | \
                                      I2C_INT_RX_DONE_MASK | \
                                      I2C_INT_ACTIVITY_MASK | \
                                      I2C_INT_STOP_DET_MASK | \
                                      I2C_INT_START_DET_MASK | \
                                      I2C_INT_GEN_CALL_MASK | \
                                      I2C_INT_MST_ON_HOLD_MASK))

/* ==========================================================================
 * RX_TL register (0x038)
 * ========================================================================== */
#define I2C_RX_TL_SHIFT  0U
#define I2C_RX_TL_MASK   ((uint32_t)0xFFUL)

/* ==========================================================================
 * TX_TL register (0x03C)
 * ========================================================================== */
#define I2C_TX_TL_SHIFT  0U
#define I2C_TX_TL_MASK   ((uint32_t)0xFFUL)

/* ==========================================================================
 * ENABLE register (0x06C)
 * ========================================================================== */
#define I2C_ENABLE_CONTROLLER_SHIFT  0U
#define I2C_ENABLE_CONTROLLER_MASK   ((uint32_t)(1UL << I2C_ENABLE_CONTROLLER_SHIFT))
#define I2C_ENABLE_ABORT_SHIFT       1U
#define I2C_ENABLE_ABORT_MASK        ((uint32_t)(1UL << I2C_ENABLE_ABORT_SHIFT))

/* ==========================================================================
 * STATUS register (0x070)
 * ========================================================================== */
#define I2C_STATUS_ACTIVITY_SHIFT       0U
#define I2C_STATUS_ACTIVITY_MASK        ((uint32_t)(1UL << I2C_STATUS_ACTIVITY_SHIFT))
#define I2C_STATUS_TFNF_SHIFT           1U
#define I2C_STATUS_TFNF_MASK            ((uint32_t)(1UL << I2C_STATUS_TFNF_SHIFT))
#define I2C_STATUS_TFE_SHIFT            2U
#define I2C_STATUS_TFE_MASK             ((uint32_t)(1UL << I2C_STATUS_TFE_SHIFT))
#define I2C_STATUS_RFNE_SHIFT           3U
#define I2C_STATUS_RFNE_MASK            ((uint32_t)(1UL << I2C_STATUS_RFNE_SHIFT))
#define I2C_STATUS_RFF_SHIFT            4U
#define I2C_STATUS_RFF_MASK             ((uint32_t)(1UL << I2C_STATUS_RFF_SHIFT))
#define I2C_STATUS_MST_ACTIVITY_SHIFT   5U
#define I2C_STATUS_MST_ACTIVITY_MASK    ((uint32_t)(1UL << I2C_STATUS_MST_ACTIVITY_SHIFT))
#define I2C_STATUS_SLV_ACTIVITY_SHIFT   6U
#define I2C_STATUS_SLV_ACTIVITY_MASK    ((uint32_t)(1UL << I2C_STATUS_SLV_ACTIVITY_SHIFT))

/* ==========================================================================
 * TXFLR register (0x074)
 * ========================================================================== */
#define I2C_TXFLR_SHIFT  0U
#define I2C_TXFLR_MASK   ((uint32_t)0x3FUL)

/* ==========================================================================
 * RXFLR register (0x078)
 * ========================================================================== */
#define I2C_RXFLR_SHIFT  0U
#define I2C_RXFLR_MASK   ((uint32_t)0x3FUL)

/* ==========================================================================
 * SDA_HOLD register (0x07C)
 * ========================================================================== */
#define I2C_SDA_HOLD_TX_SHIFT  0U
#define I2C_SDA_HOLD_TX_MASK   ((uint32_t)(0xFFFFUL << I2C_SDA_HOLD_TX_SHIFT))
#define I2C_SDA_HOLD_RX_SHIFT  16U
#define I2C_SDA_HOLD_RX_MASK   ((uint32_t)(0xFFUL << I2C_SDA_HOLD_RX_SHIFT))

/* ==========================================================================
 * TX_ABRT_SOURCE register (0x080)
 * ========================================================================== */
#define I2C_TX_ABRT_7B_ADDR_NOACK_SHIFT      0U
#define I2C_TX_ABRT_7B_ADDR_NOACK_MASK       ((uint32_t)(1UL << I2C_TX_ABRT_7B_ADDR_NOACK_SHIFT))
#define I2C_TX_ABRT_10ADDR1_NOACK_SHIFT      1U
#define I2C_TX_ABRT_10ADDR1_NOACK_MASK       ((uint32_t)(1UL << I2C_TX_ABRT_10ADDR1_NOACK_SHIFT))
#define I2C_TX_ABRT_10ADDR2_NOACK_SHIFT      2U
#define I2C_TX_ABRT_10ADDR2_NOACK_MASK       ((uint32_t)(1UL << I2C_TX_ABRT_10ADDR2_NOACK_SHIFT))
#define I2C_TX_ABRT_TXDATA_NOACK_SHIFT       3U
#define I2C_TX_ABRT_TXDATA_NOACK_MASK        ((uint32_t)(1UL << I2C_TX_ABRT_TXDATA_NOACK_SHIFT))
#define I2C_TX_ABRT_GCALL_NOACK_SHIFT        4U
#define I2C_TX_ABRT_GCALL_NOACK_MASK         ((uint32_t)(1UL << I2C_TX_ABRT_GCALL_NOACK_SHIFT))
#define I2C_TX_ABRT_GCALL_READ_SHIFT         5U
#define I2C_TX_ABRT_GCALL_READ_MASK          ((uint32_t)(1UL << I2C_TX_ABRT_GCALL_READ_SHIFT))
#define I2C_TX_ABRT_HS_ACKDET_SHIFT          6U
#define I2C_TX_ABRT_HS_ACKDET_MASK           ((uint32_t)(1UL << I2C_TX_ABRT_HS_ACKDET_SHIFT))
#define I2C_TX_ABRT_SBYTE_ACKDET_SHIFT       7U
#define I2C_TX_ABRT_SBYTE_ACKDET_MASK        ((uint32_t)(1UL << I2C_TX_ABRT_SBYTE_ACKDET_SHIFT))
#define I2C_TX_ABRT_HS_NORSTRT_SHIFT         8U
#define I2C_TX_ABRT_HS_NORSTRT_MASK          ((uint32_t)(1UL << I2C_TX_ABRT_HS_NORSTRT_SHIFT))
#define I2C_TX_ABRT_SBYTE_NORSTRT_SHIFT      9U
#define I2C_TX_ABRT_SBYTE_NORSTRT_MASK       ((uint32_t)(1UL << I2C_TX_ABRT_SBYTE_NORSTRT_SHIFT))
#define I2C_TX_ABRT_10B_RD_NORSTRT_SHIFT     10U
#define I2C_TX_ABRT_10B_RD_NORSTRT_MASK      ((uint32_t)(1UL << I2C_TX_ABRT_10B_RD_NORSTRT_SHIFT))
#define I2C_TX_ABRT_MASTER_DIS_SHIFT         11U
#define I2C_TX_ABRT_MASTER_DIS_MASK          ((uint32_t)(1UL << I2C_TX_ABRT_MASTER_DIS_SHIFT))
#define I2C_TX_ABRT_ARB_LOST_SHIFT           12U
#define I2C_TX_ABRT_ARB_LOST_MASK            ((uint32_t)(1UL << I2C_TX_ABRT_ARB_LOST_SHIFT))
#define I2C_TX_ABRT_SLVFLUSH_TXFIFO_SHIFT    13U
#define I2C_TX_ABRT_SLVFLUSH_TXFIFO_MASK     ((uint32_t)(1UL << I2C_TX_ABRT_SLVFLUSH_TXFIFO_SHIFT))
#define I2C_TX_ABRT_SLV_ARBLOST_SHIFT        14U
#define I2C_TX_ABRT_SLV_ARBLOST_MASK         ((uint32_t)(1UL << I2C_TX_ABRT_SLV_ARBLOST_SHIFT))
#define I2C_TX_ABRT_SLVRD_INTX_SHIFT         15U
#define I2C_TX_ABRT_SLVRD_INTX_MASK          ((uint32_t)(1UL << I2C_TX_ABRT_SLVRD_INTX_SHIFT))
#define I2C_TX_ABRT_USER_ABRT_SHIFT          16U
#define I2C_TX_ABRT_USER_ABRT_MASK           ((uint32_t)(1UL << I2C_TX_ABRT_USER_ABRT_SHIFT))
#define I2C_TX_ABRT_FLUSH_COUNT_SHIFT        24U
#define I2C_TX_ABRT_FLUSH_COUNT_MASK         ((uint32_t)(0xFFUL << I2C_TX_ABRT_FLUSH_COUNT_SHIFT))

/* ==========================================================================
 * DMA_CR register (0x088)
 * ========================================================================== */
#define I2C_DMA_CR_RX_ENABLE_SHIFT  0U
#define I2C_DMA_CR_RX_ENABLE_MASK   ((uint32_t)(1UL << I2C_DMA_CR_RX_ENABLE_SHIFT))
#define I2C_DMA_CR_TX_ENABLE_SHIFT  1U
#define I2C_DMA_CR_TX_ENABLE_MASK   ((uint32_t)(1UL << I2C_DMA_CR_TX_ENABLE_SHIFT))

/* ==========================================================================
 * DMA_TDLR register (0x08C)
 * ========================================================================== */
#define I2C_DMA_TDLR_SHIFT  0U
#define I2C_DMA_TDLR_MASK   ((uint32_t)0x3FUL)

/* ==========================================================================
 * DMA_RDLR register (0x090)
 * ========================================================================== */
#define I2C_DMA_RDLR_SHIFT  0U
#define I2C_DMA_RDLR_MASK   ((uint32_t)0x3FUL)

/* ==========================================================================
 * SDA_SETUP register (0x094)
 * ========================================================================== */
#define I2C_SDA_SETUP_SHIFT  0U
#define I2C_SDA_SETUP_MASK   ((uint32_t)0xFFUL)

/* ==========================================================================
 * ACK_GENERAL_CALL register (0x098)
 * ========================================================================== */
#define I2C_ACK_GENERAL_CALL_ENABLE_SHIFT  0U
#define I2C_ACK_GENERAL_CALL_ENABLE_MASK   ((uint32_t)(1UL << I2C_ACK_GENERAL_CALL_ENABLE_SHIFT))

/* ==========================================================================
 * ENABLE_STATUS register (0x09C)
 * ========================================================================== */
#define I2C_ENABLE_STATUS_ENABLED_SHIFT               0U
#define I2C_ENABLE_STATUS_ENABLED_MASK                ((uint32_t)(1UL << I2C_ENABLE_STATUS_ENABLED_SHIFT))
#define I2C_ENABLE_STATUS_SLAVE_DISABLED_BUSY_SHIFT   1U
#define I2C_ENABLE_STATUS_SLAVE_DISABLED_BUSY_MASK    ((uint32_t)(1UL << I2C_ENABLE_STATUS_SLAVE_DISABLED_BUSY_SHIFT))
#define I2C_ENABLE_STATUS_MASTER_ABORT_DONE_SHIFT     2U
#define I2C_ENABLE_STATUS_MASTER_ABORT_DONE_MASK      ((uint32_t)(1UL << I2C_ENABLE_STATUS_MASTER_ABORT_DONE_SHIFT))

/* ==========================================================================
 * FS_SPKLEN register (0x0A0)
 * ========================================================================== */
#define I2C_FS_SPKLEN_SHIFT  0U
#define I2C_FS_SPKLEN_MASK   ((uint32_t)0xFFUL)

/* ==========================================================================
 * HS_SPKLEN register (0x0A4)
 * ========================================================================== */
#define I2C_HS_SPKLEN_SHIFT  0U
#define I2C_HS_SPKLEN_MASK   ((uint32_t)0xFFUL)

#ifdef __cplusplus
}
#endif

#endif /* G32S10_I2C_REGS_H */
