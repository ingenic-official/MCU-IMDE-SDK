/**
 * @file v1_plic_regs.h
 * @brief G32S10 PLIC (Platform Level Interrupt Controller) base addresses,
 *        interrupt sources, register layout, and helpers.
 */
#ifndef G32S10_V1_PLIC_REGS_H
#define G32S10_V1_PLIC_REGS_H

#include "base.h"
#include "im_types.h"
#include "im_reg.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief G32S10 PLIC register layout.
 */
struct plic_regs {
    __I  uint32_t config;                     /**< 0x0000 PLIC configuration register. */
    __IO uint32_t priority[63];               /**< 0x0004-0x0FC PLIC interrupt priority register. */
    uint32_t reserved_0[960];                 /**< 0x0100-0x0FFC Reserved. */
    __I  uint32_t interrupt_pending[2];       /**< 0x1000-0x1004 PLIC interrupt pending register. */
    uint32_t reserved_1[1022];                /**< 0x1008-0x1FFC Reserved. */
    __IO uint32_t interrupt_enable_0[2];      /**< 0x2000-0x2004 PLIC interrupt enable register of source for target 0. */
    uint32_t reserved_2[30];                  /**< 0x2008-0x207C Reserved. */
    __IO uint32_t interrupt_enable_1[2];      /**< 0x2080 PLIC interrupt enable register of source for target 1. */
    uint32_t reserved_3[522206];              /**< 0x002088-0x1FFFFC Reserved. */
    __IO uint32_t threshold_0;                /**< 0x200000 PLIC threshold register of target 0. */
    __IO uint32_t claim_0;                    /**< 0x200004 PLIC interrupt claim register of target 0. */
    uint32_t reserved_4[1022];                /**< 0x200008-0x200FFC Reserved. */
    __IO uint32_t threshold_1;                /**< 0x201000 PLIC threshold register of target 1. */
    __IO uint32_t claim_1;                    /**< 0x201004 PLIC interrupt claim register of target 1. */
};

/**
 * @brief G32S10 PLIC register block type.
 */
typedef struct plic_regs plic_regs_t;

/** @name PLIC instances
 *  @{
 */
#define PLIC  ((plic_regs_t *)(uintptr_t)INTC1_IOBASE) /**< PLIC registers. */
/** @} */

/* ==========================================================================
 * CONFIG register (0x0000)
 * ========================================================================== */
#define PLIC_CONFIG_IRQ_COUNT_SHIFT      0U
#define PLIC_CONFIG_IRQ_COUNT_MASK       (0x3FFU << PLIC_CONFIG_IRQ_COUNT_SHIFT)
#define PLIC_CONFIG_PRIORITY_SHIFT       10U
#define PLIC_CONFIG_PRIORITY_MASK        (0xFU << PLIC_CONFIG_PRIORITY_SHIFT)

/* ==========================================================================
 * PRIORITY registers (0x0004-0x00FC)
 * ========================================================================== */
#define PLIC_PRIORITY_SHIFT              0U
#define PLIC_PRIORITY_MASK               (0x7U << PLIC_PRIORITY_SHIFT)

/* ==========================================================================
 * CLAIM registers (0x200004, 0x201004)
 * ========================================================================== */
#define PLIC_CLAIM_ID_SHIFT              0U
#define PLIC_CLAIM_ID_MASK               (0x3FFU << PLIC_CLAIM_ID_SHIFT)

/* ==========================================================================
 * Interrupt source bitmap helpers
 * ========================================================================== */
#define PLIC_IRQ_WORD_INDEX(source_id)   ((source_id) >> 5U)
#define PLIC_IRQ_BIT_INDEX(source_id)    ((source_id) & 31U)

#ifdef __cplusplus
}
#endif

#endif /* G32S10_V1_PLIC_REGS_H */
