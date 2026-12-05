/**
 * @file sfc_regs.h
 * @brief G32S10 SFC base address, register layout, and helpers.
 */
#ifndef G32S10_SFC_REGS_H
#define G32S10_SFC_REGS_H

#include "base.h"
#include "im_reg.h"
#include "im_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief G32S10 SFC register layout.
 */
struct sfc_regs {
    __IO uint32_t glb0;                /**< 0x000 Global configuration register 0. */
    __IO uint32_t dev_conf;            /**< 0x004 Device port configuration register. */
    __IO uint32_t dev_sta_exp;         /**< 0x008 Device status expect register. */
    __I  uint32_t dev0_sta_rt;         /**< 0x00C Device 0 real-time status register. */
    __IO uint32_t dev_sta_msk;         /**< 0x010 Device status mask register. */
    __IO uint32_t tran_cfg0[6];        /**< 0x014-0x028 Phase transfer configuration 0 (phase 0..5). */
    __IO uint32_t tran_len;            /**< 0x02C Transfer length register. */
    __IO uint32_t dev_adr[6];          /**< 0x030-0x044 Phase device address (phase 0..5). */
    __IO uint32_t dev_plus[6];         /**< 0x048-0x05C Phase device address-plus (phase 0..5). */
    __IO uint32_t mem_addr;            /**< 0x060 Memory (buffer) address register. */
    __O  uint32_t trig;                /**< 0x064 Trigger register. */
    __I  uint32_t sr;                  /**< 0x068 Status register. */
    __O  uint32_t scr;                 /**< 0x06C Status clear register. */
    __IO uint32_t intc;                /**< 0x070 Interrupt control register. */
    __I  uint32_t fsm;                 /**< 0x074 Finite state machine register. */
    __IO uint32_t cge;                 /**< 0x078 Clock gate enable register. */
    __IO uint32_t cmd_idx;             /**< 0x07C Command index register. */
    __IO uint32_t col_addr;            /**< 0x080 Column address register. */
    __IO uint32_t row_addr;            /**< 0x084 Row address register. */
    __IO uint32_t sta_addr0;           /**< 0x088 Status address 0 register. */
    __IO uint32_t sta_addr1;           /**< 0x08C Status address 1 register. */
    __IO uint32_t des_addr;            /**< 0x090 DMA descriptor address register. */
    __IO uint32_t glb1;                /**< 0x094 Global configuration register 1. */
    __I  uint32_t dev1_sta_rt;         /**< 0x098 Device 1 real-time status register. */
    __IO uint32_t tran_cfg1[6];        /**< 0x09C-0x0B0 Phase transfer configuration 1 (phase 0..5). */
    uint32_t reserved_0[467];          /**< 0x0B4-0x7FF Reserved. */
    __IO uint32_t cdt[256];            /**< 0x800-0xBFF Command descriptor table (64 descriptors x 4 words). */
    uint32_t reserved_1[256];          /**< 0xC00-0xFFF Reserved. */
    __IO uint32_t dr;                  /**< 0x1000 Data register (CPU read/write data port). */
};

/** @brief SFC register block type. */
typedef struct sfc_regs sfc_regs_t;

/** @name SFC controller
 *  @{
 */
#define SFC ((sfc_regs_t *)(uintptr_t)SFC_IOBASE) /**< SFC registers. */
/** @} */

/* ==========================================================================
 * SFC_GLB0 register (0x000)
 * ========================================================================== */
#define SFC_GLB0_POLL_TIME_SHIFT               (16U)
#define SFC_GLB0_POLL_TIME_MASK                ((uint32_t)0xFFFFU << SFC_GLB0_POLL_TIME_SHIFT)
#define SFC_GLB0_DES_EN_SHIFT                  (15U)
#define SFC_GLB0_DES_EN_MASK                   ((uint32_t)1U << SFC_GLB0_DES_EN_SHIFT)
#define SFC_GLB0_CDT_EN_SHIFT                  (14U)
#define SFC_GLB0_CDT_EN_MASK                   ((uint32_t)1U << SFC_GLB0_CDT_EN_SHIFT)
#define SFC_GLB0_TRAN_DIR_SHIFT                (13U)
#define SFC_GLB0_TRAN_DIR_MASK                 ((uint32_t)1U << SFC_GLB0_TRAN_DIR_SHIFT)
#define SFC_GLB0_THRESHOLD_SHIFT               (7U)
#define SFC_GLB0_THRESHOLD_MASK                ((uint32_t)0x3FU << SFC_GLB0_THRESHOLD_SHIFT)
#define SFC_GLB0_OP_MODE_SHIFT                 (6U)
#define SFC_GLB0_OP_MODE_MASK                  ((uint32_t)1U << SFC_GLB0_OP_MODE_SHIFT)
#define SFC_GLB0_PHASE_NUM_SHIFT               (3U)
#define SFC_GLB0_PHASE_NUM_MASK                ((uint32_t)0x7U << SFC_GLB0_PHASE_NUM_SHIFT)
#define SFC_GLB0_WP_EN_SHIFT                   (2U)
#define SFC_GLB0_WP_EN_MASK                    ((uint32_t)1U << SFC_GLB0_WP_EN_SHIFT)
#define SFC_GLB0_BURST_MD_SHIFT                (0U)
#define SFC_GLB0_BURST_MD_MASK                 ((uint32_t)0x3U << SFC_GLB0_BURST_MD_SHIFT)
/* ==========================================================================
 * SFC_DEV_CONF register (0x004)
 * ========================================================================== */
#define SFC_DEV_CONF_STA_ENDIAN_SHIFT          (31U)
#define SFC_DEV_CONF_STA_ENDIAN_MASK           ((uint32_t)1U << SFC_DEV_CONF_STA_ENDIAN_SHIFT)
#define SFC_DEV_CONF_SMP_DELAY_SHIFT           (16U)
#define SFC_DEV_CONF_SMP_DELAY_MASK            ((uint32_t)0x1FU << SFC_DEV_CONF_SMP_DELAY_SHIFT)
#define SFC_DEV_CONF_CMD_TYPE_SHIFT            (15U)
#define SFC_DEV_CONF_CMD_TYPE_MASK             ((uint32_t)1U << SFC_DEV_CONF_CMD_TYPE_SHIFT)
#define SFC_DEV_CONF_STA_TYPE_SHIFT            (13U)
#define SFC_DEV_CONF_STA_TYPE_MASK             ((uint32_t)0x3U << SFC_DEV_CONF_STA_TYPE_SHIFT)
#define SFC_DEV_CONF_THOLD_SHIFT               (11U)
#define SFC_DEV_CONF_THOLD_MASK                ((uint32_t)0x3U << SFC_DEV_CONF_THOLD_SHIFT)
#define SFC_DEV_CONF_TSETUP_SHIFT              (9U)
#define SFC_DEV_CONF_TSETUP_MASK               ((uint32_t)0x3U << SFC_DEV_CONF_TSETUP_SHIFT)
#define SFC_DEV_CONF_TSH_SHIFT                 (5U)
#define SFC_DEV_CONF_TSH_MASK                  ((uint32_t)0xFU << SFC_DEV_CONF_TSH_SHIFT)
#define SFC_DEV_CONF_CPHA_SHIFT                (4U)
#define SFC_DEV_CONF_CPHA_MASK                 ((uint32_t)1U << SFC_DEV_CONF_CPHA_SHIFT)
#define SFC_DEV_CONF_CPOL_SHIFT                (3U)
#define SFC_DEV_CONF_CPOL_MASK                 ((uint32_t)1U << SFC_DEV_CONF_CPOL_SHIFT)
#define SFC_DEV_CONF_CE_DL_SHIFT               (2U)
#define SFC_DEV_CONF_CE_DL_MASK                ((uint32_t)1U << SFC_DEV_CONF_CE_DL_SHIFT)
#define SFC_DEV_CONF_HOLD_DL_SHIFT             (1U)
#define SFC_DEV_CONF_HOLD_DL_MASK              ((uint32_t)1U << SFC_DEV_CONF_HOLD_DL_SHIFT)
#define SFC_DEV_CONF_WP_DL_SHIFT               (0U)
#define SFC_DEV_CONF_WP_DL_MASK                ((uint32_t)1U << SFC_DEV_CONF_WP_DL_SHIFT)
/* ==========================================================================
 * SFC_TRAN_CFG0[n] registers (0x014-0x028)
 * ========================================================================== */
#define SFC_TRAN_CFG0_CLK_MODE_SHIFT           (29U)
#define SFC_TRAN_CFG0_CLK_MODE_MASK            ((uint32_t)0x7U << SFC_TRAN_CFG0_CLK_MODE_SHIFT)
#define SFC_TRAN_CFG0_ADDR_WIDTH_SHIFT         (26U)
#define SFC_TRAN_CFG0_ADDR_WIDTH_MASK          ((uint32_t)0x7U << SFC_TRAN_CFG0_ADDR_WIDTH_SHIFT)
#define SFC_TRAN_CFG0_POLL_EN_SHIFT            (25U)
#define SFC_TRAN_CFG0_POLL_EN_MASK             ((uint32_t)1U << SFC_TRAN_CFG0_POLL_EN_SHIFT)
#define SFC_TRAN_CFG0_CMD_EN_SHIFT             (24U)
#define SFC_TRAN_CFG0_CMD_EN_MASK              ((uint32_t)1U << SFC_TRAN_CFG0_CMD_EN_SHIFT)
#define SFC_TRAN_CFG0_PHASE_FORMAT_SHIFT       (23U)
#define SFC_TRAN_CFG0_PHASE_FORMAT_MASK        ((uint32_t)1U << SFC_TRAN_CFG0_PHASE_FORMAT_SHIFT)
#define SFC_TRAN_CFG0_DMY_BITS_SHIFT           (17U)
#define SFC_TRAN_CFG0_DMY_BITS_MASK            ((uint32_t)0x3FU << SFC_TRAN_CFG0_DMY_BITS_SHIFT)
#define SFC_TRAN_CFG0_DATA_EN_SHIFT            (16U)
#define SFC_TRAN_CFG0_DATA_EN_MASK             ((uint32_t)1U << SFC_TRAN_CFG0_DATA_EN_SHIFT)
#define SFC_TRAN_CFG0_CMD_SHIFT                (0U)
#define SFC_TRAN_CFG0_CMD_MASK                 ((uint32_t)0xFFFFU << SFC_TRAN_CFG0_CMD_SHIFT)
/* ==========================================================================
 * SFC_TRIG register (0x064)
 * ========================================================================== */
#define SFC_TRIG_FLUSH_SHIFT                   (2U)
#define SFC_TRIG_FLUSH_MASK                    ((uint32_t)1U << SFC_TRIG_FLUSH_SHIFT)
#define SFC_TRIG_STOP_SHIFT                    (1U)
#define SFC_TRIG_STOP_MASK                     ((uint32_t)1U << SFC_TRIG_STOP_SHIFT)
#define SFC_TRIG_START_SHIFT                   (0U)
#define SFC_TRIG_START_MASK                    ((uint32_t)1U << SFC_TRIG_START_SHIFT)
/* ==========================================================================
 * SFC_SR register (0x068)
 * ========================================================================== */
#define SFC_SR_FIFONUM_SHIFT                   (16U)
#define SFC_SR_FIFONUM_MASK                    ((uint32_t)0x7FU << SFC_SR_FIFONUM_SHIFT)
#define SFC_SR_WORKING_SHIFT                   (7U)
#define SFC_SR_WORKING_MASK                    ((uint32_t)1U << SFC_SR_WORKING_SHIFT)
#define SFC_SR_BUSY_SHIFT                      (5U)
#define SFC_SR_BUSY_MASK                       ((uint32_t)0x3U << SFC_SR_BUSY_SHIFT)
#define SFC_SR_END_SHIFT                       (4U)
#define SFC_SR_END_MASK                        ((uint32_t)1U << SFC_SR_END_SHIFT)
#define SFC_SR_TRAN_REQ_SHIFT                  (3U)
#define SFC_SR_TRAN_REQ_MASK                   ((uint32_t)1U << SFC_SR_TRAN_REQ_SHIFT)
#define SFC_SR_RECE_REQ_SHIFT                  (2U)
#define SFC_SR_RECE_REQ_MASK                   ((uint32_t)1U << SFC_SR_RECE_REQ_SHIFT)
#define SFC_SR_OVER_SHIFT                      (1U)
#define SFC_SR_OVER_MASK                       ((uint32_t)1U << SFC_SR_OVER_SHIFT)
#define SFC_SR_UNDER_SHIFT                     (0U)
#define SFC_SR_UNDER_MASK                      ((uint32_t)1U << SFC_SR_UNDER_SHIFT)
#define SFC_SR_INT_MASK                        ((uint32_t)(SFC_SR_END_MASK | \
                                                           SFC_SR_TRAN_REQ_MASK | \
                                                           SFC_SR_RECE_REQ_MASK | \
                                                           SFC_SR_OVER_MASK | \
                                                           SFC_SR_UNDER_MASK))
/* ==========================================================================
 * SFC_SCR register (0x06C)
 * ========================================================================== */
#define SFC_SCR_CLR_END_SHIFT                  (4U)
#define SFC_SCR_CLR_END_MASK                   ((uint32_t)1U << SFC_SCR_CLR_END_SHIFT)
#define SFC_SCR_CLR_TREQ_SHIFT                 (3U)
#define SFC_SCR_CLR_TREQ_MASK                  ((uint32_t)1U << SFC_SCR_CLR_TREQ_SHIFT)
#define SFC_SCR_CLR_RREQ_SHIFT                 (2U)
#define SFC_SCR_CLR_RREQ_MASK                  ((uint32_t)1U << SFC_SCR_CLR_RREQ_SHIFT)
#define SFC_SCR_CLR_OVER_SHIFT                 (1U)
#define SFC_SCR_CLR_OVER_MASK                  ((uint32_t)1U << SFC_SCR_CLR_OVER_SHIFT)
#define SFC_SCR_CLR_UNDR_SHIFT                 (0U)
#define SFC_SCR_CLR_UNDR_MASK                  ((uint32_t)1U << SFC_SCR_CLR_UNDR_SHIFT)
#define SFC_SCR_CLR_ALL                        ((uint32_t)(SFC_SCR_CLR_END_MASK | \
                                                           SFC_SCR_CLR_TREQ_MASK | \
                                                           SFC_SCR_CLR_RREQ_MASK | \
                                                           SFC_SCR_CLR_OVER_MASK | \
                                                           SFC_SCR_CLR_UNDR_MASK))
/* ==========================================================================
 * SFC_INTC register (0x070)
 * ========================================================================== */
#define SFC_INTC_MASK_END_SHIFT                (4U)
#define SFC_INTC_MASK_END_MASK                 ((uint32_t)1U << SFC_INTC_MASK_END_SHIFT)
#define SFC_INTC_MASK_TREQ_SHIFT               (3U)
#define SFC_INTC_MASK_TREQ_MASK                ((uint32_t)1U << SFC_INTC_MASK_TREQ_SHIFT)
#define SFC_INTC_MASK_RREQ_SHIFT               (2U)
#define SFC_INTC_MASK_RREQ_MASK                ((uint32_t)1U << SFC_INTC_MASK_RREQ_SHIFT)
#define SFC_INTC_MASK_OVER_SHIFT               (1U)
#define SFC_INTC_MASK_OVER_MASK                ((uint32_t)1U << SFC_INTC_MASK_OVER_SHIFT)
#define SFC_INTC_MASK_UNDR_SHIFT               (0U)
#define SFC_INTC_MASK_UNDR_MASK                ((uint32_t)1U << SFC_INTC_MASK_UNDR_SHIFT)
#define SFC_INTC_MASK_ALL                      ((uint32_t)(SFC_INTC_MASK_END_MASK | \
                                                           SFC_INTC_MASK_TREQ_MASK | \
                                                           SFC_INTC_MASK_RREQ_MASK | \
                                                           SFC_INTC_MASK_OVER_MASK | \
                                                           SFC_INTC_MASK_UNDR_MASK))
/* ==========================================================================
 * SFC_FSM register (0x074)
 * ========================================================================== */
#define SFC_FSM_AHB_SHIFT                      (16U)
#define SFC_FSM_AHB_MASK                       ((uint32_t)0xFU << SFC_FSM_AHB_SHIFT)
#define SFC_FSM_SPI_SHIFT                      (8U)
#define SFC_FSM_SPI_MASK                       ((uint32_t)0xFFU << SFC_FSM_SPI_SHIFT)
#define SFC_FSM_DMAC_SHIFT                     (4U)
#define SFC_FSM_DMAC_MASK                      ((uint32_t)0xFU << SFC_FSM_DMAC_SHIFT)
#define SFC_FSM_RMC_SHIFT                      (0U)
#define SFC_FSM_RMC_MASK                       ((uint32_t)0x7U << SFC_FSM_RMC_SHIFT)
/* ==========================================================================
 * SFC_CGE register (0x078)
 * ========================================================================== */
#define SFC_CGE_FLOW_EN_SHIFT                  (5U)
#define SFC_CGE_FLOW_EN_MASK                   ((uint32_t)1U << SFC_CGE_FLOW_EN_SHIFT)
#define SFC_CGE_DMA_EN_SHIFT                   (3U)
#define SFC_CGE_DMA_EN_MASK                    ((uint32_t)1U << SFC_CGE_DMA_EN_SHIFT)
#define SFC_CGE_RMC_EN_SHIFT                   (2U)
#define SFC_CGE_RMC_EN_MASK                    ((uint32_t)1U << SFC_CGE_RMC_EN_SHIFT)
#define SFC_CGE_SPI_EN_SHIFT                   (1U)
#define SFC_CGE_SPI_EN_MASK                    ((uint32_t)1U << SFC_CGE_SPI_EN_SHIFT)
#define SFC_CGE_REG_EN_SHIFT                   (0U)
#define SFC_CGE_REG_EN_MASK                    ((uint32_t)1U << SFC_CGE_REG_EN_SHIFT)
#define SFC_CGE_EN_ALL                         ((uint32_t)(SFC_CGE_FLOW_EN_MASK | \
                                                           SFC_CGE_DMA_EN_MASK | \
                                                           SFC_CGE_RMC_EN_MASK | \
                                                           SFC_CGE_SPI_EN_MASK | \
                                                           SFC_CGE_REG_EN_MASK))
/* ==========================================================================
 * SFC_CMD_IDX register (0x07C)
 * ========================================================================== */
#define SFC_CMD_IDX_CDT_DATA_EN_SHIFT          (31U)
#define SFC_CMD_IDX_CDT_DATA_EN_MASK           ((uint32_t)1U << SFC_CMD_IDX_CDT_DATA_EN_SHIFT)
#define SFC_CMD_IDX_CDT_DIR_SHIFT              (30U)
#define SFC_CMD_IDX_CDT_DIR_MASK               ((uint32_t)1U << SFC_CMD_IDX_CDT_DIR_SHIFT)
#define SFC_CMD_IDX_CMD_IDX_SHIFT              (0U)
#define SFC_CMD_IDX_CMD_IDX_MASK               ((uint32_t)0x3FU << SFC_CMD_IDX_CMD_IDX_SHIFT)
/* ==========================================================================
 * SFC_GLB1 register (0x094)
 * ========================================================================== */
#define SFC_GLB1_RESET_SHIFT                   (15U)
#define SFC_GLB1_RESET_MASK                    ((uint32_t)0x3FU << SFC_GLB1_RESET_SHIFT)
#define SFC_GLB1_TRAN_DIR_SEL_SHIFT            (13U)
#define SFC_GLB1_TRAN_DIR_SEL_MASK             ((uint32_t)0x3U << SFC_GLB1_TRAN_DIR_SEL_SHIFT)
#define SFC_GLB1_MODE_BIT_SHIFT                (5U)
#define SFC_GLB1_MODE_BIT_MASK                 ((uint32_t)0xFFU << SFC_GLB1_MODE_BIT_SHIFT)
#define SFC_GLB1_XIP_EN_SHIFT                  (4U)
#define SFC_GLB1_XIP_EN_MASK                   ((uint32_t)1U << SFC_GLB1_XIP_EN_SHIFT)
#define SFC_GLB1_DQS_EN_SHIFT                  (2U)
#define SFC_GLB1_DQS_EN_MASK                   ((uint32_t)1U << SFC_GLB1_DQS_EN_SHIFT)
#define SFC_GLB1_CHIP_SEL_SHIFT                (0U)
#define SFC_GLB1_CHIP_SEL_MASK                 ((uint32_t)0x3U << SFC_GLB1_CHIP_SEL_SHIFT)
/* ==========================================================================
 * SFC_TRAN_CFG1[n] registers (0x09C-0x0B0)
 * ========================================================================== */
#define SFC_TRAN_CFG1_DATA_ENDIAN_SHIFT        (18U)
#define SFC_TRAN_CFG1_DATA_ENDIAN_MASK         ((uint32_t)1U << SFC_TRAN_CFG1_DATA_ENDIAN_SHIFT)
#define SFC_TRAN_CFG1_WORD_UNIT_SHIFT          (16U)
#define SFC_TRAN_CFG1_WORD_UNIT_MASK           ((uint32_t)0x3U << SFC_TRAN_CFG1_WORD_UNIT_SHIFT)
#define SFC_TRAN_CFG1_TRAN_MD_SHIFT            (4U)
#define SFC_TRAN_CFG1_TRAN_MD_MASK             ((uint32_t)0xFU << SFC_TRAN_CFG1_TRAN_MD_SHIFT)

/* ==========================================================================
 * SFC_CDT entry words (0x800-0xBFF)
 * ========================================================================== */
#define SFC_CDT_ENTRY_COUNT                     (64U)
#define SFC_CDT_WORDS_PER_ENTRY                 (4U)
#define SFC_CDT_WORD0_LINK_SHIFT                (31U)
#define SFC_CDT_WORD0_LINK_MASK                 ((uint32_t)1U << SFC_CDT_WORD0_LINK_SHIFT)
#define SFC_CDT_WORD0_ENDIAN_SHIFT              (18U)
#define SFC_CDT_WORD0_ENDIAN_MASK               ((uint32_t)1U << SFC_CDT_WORD0_ENDIAN_SHIFT)
#define SFC_CDT_WORD0_WORD_UNIT_SHIFT           (16U)
#define SFC_CDT_WORD0_WORD_UNIT_MASK            ((uint32_t)0x3U << SFC_CDT_WORD0_WORD_UNIT_SHIFT)
#define SFC_CDT_WORD0_TRAN_MODE_SHIFT           (4U)
#define SFC_CDT_WORD0_TRAN_MODE_MASK            ((uint32_t)0xFU << SFC_CDT_WORD0_TRAN_MODE_SHIFT)
#define SFC_CDT_WORD0_ADDR_KIND_SHIFT           (0U)
#define SFC_CDT_WORD0_ADDR_KIND_MASK            ((uint32_t)0x3U << SFC_CDT_WORD0_ADDR_KIND_SHIFT)
#define SFC_CDT_WORD1_CLK_MODE_SHIFT            (29U)
#define SFC_CDT_WORD1_CLK_MODE_MASK             ((uint32_t)0x7U << SFC_CDT_WORD1_CLK_MODE_SHIFT)
#define SFC_CDT_WORD1_ADDR_WIDTH_SHIFT          (26U)
#define SFC_CDT_WORD1_ADDR_WIDTH_MASK           ((uint32_t)0x7U << SFC_CDT_WORD1_ADDR_WIDTH_SHIFT)
#define SFC_CDT_WORD1_POLL_EN_SHIFT             (25U)
#define SFC_CDT_WORD1_POLL_EN_MASK              ((uint32_t)1U << SFC_CDT_WORD1_POLL_EN_SHIFT)
#define SFC_CDT_WORD1_CMD_EN_SHIFT              (24U)
#define SFC_CDT_WORD1_CMD_EN_MASK               ((uint32_t)1U << SFC_CDT_WORD1_CMD_EN_SHIFT)
#define SFC_CDT_WORD1_PHASE_FORMAT_SHIFT        (23U)
#define SFC_CDT_WORD1_PHASE_FORMAT_MASK         ((uint32_t)1U << SFC_CDT_WORD1_PHASE_FORMAT_SHIFT)
#define SFC_CDT_WORD1_DMY_BITS_SHIFT            (17U)
#define SFC_CDT_WORD1_DMY_BITS_MASK             ((uint32_t)0x3FU << SFC_CDT_WORD1_DMY_BITS_SHIFT)
#define SFC_CDT_WORD1_DATA_EN_SHIFT             (16U)
#define SFC_CDT_WORD1_DATA_EN_MASK              ((uint32_t)1U << SFC_CDT_WORD1_DATA_EN_SHIFT)
#define SFC_CDT_WORD1_CMD_SHIFT                 (0U)
#define SFC_CDT_WORD1_CMD_MASK                  ((uint32_t)0xFFFFU << SFC_CDT_WORD1_CMD_SHIFT)

#ifdef __cplusplus
}
#endif

#endif /* G32S10_SFC_REGS_H */
