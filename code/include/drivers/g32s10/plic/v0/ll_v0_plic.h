/**
 * @file ll_v0_plic.h
 * @brief Inline low-level helpers for the G32S10 PLIC register block.
 */
#ifndef LL_V0_PLIC_H
#define LL_V0_PLIC_H

#include "v0_plic_regs.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Check whether a pointer refers to a supported PLIC instance.
 * @param plicx PLIC register block pointer.
 * @return true when @p plicx is the known PLIC instance, otherwise false.
 */
static inline bool ll_plic_is_instance(const plic_regs_t *plicx)
{
    return plicx == PLIC;
}

/**
 * @brief Get interrupt source count from PLIC_CONFIG.
 * @return Raw interrupt source count field. A value of 0 is invalid and must
 *         be checked before converting it to a maximum source ID.
 */
static inline uint32_t ll_plic_get_irq_count(const plic_regs_t *plicx)
{
    return (plicx->config & PLIC_CONFIG_IRQ_COUNT_MASK) >> PLIC_CONFIG_IRQ_COUNT_SHIFT;
}

/**
 * @brief Get interrupt priority count from PLIC_CONFIG.
 * @return Raw priority count field. A value of 0 is invalid and must be
 *         checked before converting it to a maximum priority level.
 */
static inline uint32_t ll_plic_get_priority_count(const plic_regs_t *plicx)
{
    return (plicx->config & PLIC_CONFIG_PRIORITY_MASK) >> PLIC_CONFIG_PRIORITY_SHIFT;
}

/**
 * @brief Get the priority of interrupt sources.
 * @param source_id Interrupt source number (1~66).
 * @note Source ID range is 1~66, and the priority register index is source_id - 1.
 * @return Priority level of the interrupt source (0~7).
 */
static inline uint32_t ll_plic_get_irq_priority(const plic_regs_t *plicx, const uint32_t source_id)
{
    return (plicx->priority[source_id - 1] & PLIC_PRIORITY_MASK) >> PLIC_PRIORITY_SHIFT;
}

/**
 * @brief Set the priority of interrupt sources.
 * @param source_id Interrupt source number (1~66).
 * @param priority Priority level to set (0~7).
 * @note Source ID range is 1~66, and the priority register index is source_id - 1.
 */
static inline void ll_plic_set_irq_priority(plic_regs_t *plicx, const uint32_t source_id, const uint32_t priority)
{
    plicx->priority[source_id - 1] = (priority << PLIC_PRIORITY_SHIFT) & PLIC_PRIORITY_MASK;
}

/**
 * @brief Get PLIC pending register for source 0~31 (IP0).
 * @note Read once to get snapshot of pending status.
 * @return 32-bit raw pending value for source 0~31.
 */
static inline uint32_t ll_plic_get_pending_ip0(const plic_regs_t *plicx)
{
    return plicx->interrupt_pending[0];
}

/**
 * @brief Get PLIC pending register for source 32~63 (IP1).
 * @note Read once to get snapshot of pending status.
 * @return 32-bit raw pending value for source 32~63.
 */
static inline uint32_t ll_plic_get_pending_ip1(const plic_regs_t *plicx)
{
    return plicx->interrupt_pending[1];
}

/**
 * @brief Get PLIC pending register for source 64~66 (IP2).
 * @note Only lower 3 bits are valid.
 * @return Raw pending value for source 64~66.
 */
static inline uint32_t ll_plic_get_pending_ip2(const plic_regs_t *plicx)
{
    return plicx->interrupt_pending[2] & PLIC_IRQ_LAST_WORD_MASK;
}

/**
 * @brief Get the pending bit of interrupt sources.
 * @param source_id Interrupt source number (1~66).
 * @return true if the interrupt source is pending, false if it is not pending.
 */
static inline bool ll_plic_is_irq_pending(const plic_regs_t *plicx, const uint32_t source_id)
{
    return (plicx->interrupt_pending[PLIC_IRQ_WORD_INDEX(source_id)] &
           (1U << PLIC_IRQ_BIT_INDEX(source_id))) != 0;
}

/**
 * @brief Get PLIC interrupt enable register for source 0~31 (IE0).
 * @return 32-bit raw enable value for source 0~31.
 */
static inline uint32_t ll_plic_get_enable_ie0(const plic_regs_t *plicx)
{
    return plicx->interrupt_enable[0];
}

/**
 * @brief Get PLIC interrupt enable register for source 32~63 (IE1).
 * @return 32-bit raw enable value for source 32~63.
 */
static inline uint32_t ll_plic_get_enable_ie1(const plic_regs_t *plicx)
{
    return plicx->interrupt_enable[1];
}

/**
 * @brief Get PLIC interrupt enable register for source 64~66 (IE2).
 * @note Only lower 3 bits are valid.
 * @return Raw enable value for source 64~66.
 */
static inline uint32_t ll_plic_get_enable_ie2(const plic_regs_t *plicx)
{
    return plicx->interrupt_enable[2] & PLIC_IRQ_LAST_WORD_MASK;
}

/**
 * @brief Check whether the specified interrupt source is enabled.
 * @param source_id Interrupt source number (1~66).
 * @return true if the interrupt source is enabled, false if it is disabled.
 */
static inline bool ll_plic_is_irq_enabled(const plic_regs_t *plicx, const uint32_t source_id)
{
    return (plicx->interrupt_enable[PLIC_IRQ_WORD_INDEX(source_id)] &
           (1U << PLIC_IRQ_BIT_INDEX(source_id))) != 0;
}

/**
 * @brief Enable the interrupt sources.
 * @param source_id Interrupt source number (1~66).
 */
static inline void ll_plic_enable_irq(plic_regs_t *plicx, const uint32_t source_id)
{
    plicx->interrupt_enable[PLIC_IRQ_WORD_INDEX(source_id)] |=
        1U << PLIC_IRQ_BIT_INDEX(source_id);
}

/**
 * @brief Disable the interrupt sources.
 * @note Disabled interrupt cannot be triggered, pending bit will be set.
 * @param source_id Interrupt source number (1~66).
 */
static inline void ll_plic_disable_irq(plic_regs_t *plicx, const uint32_t source_id)
{
    plicx->interrupt_enable[PLIC_IRQ_WORD_INDEX(source_id)] &=
        ~(1U << PLIC_IRQ_BIT_INDEX(source_id));
}

/**
 * @brief Disable all PLIC interrupts.
 */
static inline void ll_plic_disable_all_irq(plic_regs_t *plicx)
{
    plicx->interrupt_enable[0] = 0;
    plicx->interrupt_enable[1] = 0;
    plicx->interrupt_enable[2] = 0;
}

/**
 * @brief Set global PLIC interrupt priority threshold.
 * @param threshold Threshold value (0~7).
 */
static inline void ll_plic_set_threshold(plic_regs_t *plicx, const uint32_t threshold)
{
    plicx->threshold = (threshold << PLIC_PRIORITY_SHIFT) & PLIC_PRIORITY_MASK;
}

/**
 * @brief Get global PLIC interrupt priority threshold.
 * @return Threshold value (0~7).
 */
static inline uint32_t ll_plic_get_threshold(const plic_regs_t *plicx)
{
    return (plicx->threshold & PLIC_PRIORITY_MASK) >> PLIC_PRIORITY_SHIFT;
}

/**
 * @brief Get PLIC claimed interrupt ID.
 * @return 0 if no interrupt is claimed, or normal PLIC source number 1~63.
 * @note V0 ACC local sources 64~66 do not use claim/complete.
 */
static inline uint32_t ll_plic_get_claim_id(plic_regs_t *plicx)
{
    return (plicx->claim & PLIC_CLAIM_ID_MASK) >> PLIC_CLAIM_ID_SHIFT;
}

/**
 * @brief Notify PLIC interrupt processing complete.
 * @param source_id Normal PLIC source number 1~63.
 * @note Only normal PLIC sources use complete. V0 ACC local sources 64~66
 *       enter through the ACC vector path.
 */
static inline void ll_plic_complete(plic_regs_t *plicx, const uint32_t source_id)
{
    plicx->claim = (source_id << PLIC_CLAIM_ID_SHIFT) & PLIC_CLAIM_ID_MASK;
}

/**
 * @brief Get PLIC interrupt mask register for source 0~31 (IMR0).
 * @return 32-bit raw mask value for source 0~31.
 */
static inline uint32_t ll_plic_get_mask_imr0(const plic_regs_t *plicx)
{
    return plicx->mask[0];
}

/**
 * @brief Get PLIC interrupt mask register for source 32~63 (IMR1).
 * @return 32-bit raw mask value for source 32~63.
 */
static inline uint32_t ll_plic_get_mask_imr1(const plic_regs_t *plicx)
{
    return plicx->mask[1];
}

/**
 * @brief Get PLIC interrupt mask register for source 64~66 (IMR2).
 * @note Only lower 3 bits are valid.
 * @return Raw mask value for source 64~66.
 */
static inline uint32_t ll_plic_get_mask_imr2(const plic_regs_t *plicx)
{
    return plicx->mask[2] & PLIC_IRQ_LAST_WORD_MASK;
}

/**
 * @brief Check whether the specified interrupt source is masked.
 * @param source_id Interrupt source number (1~66).
 * @return true if the interrupt source is masked, false if it is unmasked.
 */
static inline bool ll_plic_is_irq_masked(const plic_regs_t *plicx, const uint32_t source_id)
{
    return (plicx->mask[PLIC_IRQ_WORD_INDEX(source_id)] &
           (1U << PLIC_IRQ_BIT_INDEX(source_id))) != 0;
}

/**
 * @brief Mask the interrupt sources.
 * @note Masked interrupt cannot be triggered, pending bit will NOT be set.
 * @param source_id Interrupt source number (1~66).
 */
static inline void ll_plic_mask_irq(plic_regs_t *plicx, const uint32_t source_id)
{
    plicx->mask[PLIC_IRQ_WORD_INDEX(source_id)] |= 1U << PLIC_IRQ_BIT_INDEX(source_id);
}

/**
 * @brief Unmask the interrupt sources.
 * @param source_id Interrupt source number (1~66).
 */
static inline void ll_plic_unmask_irq(plic_regs_t *plicx, const uint32_t source_id)
{
    plicx->mask[PLIC_IRQ_WORD_INDEX(source_id)] &= ~(1U << PLIC_IRQ_BIT_INDEX(source_id));
}

/**
 * @brief Mask all interrupt sources.
 * @note All interrupts cannot trigger pending bit.
 */
static inline void ll_plic_mask_all_irq(plic_regs_t *plicx)
{
    plicx->mask[0] = 0xFFFFFFFFU;
    plicx->mask[1] = 0xFFFFFFFFU;
    plicx->mask[2] = PLIC_IRQ_LAST_WORD_MASK;
}

/**
 * @brief Unmask all interrupt sources.
 */
static inline void ll_plic_unmask_all_irq(plic_regs_t *plicx)
{
    plicx->mask[0] = 0;
    plicx->mask[1] = 0;
    plicx->mask[2] = 0;
}

#ifdef __cplusplus
}
#endif

#endif /* LL_V0_PLIC_H */
