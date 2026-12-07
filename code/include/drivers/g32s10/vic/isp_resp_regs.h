/**
 * @file isp_resp_regs.h
 * @brief G32S10 ISP RESP base addresses, register layout, and helpers.
 */
#ifndef G32S10_ISP_RESP_REGS_H
#define G32S10_ISP_RESP_REGS_H

#include "base.h"
#include "im_reg.h"
#include "im_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief RESP register base offset */
#define ISP_RESP_BASE_OFFSET 0xA000U

/**
 * @brief One RESP interrupt group register layout.
 * @note The hardware exposes common, unusual, and backup groups at different
 *       base offsets. Each group has the same EN/CLR/STATE/MASK register
 *       order.
 */
struct isp_resp_group_regs {
    __IO uint32_t int_en;    /**< Group+0x00 Interrupt enable register. */
    __O uint32_t int_clr;    /**< Group+0x04 Interrupt clear register. */
    __I uint32_t int_state;  /**< Group+0x08 Interrupt status register. */
    __IO uint32_t int_mask;  /**< Group+0x0C Interrupt mask register. */
};

/** @brief RESP interrupt group register block type. */
typedef struct isp_resp_group_regs isp_resp_group_regs_t;

/**
 * @brief G32S10 ISP RESP register layout.
 * @note RESP collects ISP pipeline response interrupts and position counters.
 *       The common0, unusual0, and backup0 members correspond to the grouped
 *       interrupt blocks documented at 0x20, 0x60, and 0xA0.
 */
struct isp_resp_regs {
    __IO uint32_t int_ctrl;          /**< 0xA000 Interrupt read-clear/all-clear control. */
    uint32_t reserved_0[7];          /**< 0xA004-0xA01C Reserved. */
    isp_resp_group_regs_t common0;   /**< 0xA020-0xA02C Common interrupt group 0. */
    uint32_t reserved_1[12];         /**< 0xA030-0xA05C Reserved. */
    isp_resp_group_regs_t unusual0;  /**< 0xA060-0xA06C Unusual interrupt group 0. */
    uint32_t reserved_2[12];         /**< 0xA070-0xA09C Reserved. */
    isp_resp_group_regs_t backup0;   /**< 0xA0A0-0xA0AC Backup interrupt group 0. */
    uint32_t reserved_3[20];         /**< 0xA0B0-0xA0FC Reserved. */
    __I uint32_t bp_info;            /**< 0xA100 Read-only breakpoint/debug information register. */
    uint32_t reserved_4[63];         /**< 0xA104-0xA1FC Reserved. */
    __I uint32_t position_info[3];   /**< 0xA200-0xA208 Position counters. */
};

/** @brief ISP RESP register block type. */
typedef struct isp_resp_regs isp_resp_regs_t;

/**
 * @brief INT_CTRL (0xA000) interrupt read-clear and all-clear masks.
 * @note C0/U0/B0 read-clear bits select the corresponding interrupt-state
 *       clear mode: 1 for read-clear, 0 for write-clear. ALL_CLR clears all
 *       pending interrupt state when written as 1.
 */
#define ISP_RESP_CTRL_C0_RD_CLR_SHIFT       0U
#define ISP_RESP_CTRL_C0_RD_CLR_MASK        ((uint32_t)(0x1UL << ISP_RESP_CTRL_C0_RD_CLR_SHIFT))
#define ISP_RESP_CTRL_U0_RD_CLR_SHIFT       4U
#define ISP_RESP_CTRL_U0_RD_CLR_MASK        ((uint32_t)(0x1UL << ISP_RESP_CTRL_U0_RD_CLR_SHIFT))
#define ISP_RESP_CTRL_B0_RD_CLR_SHIFT       8U
#define ISP_RESP_CTRL_B0_RD_CLR_MASK        ((uint32_t)(0x1UL << ISP_RESP_CTRL_B0_RD_CLR_SHIFT))
#define ISP_RESP_CTRL_ALL_CLR_SHIFT         16U
#define ISP_RESP_CTRL_ALL_CLR_MASK          ((uint32_t)(0x1UL << ISP_RESP_CTRL_ALL_CLR_SHIFT))

/**
 * @brief POSITION_INFO (0xA200-0xA208) horizontal and vertical count masks.
 * @note Each position counter packs HCNT in bits 15:0 and VCNT in bits 31:16.
 */
#define ISP_RESP_POS_HCNT_SHIFT             0U
#define ISP_RESP_POS_HCNT_MASK              ((uint32_t)(0xFFFFUL << ISP_RESP_POS_HCNT_SHIFT))
#define ISP_RESP_POS_VCNT_SHIFT             16U
#define ISP_RESP_POS_VCNT_MASK              ((uint32_t)(0xFFFFUL << ISP_RESP_POS_VCNT_SHIFT))

/**
 * @brief COMMON0 (0xA020-0xA02C) interrupt state masks.
 * @note Normal completion/status interrupts reported by AE statistics,
 *       stop-reset, GPL WDMA, and IPC frame/channel output paths.
 */
#define ISP_RESP_C0_AE_STATIC_DONE_SHIFT    2U
#define ISP_RESP_C0_AE_STATIC_DONE_MASK     ((uint32_t)(0x1UL << ISP_RESP_C0_AE_STATIC_DONE_SHIFT))
#define ISP_RESP_C0_AE_HIST_DONE_SHIFT      3U
#define ISP_RESP_C0_AE_HIST_DONE_MASK       ((uint32_t)(0x1UL << ISP_RESP_C0_AE_HIST_DONE_SHIFT))
#define ISP_RESP_C0_STOP_SHIFT              16U
#define ISP_RESP_C0_STOP_MASK               ((uint32_t)(0x1UL << ISP_RESP_C0_STOP_SHIFT))
#define ISP_RESP_C0_GPL_WDMA_DONE_SHIFT     20U
#define ISP_RESP_C0_GPL_WDMA_DONE_MASK      ((uint32_t)(0x1UL << ISP_RESP_C0_GPL_WDMA_DONE_SHIFT))
#define ISP_RESP_C0_IPC_FRAME_START_SHIFT   26U
#define ISP_RESP_C0_IPC_FRAME_START_MASK    ((uint32_t)(0x1UL << ISP_RESP_C0_IPC_FRAME_START_SHIFT))
#define ISP_RESP_C0_IPC_FRAME_DONE_SHIFT    27U
#define ISP_RESP_C0_IPC_FRAME_DONE_MASK     ((uint32_t)(0x1UL << ISP_RESP_C0_IPC_FRAME_DONE_SHIFT))
#define ISP_RESP_C0_IPC_CH0_START_SHIFT     28U
#define ISP_RESP_C0_IPC_CH0_START_MASK      ((uint32_t)(0x1UL << ISP_RESP_C0_IPC_CH0_START_SHIFT))
#define ISP_RESP_C0_IPC_CH0_END_SHIFT       30U
#define ISP_RESP_C0_IPC_CH0_END_MASK        ((uint32_t)(0x1UL << ISP_RESP_C0_IPC_CH0_END_SHIFT))

/**
 * @brief UNUSUAL0 (0xA060-0xA06C) interrupt state masks.
 * @note Error/status interrupts for IPC frame-size or overflow faults and AE
 *       statistics DMA mismatch conditions.
 */
#define ISP_RESP_U0_IPC_SIZE_ERR_SHIFT      2U
#define ISP_RESP_U0_IPC_SIZE_ERR_MASK       ((uint32_t)(0x1UL << ISP_RESP_U0_IPC_SIZE_ERR_SHIFT))
#define ISP_RESP_U0_IPC_OVERFLOW_SHIFT      3U
#define ISP_RESP_U0_IPC_OVERFLOW_MASK       ((uint32_t)(0x1UL << ISP_RESP_U0_IPC_OVERFLOW_SHIFT))
#define ISP_RESP_U0_AE_ERR_SHIFT            6U
#define ISP_RESP_U0_AE_ERR_MASK             ((uint32_t)(0x1UL << ISP_RESP_U0_AE_ERR_SHIFT))
#define ISP_RESP_U0_AE_HIST_ERR_SHIFT       7U
#define ISP_RESP_U0_AE_HIST_ERR_MASK        ((uint32_t)(0x1UL << ISP_RESP_U0_AE_HIST_ERR_SHIFT))

/**
 * @brief BACKUP0 (0xA0A0-0xA0AC) interrupt state masks.
 * @note Frame-done interrupts for downstream module outputs tracked in the
 *       backup interrupt group.
 */
#define ISP_RESP_B0_DMSC_FRAME_DONE_SHIFT   9U
#define ISP_RESP_B0_DMSC_FRAME_DONE_MASK    ((uint32_t)(0x1UL << ISP_RESP_B0_DMSC_FRAME_DONE_SHIFT))
#define ISP_RESP_B0_AE_FRAME_DONE_SHIFT     23U
#define ISP_RESP_B0_AE_FRAME_DONE_MASK      ((uint32_t)(0x1UL << ISP_RESP_B0_AE_FRAME_DONE_SHIFT))

#ifdef __cplusplus
}
#endif

#endif /* G32S10_ISP_RESP_REGS_H */
