/**
 * @file v0_plic_regs.h
 * @brief G32S10 PLIC (Platform Level Interrupt Controller) base addresses,
 *        interrupt sources, register layout, and helpers.
 */
#ifndef G32S10_V0_PLIC_REGS_H
#define G32S10_V0_PLIC_REGS_H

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
    __IO uint32_t priority[66];               /**< 0x0004-0x0108 PLIC interrupt priority register. */
    uint32_t reserved_0[957];                 /**< 0x010C-0x0FFC Reserved. */
    __I  uint32_t interrupt_pending[3];       /**< 0x1000-0x1008 PLIC interrupt pending register. */
    uint32_t reserved_1[1021];                /**< 0x100C-0x1FFC Reserved. */
    __IO uint32_t interrupt_enable[3];        /**< 0x2000-0x2008 PLIC interrupt enable register of source for target 0. */
    uint32_t reserved_2[1021];                /**< 0x200C-0x2FFC Reserved. */
    __IO uint32_t threshold;                  /**< 0x3000 PLIC threshold register of target 0. */
    __IO uint32_t claim;                      /**< 0x3004 PLIC interrupt claim register of target 0. */
    uint32_t reserved_3[1022];                /**< 0x3008-0x3FFC Reserved. */
    __IO uint32_t mask[3];                    /**< 0x4000-0x4008 PLIC interrupt mask register. */
};

/**
 * @brief G32S10 PLIC register block type.
 */
typedef struct plic_regs plic_regs_t;

/** @name PLIC instances
 *  @{
 */
#define PLIC  ((plic_regs_t *)(uintptr_t)INTC0_IOBASE) /**< PLIC registers. */
/** @} */

/* ==========================================================================
 * CONFIG register (0x0000)
 * ========================================================================== */
#define PLIC_CONFIG_IRQ_COUNT_SHIFT      0U
#define PLIC_CONFIG_IRQ_COUNT_MASK       (0xFFFU << PLIC_CONFIG_IRQ_COUNT_SHIFT)
#define PLIC_CONFIG_PRIORITY_SHIFT       12U
#define PLIC_CONFIG_PRIORITY_MASK        (0xFFFU << PLIC_CONFIG_PRIORITY_SHIFT)

/* ==========================================================================
 * PRIORITY registers (0x0004-0x0108)
 * ========================================================================== */
#define PLIC_PRIORITY_SHIFT              0U
#define PLIC_PRIORITY_MASK               (0x7U << PLIC_PRIORITY_SHIFT)

/* ==========================================================================
 * CLAIM register (0x3004)
 * ========================================================================== */
#define PLIC_CLAIM_ID_SHIFT              0U
#define PLIC_CLAIM_ID_MASK               (0x3FU << PLIC_CLAIM_ID_SHIFT)

/* ==========================================================================
 * Interrupt source bitmap helpers
 * ========================================================================== */
#define PLIC_IRQ_LAST_WORD_MASK          0x07U
#define PLIC_IRQ_WORD_INDEX(source_id)   ((source_id) >> 5U)
#define PLIC_IRQ_BIT_INDEX(source_id)    ((source_id) & 31U)

#ifdef __cplusplus
}
#endif

#endif /* G32S10_V0_PLIC_REGS_H */
