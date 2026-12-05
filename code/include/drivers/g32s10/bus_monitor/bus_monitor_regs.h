/**
 * @file bus_monitor_regs.h
 * @brief G32S10 Bus Monitor base address, register layout, and bit helpers.
 */
#ifndef G32S10_BUS_MONITOR_REGS_H
#define G32S10_BUS_MONITOR_REGS_H

#include "base.h"
#include "im_reg.h"
#include "im_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief G32S10 Bus Monitor register layout.
 */
struct bus_monitor_regs {
    uint32_t reserved_0[64];             /**< 0x000-0x0FC Reserved. */
    __IO uint32_t ch_fun_ctrl;           /**< 0x100 Channel function control. */
    __IO uint32_t ch_int_ctrl;           /**< 0x104 Channel done interrupt control. */
    __I  uint32_t ch_int_state;          /**< 0x108 Channel done interrupt state. */
    uint32_t reserved_1[1];              /**< 0x10C Reserved. */
    __IO uint32_t ch_clk_thres[8];       /**< 0x110-0x12C Auto-stop thresholds. */
    uint32_t reserved_2[4];              /**< 0x130-0x13C Reserved. */
    __I  uint32_t val_clk_num[8];        /**< 0x140-0x15C Channel clock counters. */
    __I  uint32_t wval_hit_num[8];       /**< 0x160-0x17C Write hit counters. */
    __I  uint32_t rval_hit_num[8];       /**< 0x180-0x19C Read hit counters. */
    uint32_t reserved_3[4];              /**< 0x1A0-0x1AC Reserved. */
    __IO uint32_t dbg_trans_en;          /**< 0x1B0 Debug enable control. */
    uint32_t reserved_4[3];              /**< 0x1B4-0x1BC Reserved. */
    __I  uint32_t dbg_ddrc_ch[8];        /**< 0x1C0-0x1DC Channel debug status. */
    __I  uint32_t dbg_sort;              /**< 0x1E0 Hang order debug status. */
    uint32_t reserved_5[3];              /**< 0x1E4-0x1EC Reserved. */
    __I  uint32_t dbg_system_0;          /**< 0x1F0 System debug status 0. */
    __I  uint32_t dbg_system_1;          /**< 0x1F4 System debug status 1. */
    uint32_t reserved_6[2];              /**< 0x1F8-0x1FC Reserved. */
    __IO uint32_t dbg_thres[8];          /**< 0x200-0x21C Debug timeout thresholds. */
    __IO uint32_t dbg_addr_start[8];     /**< 0x220-0x23C Debug address starts. */
    __IO uint32_t dbg_addr_end[8];       /**< 0x240-0x25C Debug address ends. */
};

/** @brief Bus Monitor register block type. */
typedef struct bus_monitor_regs bus_monitor_regs_t;

/** @brief Number of monitor channels. */
#define BUS_MONITOR_CHANNEL_COUNT     8U
/** @brief Valid channel bitmask. */
#define BUS_MONITOR_CHANNEL_MASK_ALL  ((uint32_t)0xFFU)
/** @brief Bus Monitor register instance. */
#define BUS_MONITOR                   ((bus_monitor_regs_t *)(uintptr_t)BUS_MONITOR_IOBASE)

/** @name CH_FUN_CTRL(0x100) bit helpers
 *  @{ */
#define BUS_MONITOR_CH_FUN_EN_SHIFT    0U
#define BUS_MONITOR_CH_FUN_MODE_SHIFT  8U
#define BUS_MONITOR_CH_FUN_CLR_SHIFT   16U
#define BUS_MONITOR_CH_FUN_EN_MASK     (BUS_MONITOR_CHANNEL_MASK_ALL << BUS_MONITOR_CH_FUN_EN_SHIFT)
#define BUS_MONITOR_CH_FUN_MODE_MASK   (BUS_MONITOR_CHANNEL_MASK_ALL << BUS_MONITOR_CH_FUN_MODE_SHIFT)
#define BUS_MONITOR_CH_FUN_CLR_MASK    (BUS_MONITOR_CHANNEL_MASK_ALL << BUS_MONITOR_CH_FUN_CLR_SHIFT)
/** @} */

/** @name CH_INT_CTRL(0x104) bit helpers
 *  @{ */
#define BUS_MONITOR_CH_INT_EN_SHIFT    0U
#define BUS_MONITOR_CH_INT_CLR_SHIFT   8U
#define BUS_MONITOR_CH_INT_EN_MASK     (BUS_MONITOR_CHANNEL_MASK_ALL << BUS_MONITOR_CH_INT_EN_SHIFT)
#define BUS_MONITOR_CH_INT_CLR_MASK    (BUS_MONITOR_CHANNEL_MASK_ALL << BUS_MONITOR_CH_INT_CLR_SHIFT)
/** @} */

/** @brief DBG_TRANS_EN(0x1B0).DEBUG_EN bit. */
#define BUS_MONITOR_DBG_TRANS_EN_DEBUG_EN_MASK  ((uint32_t)0x1U)

/** @name DBG_DDRC_CHn(0x1C0 + n * 4) AXI debug status bits
 *  @{ */
#define BUS_MONITOR_AXI_DBG_WVALID_MASK          ((uint32_t)1U << 0U)
#define BUS_MONITOR_AXI_DBG_WREADY_MASK          ((uint32_t)1U << 1U)
#define BUS_MONITOR_AXI_DBG_RVALID_MASK          ((uint32_t)1U << 2U)
#define BUS_MONITOR_AXI_DBG_RREADY_MASK          ((uint32_t)1U << 3U)
#define BUS_MONITOR_AXI_DBG_BUSY_RD_MASK         ((uint32_t)1U << 4U)
#define BUS_MONITOR_AXI_DBG_BUSY_WR_MASK         ((uint32_t)1U << 5U)
#define BUS_MONITOR_AXI_DBG_EXCEED_4K_WR_MASK    ((uint32_t)1U << 6U)
#define BUS_MONITOR_AXI_DBG_EXCEED_4K_RD_MASK    ((uint32_t)1U << 7U)
#define BUS_MONITOR_AXI_DBG_EXCEED_RANGE_WR_MASK ((uint32_t)1U << 8U)
#define BUS_MONITOR_AXI_DBG_EXCEED_RANGE_RD_MASK ((uint32_t)1U << 9U)
#define BUS_MONITOR_AXI_DBG_MISMATCH_WR_MASK     ((uint32_t)1U << 10U)
#define BUS_MONITOR_AXI_DBG_MISMATCH_ID_SHIFT    11U
#define BUS_MONITOR_AXI_DBG_MISMATCH_ID_MASK     ((uint32_t)0xFFU << BUS_MONITOR_AXI_DBG_MISMATCH_ID_SHIFT)
#define BUS_MONITOR_AXI_DBG_TIMEOUT_WR_MASK      ((uint32_t)1U << 19U)
/** @} */

/** @name DBG_DDRC_CHn(0x1C0 + n * 4) AHB debug status bits
 *  @{ */
#define BUS_MONITOR_AHB_DBG_HTRANS_SHIFT         0U
#define BUS_MONITOR_AHB_DBG_HTRANS_MASK          ((uint32_t)0x3U << BUS_MONITOR_AHB_DBG_HTRANS_SHIFT)
#define BUS_MONITOR_AHB_DBG_HREADY_MASK          ((uint32_t)1U << 2U)
#define BUS_MONITOR_AHB_DBG_TRANS_BUSY_MASK      ((uint32_t)1U << 3U)
#define BUS_MONITOR_AHB_DBG_MISMATCH_FLAG_MASK   ((uint32_t)1U << 4U)
#define BUS_MONITOR_AHB_DBG_EXCEED_4K_MASK       ((uint32_t)1U << 5U)
#define BUS_MONITOR_AHB_DBG_EXCEED_RANGE_MASK    ((uint32_t)1U << 6U)
#define BUS_MONITOR_AHB_DBG_TIMEOUT_WR_MASK      ((uint32_t)1U << 7U)
/** @} */

#ifdef __cplusplus
}
#endif

#endif /* G32S10_BUS_MONITOR_REGS_H */
