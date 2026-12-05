/**
 * @file isp_wdma_regs.h
 * @brief G32S10 GPL_WDMA base addresses, register layout, and helpers.
 */
#ifndef G32S10_ISP_WDMA_REGS_H
#define G32S10_ISP_WDMA_REGS_H

#include "base.h"
#include "im_reg.h"
#include "im_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief GPL_WDMA register base offset inside VIC. */
#define ISP_WDMA_BASE_OFFSET 0x9000U

/** @brief GPL_WDMA address FIFO depth in entries. */
#define ISP_WDMA_ADDRESS_FIFO_DEPTH 4U

/**
 * @brief G32S10 GPL_WDMA register layout.
 * @note GPL_WDMA writes selected ISP/VIC pipeline data to DDR. Software
 *       selects the dump source, data type, data order, start addresses, and
 *       line stride. Buffer allocation and frame queue ownership are handled
 *       above the LL layer.
 */
struct isp_wdma_regs {
    __I uint32_t soft_version;  /**< 0x9000 Software version identifier. */
    __I uint32_t hard_version;  /**< 0x9004 Hardware version identifier. */
    uint32_t reserved_0[15];    /**< 0x9008-0x9040 Reserved. */
    __IO uint32_t soft_reset;   /**< 0x9044 Software reset request. */
    uint32_t reserved_1[3];     /**< 0x9048-0x9050 Reserved. */
    __IO uint32_t mux_sel;      /**< 0x9054 Dump source, data type, and data order. */
    __IO uint32_t start_addr;   /**< 0x9058 Y or single-plane data start address. */
    __IO uint32_t c_start_addr; /**< 0x905C UV data start address. */
    __IO uint32_t stride;       /**< 0x9060 Y/single-plane and UV line stride. */
    uint32_t reserved_2[1];     /**< 0x9064 Reserved. */
    __I uint32_t done_addr;     /**< 0x9068 Y or single-plane transfer done address. */
    __I uint32_t c_done_addr;   /**< 0x906C UV transfer done address. */
    __I uint32_t dump_en;       /**< 0x9070 Runtime dump enable/status. */
    uint32_t reserved_3[4];     /**< 0x9074-0x9080 Reserved. */
    __IO uint32_t ext_prio;     /**< 0x9084 DMA external priority. */
    uint32_t reserved_4[14];    /**< 0x9088-0x90BC Reserved. */
    __I uint32_t dbg_00_00;     /**< 0x90C0 Y start-address FIFO debug. */
    __I uint32_t dbg_01_01;     /**< 0x90C4 C start-address FIFO debug. */
    __I uint32_t dbg_02_02;     /**< 0x90C8 Y end-address FIFO debug. */
    __I uint32_t dbg_03_03;     /**< 0x90CC C end-address FIFO debug. */
};

/** @brief GPL_WDMA register block type. */
typedef struct isp_wdma_regs isp_wdma_regs_t;

/**
 * @brief SOFT_RESET (0x9044) software reset mask.
 * @note SOFT_RESET value 1 stops and resets GPL_WDMA after the bus becomes
 *       idle. Clear the bit after the reset delay if software wants the
 *       register to read back 0.
 */
#define LL_ISP_WDMA_SOFT_RESET_SHIFT        0U
#define LL_ISP_WDMA_SOFT_RESET_MASK         ((uint32_t)(1UL << LL_ISP_WDMA_SOFT_RESET_SHIFT))

/**
 * @brief MUX_SEL (0x9054) dump source, data type, and data order masks.
 * @note MUX_SEL selects the pipeline position that feeds GPL_WDMA.
 * @note DUMP_DATA_TYPE selects the packing type. Defined values include 0 for
 *       RAW8/Y, 1 for RAW10/RAW12/RAW16/UV, 2 for RAW32/RGB888, 4 for
 *       dual-channel YUV420, 5 for dual-channel DOL_RAW16, and 6 for
 *       dual-channel YUV422.
 * @note DUMP_DATA_ORDER selects the UV or RGB byte order for data types that
 *       support reordering.
 */
#define LL_ISP_WDMA_MUX_SEL_SHIFT          0U
#define LL_ISP_WDMA_MUX_SEL_MASK           ((uint32_t)(0xFFUL << LL_ISP_WDMA_MUX_SEL_SHIFT))
#define LL_ISP_WDMA_DUMP_DATA_TYPE_SHIFT   16U
#define LL_ISP_WDMA_DUMP_DATA_TYPE_MASK    ((uint32_t)(0x7UL << LL_ISP_WDMA_DUMP_DATA_TYPE_SHIFT))
#define LL_ISP_WDMA_DUMP_DATA_ORDER_SHIFT  24U
#define LL_ISP_WDMA_DUMP_DATA_ORDER_MASK   ((uint32_t)(0x7UL << LL_ISP_WDMA_DUMP_DATA_ORDER_SHIFT))

/**
 * @brief START_ADDR (0x9058) Y or single-plane start address masks.
 * @note Address bits 28:3 are stored; high bits and low 3 bits are masked by
 *       hardware, so addresses must be 8-byte aligned and within the supported
 *       physical-address window.
 */
#define LL_ISP_WDMA_START_ADDR_SHIFT       3U
#define LL_ISP_WDMA_START_ADDR_MASK        ((uint32_t)(0x3FFFFFFUL << LL_ISP_WDMA_START_ADDR_SHIFT))

/**
 * @brief C_START_ADDR (0x905C) UV start address masks.
 * @note Address bits 28:3 are stored; high bits and low 3 bits are masked by
 *       hardware, so addresses must be 8-byte aligned and within the supported
 *       physical-address window.
 */
#define LL_ISP_WDMA_C_START_ADDR_SHIFT     3U
#define LL_ISP_WDMA_C_START_ADDR_MASK      ((uint32_t)(0x3FFFFFFUL << LL_ISP_WDMA_C_START_ADDR_SHIFT))

/**
 * @brief STRIDE (0x9060) line stride masks.
 * @note STRIDE stores Y/single-plane stride in bits 15:3. C_STRIDE stores UV
 *       stride in bits 31:19. Both fields ignore low 3 bits, so software
 *       programs stride_bytes >> 3.
 */
#define LL_ISP_WDMA_STRIDE_SHIFT           3U
#define LL_ISP_WDMA_STRIDE_MASK            ((uint32_t)(0x1FFFUL << LL_ISP_WDMA_STRIDE_SHIFT))
#define LL_ISP_WDMA_C_STRIDE_SHIFT         19U
#define LL_ISP_WDMA_C_STRIDE_MASK          ((uint32_t)(0x1FFFUL << LL_ISP_WDMA_C_STRIDE_SHIFT))

/**
 * @brief DONE_ADDR (0x9068) Y or single-plane transfer done address masks.
 * @note This read-only register reports the completed Y/single-plane transfer
 *       address. Software can compare it with START_ADDR to confirm which
 *       buffer completed.
 */
#define LL_ISP_WDMA_DONE_ADDR_SHIFT        0U
#define LL_ISP_WDMA_DONE_ADDR_MASK         ((uint32_t)(0xFFFFFFFFUL << LL_ISP_WDMA_DONE_ADDR_SHIFT))

/**
 * @brief C_DONE_ADDR (0x906C) UV transfer done address masks.
 * @note This read-only register reports the completed UV transfer address.
 *       Software can compare it with C_START_ADDR to confirm which buffer
 *       completed in dual-channel modes.
 */
#define LL_ISP_WDMA_C_DONE_ADDR_SHIFT      0U
#define LL_ISP_WDMA_C_DONE_ADDR_MASK       ((uint32_t)(0xFFFFFFFFUL << LL_ISP_WDMA_C_DONE_ADDR_SHIFT))

/**
 * @brief DUMP_EN (0x9070) runtime dump status mask.
 * @note DUMP_EN is controlled by the internal address FIFO. bit0 reads 1 when
 *       GPL_WDMA has started work.
 */
#define LL_ISP_WDMA_DUMP_EN_SHIFT          0U
#define LL_ISP_WDMA_DUMP_EN_MASK           ((uint32_t)(1UL << LL_ISP_WDMA_DUMP_EN_SHIFT))

/**
 * @brief EXT_PRIO (0x9084) DMA external priority masks.
 * @note Y_PRIO_LVL and C_PRIO_LVL select Y/single-plane and UV write priority
 *       levels.
 * @note Y_PRIO_LIMIT and C_PRIO_LIMIT select Y/single-plane and UV write
 *       priority limits.
 */
#define LL_ISP_WDMA_Y_PRIO_LVL_SHIFT       0U
#define LL_ISP_WDMA_Y_PRIO_LVL_MASK        ((uint32_t)(0x3UL << LL_ISP_WDMA_Y_PRIO_LVL_SHIFT))
#define LL_ISP_WDMA_Y_PRIO_LIMIT_SHIFT     4U
#define LL_ISP_WDMA_Y_PRIO_LIMIT_MASK      ((uint32_t)(0x1FFUL << LL_ISP_WDMA_Y_PRIO_LIMIT_SHIFT))
#define LL_ISP_WDMA_C_PRIO_LVL_SHIFT       16U
#define LL_ISP_WDMA_C_PRIO_LVL_MASK        ((uint32_t)(0x3UL << LL_ISP_WDMA_C_PRIO_LVL_SHIFT))
#define LL_ISP_WDMA_C_PRIO_LIMIT_SHIFT     20U
#define LL_ISP_WDMA_C_PRIO_LIMIT_MASK      ((uint32_t)(0x1FFUL << LL_ISP_WDMA_C_PRIO_LIMIT_SHIFT))

/**
 * @brief DBG_00_00~DBG_03_03 (0x90C0-0x90CC) address FIFO debug masks.
 * @note Report the Y start / C start / Y end / C end address FIFO state. The
 *       fields are 3 bits wide but the FIFO depth is 4, hence data_num +
 *       free_num == 4, full == (free_num == 0), empty == (data_num == 0).
 * @note Per the GPL_WDMA specification, read DBG_00_00/DBG_01_01 before every
 *       START_ADDR/C_START_ADDR write: writing a full FIFO overwrites entries.
 */
#define LL_ISP_WDMA_ADDR_EMPTY_W_SHIFT     0U
#define LL_ISP_WDMA_ADDR_EMPTY_W_MASK      ((uint32_t)(1UL << LL_ISP_WDMA_ADDR_EMPTY_W_SHIFT))
#define LL_ISP_WDMA_ADDR_FULL_W_SHIFT      4U
#define LL_ISP_WDMA_ADDR_FULL_W_MASK       ((uint32_t)(1UL << LL_ISP_WDMA_ADDR_FULL_W_SHIFT))
#define LL_ISP_WDMA_ADDR_DATA_NUM_W_SHIFT  8U
#define LL_ISP_WDMA_ADDR_DATA_NUM_W_MASK   ((uint32_t)(0x7UL << LL_ISP_WDMA_ADDR_DATA_NUM_W_SHIFT))
#define LL_ISP_WDMA_ADDR_FREE_NUM_W_SHIFT  12U
#define LL_ISP_WDMA_ADDR_FREE_NUM_W_MASK   ((uint32_t)(0x7UL << LL_ISP_WDMA_ADDR_FREE_NUM_W_SHIFT))

#ifdef __cplusplus
}
#endif

#endif /* G32S10_ISP_WDMA_REGS_H */
