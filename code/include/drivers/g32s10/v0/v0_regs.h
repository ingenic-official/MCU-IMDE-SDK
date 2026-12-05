/**
 * @file v0_regs.h
 * @brief G32S10 V0 register layouts, bitfield macros, and instance macros.
 */
#ifndef G32S10_V0_REGS_H
#define G32S10_V0_REGS_H

#include <stddef.h>

#include "base.h"
#include "clint.h"
#include "im_reg.h"
#include "im_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Number of V0 PMA entries exposed through the CCU register block. */
#define V0_PMA_ENTRY_COUNT  8U

/**
 * @brief G32S10 V0 CCU register layout.
 *
 * PMA fields are read-only from the V0 core view. This layout is used by the
 * V1/host boot controller, where PMA address/config fields are writable.
 */
struct v0_regs {
    __IO uint32_t ccsr;                         /**< 0x000 Core control/status register. */
    __IO uint32_t crer;                         /**< 0x004 Core reset entry register. */
    __IO uint32_t from_host;                    /**< 0x008 Host-to-V0 mailbox register. */
    __IO uint32_t to_host;                      /**< 0x00C V0-to-host mailbox register. */
    uint32_t reserved_0[8];                     /**< 0x010-0x02C Reserved. */
    __IO uint32_t sip;                          /**< 0x030 Software interrupt pending register. */
    uint32_t reserved_1[3];                     /**< 0x034-0x03C Reserved. */
    __IO uint32_t pma_addr[V0_PMA_ENTRY_COUNT]; /**< 0x040-0x05C PMA address registers. */
    __IO uint32_t pma_cfg[V0_PMA_ENTRY_COUNT];  /**< 0x060-0x07C PMA config registers. */
    uint32_t reserved_2[28];                    /**< 0x080-0x0EC Reserved. */
    __IO uint32_t csrr;                         /**< 0x0F0 Core software reset register. */
};

/** @brief V0 CCU register block type. */
typedef struct v0_regs v0_regs_t;

/** @name V0 CCU instances
 *  @{
 */
#define V0_CCU  ((v0_regs_t *)(uintptr_t)V0_CCU_IOBASE)
/** @} */

/* ==========================================================================
 * CCSR register (0x000)
 * ========================================================================== */
#define V0_CCSR_L1C_IDLE_SHIFT    6U
#define V0_CCSR_L1C_IDLE_MASK     ((uint32_t)(1UL << V0_CCSR_L1C_IDLE_SHIFT))
#define V0_CCSR_TIMER_EN_SHIFT    5U
#define V0_CCSR_TIMER_EN_MASK     ((uint32_t)(1UL << V0_CCSR_TIMER_EN_SHIFT))
#define V0_CCSR_RESET_SHIFT       4U
#define V0_CCSR_RESET_MASK        ((uint32_t)(1UL << V0_CCSR_RESET_SHIFT))
#define V0_CCSR_SLEEP_SHIFT       3U
#define V0_CCSR_SLEEP_MASK        ((uint32_t)(1UL << V0_CCSR_SLEEP_SHIFT))
#define V0_CCSR_BUS_IDLE_SHIFT    2U
#define V0_CCSR_BUS_IDLE_MASK     ((uint32_t)(1UL << V0_CCSR_BUS_IDLE_SHIFT))
#define V0_CCSR_BUS_MASK_SHIFT    1U
#define V0_CCSR_BUS_MASK_MASK     ((uint32_t)(1UL << V0_CCSR_BUS_MASK_SHIFT))
#define V0_CCSR_IE_SHIFT          0U
#define V0_CCSR_IE_MASK           ((uint32_t)(1UL << V0_CCSR_IE_SHIFT))

/* ==========================================================================
 * SIP register (0x030)
 * ========================================================================== */
#define V0_SIP_PENDING_SHIFT  0U
#define V0_SIP_PENDING_MASK   ((uint32_t)(1UL << V0_SIP_PENDING_SHIFT))

/* ==========================================================================
 * PMA_CFG register array (0x060-0x07C)
 * ========================================================================== */
#define V0_PMA_CFG_C_SHIFT  5U
#define V0_PMA_CFG_C_MASK   ((uint32_t)(1UL << V0_PMA_CFG_C_SHIFT))
#define V0_PMA_CFG_A_SHIFT  3U
#define V0_PMA_CFG_A_MASK   ((uint32_t)(0x3UL << V0_PMA_CFG_A_SHIFT))
#define V0_PMA_CFG_W_SHIFT  2U
#define V0_PMA_CFG_W_MASK   ((uint32_t)(1UL << V0_PMA_CFG_W_SHIFT))
#define V0_PMA_CFG_R_SHIFT  1U
#define V0_PMA_CFG_R_MASK   ((uint32_t)(1UL << V0_PMA_CFG_R_SHIFT))
#define V0_PMA_CFG_X_SHIFT  0U
#define V0_PMA_CFG_X_MASK   ((uint32_t)(1UL << V0_PMA_CFG_X_SHIFT))

/* ==========================================================================
 * CSRR register (0x0F0)
 * ========================================================================== */
#define V0_CSRR_RSTS_SHIFT  31U
#define V0_CSRR_RSTS_MASK   ((uint32_t)(1UL << V0_CSRR_RSTS_SHIFT))

/**
 * @brief G32S10 V0 CLINT machine timer compare register layout.
 */
struct v0_clint_mtimecmp_regs {
    __IO uint32_t low;  /**< 0x4000 + n * 0x8 Machine timer compare low word. */
    __IO uint32_t high; /**< 0x4004 + n * 0x8 Machine timer compare high word. */
};

/** @brief V0 CLINT machine timer compare register block type. */
typedef struct v0_clint_mtimecmp_regs v0_clint_mtimecmp_regs_t;

/**
 * @brief G32S10 V0 CLINT register layout.
 */
struct v0_clint_regs {
    __IO uint32_t msip;                   /**< 0x0000 Machine software interrupt pending. */
    uint32_t reserved_0[4095];            /**< 0x0004-0x3FFC Reserved. */
    v0_clint_mtimecmp_regs_t mtimecmp[1]; /**< 0x4000-0x4004 Machine timer compare. */
    uint32_t reserved_1[8188];            /**< 0x4008-0xBFF4 Reserved. */
    __IO uint32_t mtime_low;              /**< 0xBFF8 Machine timer low word. */
    __IO uint32_t mtime_high;             /**< 0xBFFC Machine timer high word. */
};

/** @brief V0 CLINT register block type. */
typedef struct v0_clint_regs v0_clint_regs_t;

/** @name V0 CLINT instances
 *  @{
 */
#define V0_CLINT  ((v0_clint_regs_t *)(uintptr_t)CLINT_BASE)
/** @} */

#ifdef __cplusplus
}
#endif

#endif /* G32S10_V0_REGS_H */
