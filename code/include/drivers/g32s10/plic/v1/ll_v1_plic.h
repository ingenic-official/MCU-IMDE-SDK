/**
 * @file ll_v1_plic.h
 * @brief Inline low-level helpers for the G32S10 PLIC register block.
 */
#ifndef LL_V1_PLIC_H
#define LL_V1_PLIC_H

#include "v1_plic_regs.h"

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
 * @param source_id Interrupt source number (1~63).
 * @note Source ID range is 1~63, and the priority register index is
 *       source_id - 1.
 * @return Priority level of the interrupt source (0~7).
 */
static inline uint32_t ll_plic_get_irq_priority(const plic_regs_t *plicx, const uint32_t source_id)
{
    return (plicx->priority[source_id - 1] & PLIC_PRIORITY_MASK) >> PLIC_PRIORITY_SHIFT;
}

/**
 * @brief Set the priority of interrupt sources.
 * @param source_id Interrupt source number (1~63).
 * @param priority Priority level to set (0~7).
 * @note Source ID range is 1~63, and the priority register index is
 *       source_id - 1.
 */
static inline void ll_plic_set_irq_priority(plic_regs_t *plicx, const uint32_t source_id, const uint32_t priority)
{
    plicx->priority[source_id - 1] = (priority << PLIC_PRIORITY_SHIFT) & PLIC_PRIORITY_MASK;
}

/**
 * @brief Get PLIC pending register for source 0~31 (IP_L).
 * @note Read once to get snapshot of pending status.
 * @return 32-bit raw pending value for source 0~31.
 */
static inline uint32_t ll_plic_get_pending_ipl(const plic_regs_t *plicx)
{
    return plicx->interrupt_pending[0];
}

/**
 * @brief Get PLIC pending register for source 32~63 (IP_H).
 * @note Read once to get snapshot of pending status.
 * @return 32-bit raw pending value for source 32~63.
 */
static inline uint32_t ll_plic_get_pending_iph(const plic_regs_t *plicx)
{
    return plicx->interrupt_pending[1];
}

/**
 * @brief Get the pending bit of interrupt sources.
 * @param source_id Interrupt source number (1~63).
 * @return true if the interrupt source is pending, false if it is not pending.
 */
static inline bool ll_plic_is_irq_pending(const plic_regs_t *plicx, const uint32_t source_id)
{
    return (plicx->interrupt_pending[PLIC_IRQ_WORD_INDEX(source_id)] &
           (1U << PLIC_IRQ_BIT_INDEX(source_id))) != 0;
}

/**
 * @brief Get PLIC interrupt enable register for source 0~31 (IE_L) of target0.
 * @return 32-bit raw enable value for source 0~31.
 */
static inline uint32_t ll_plic_get_tar0_enable_iel(const plic_regs_t *plicx)
{
    return plicx->interrupt_enable_0[0];
}

/**
 * @brief Get PLIC interrupt enable register for source 32~63 (IE_H) of target0.
 * @return 32-bit raw enable value for source 32~63.
 */
static inline uint32_t ll_plic_get_tar0_enable_ieh(const plic_regs_t *plicx)
{
    return plicx->interrupt_enable_0[1];
}

/**
 * @brief Get PLIC interrupt enable register for source 0~31 (IE_L) of target1.
 * @return 32-bit raw enable value for source 0~31.
 */
static inline uint32_t ll_plic_get_tar1_enable_iel(const plic_regs_t *plicx)
{
    return plicx->interrupt_enable_1[0];
}

/**
 * @brief Get PLIC interrupt enable register for source 32~63 (IE_H) of target1.
 * @return 32-bit raw enable value for source 32~63.
 */
static inline uint32_t ll_plic_get_tar1_enable_ieh(const plic_regs_t *plicx)
{
    return plicx->interrupt_enable_1[1];
}

/**
 * @brief Check whether the specified interrupt source of target0 is enabled.
 * @param source_id Interrupt source number (1~63).
 * @return true if the interrupt source is enabled for target0, false if it is disabled for target0.
 */
static inline bool ll_plic_is_tar0_irq_enabled(const plic_regs_t *plicx, const uint32_t source_id)
{
    return (plicx->interrupt_enable_0[PLIC_IRQ_WORD_INDEX(source_id)] &
           (1U << PLIC_IRQ_BIT_INDEX(source_id))) != 0;
}

/**
 * @brief Check whether the specified interrupt source of target1 is enabled.
 * @param source_id Interrupt source number (1~63).
 * @return true if the interrupt source is enabled for target1, false if it is disabled for target1.
 */
static inline bool ll_plic_is_tar1_irq_enabled(const plic_regs_t *plicx, const uint32_t source_id)
{
    return (plicx->interrupt_enable_1[PLIC_IRQ_WORD_INDEX(source_id)] &
           (1U << PLIC_IRQ_BIT_INDEX(source_id))) != 0;
}

/**
 * @brief Enable the interrupt sources for target0.
 * @param source_id Interrupt source number (1~63).
 */
static inline void ll_plic_enable_tar0_irq(plic_regs_t *plicx, const uint32_t source_id)
{
    plicx->interrupt_enable_0[PLIC_IRQ_WORD_INDEX(source_id)] |=
        1U << PLIC_IRQ_BIT_INDEX(source_id);
}

/**
 * @brief Enable the interrupt sources for target1.
 * @param source_id Interrupt source number (1~63).
 */
static inline void ll_plic_enable_tar1_irq(plic_regs_t *plicx, const uint32_t source_id)
{
    plicx->interrupt_enable_1[PLIC_IRQ_WORD_INDEX(source_id)] |=
        1U << PLIC_IRQ_BIT_INDEX(source_id);
}

/**
 * @brief Disable the interrupt sources for target0.
 * @note Disabled interrupt cannot be triggered, pending bit will be set.
 * @param source_id Interrupt source number (1~63).
 */
static inline void ll_plic_disable_tar0_irq(plic_regs_t *plicx, const uint32_t source_id)
{
    plicx->interrupt_enable_0[PLIC_IRQ_WORD_INDEX(source_id)] &=
        ~(1U << PLIC_IRQ_BIT_INDEX(source_id));
}

/**
 * @brief Disable the interrupt sources for target1.
 * @note Disabled interrupt cannot be triggered, pending bit will be set.
 * @param source_id Interrupt source number (1~63).
 */
static inline void ll_plic_disable_tar1_irq(plic_regs_t *plicx, const uint32_t source_id)
{
    plicx->interrupt_enable_1[PLIC_IRQ_WORD_INDEX(source_id)] &=
        ~(1U << PLIC_IRQ_BIT_INDEX(source_id));
}

/**
 * @brief Disable all PLIC target0 interrupts.
 */
static inline void ll_plic_disable_all_tar0_irq(plic_regs_t *plicx)
{
    plicx->interrupt_enable_0[0] = 0;
    plicx->interrupt_enable_0[1] = 0;
}

/**
 * @brief Disable all PLIC target1 interrupts.
 */
static inline void ll_plic_disable_all_tar1_irq(plic_regs_t *plicx)
{
    plicx->interrupt_enable_1[0] = 0;
    plicx->interrupt_enable_1[1] = 0;
}

/**
 * @brief Set PLIC target0 global interrupt priority threshold.
 * @param threshold Threshold value (0~7).
 */
static inline void ll_plic_set_tar0_threshold(plic_regs_t *plicx, const uint32_t threshold)
{
    plicx->threshold_0 = (threshold << PLIC_PRIORITY_SHIFT) & PLIC_PRIORITY_MASK;
}

/**
 * @brief Set PLIC target1 global interrupt priority threshold.
 * @param threshold Threshold value (0~7).
 */
static inline void ll_plic_set_tar1_threshold(plic_regs_t *plicx, const uint32_t threshold)
{
    plicx->threshold_1 = (threshold << PLIC_PRIORITY_SHIFT) & PLIC_PRIORITY_MASK;
}

/**
 * @brief Get PLIC target0 global interrupt priority threshold.
 * @return Threshold value (0~7).
 */
static inline uint32_t ll_plic_get_tar0_threshold(const plic_regs_t *plicx)
{
    return (plicx->threshold_0 & PLIC_PRIORITY_MASK) >> PLIC_PRIORITY_SHIFT;
}

/**
 * @brief Get PLIC target1 global interrupt priority threshold.
 * @return Threshold value (0~7).
 */
static inline uint32_t ll_plic_get_tar1_threshold(const plic_regs_t *plicx)
{
    return (plicx->threshold_1 & PLIC_PRIORITY_MASK) >> PLIC_PRIORITY_SHIFT;
}

/**
 * @brief Get PLIC target0 claimed interrupt ID.
 * @return 0 if no interrupt is claimed, or normal PLIC source number 1~63.
 */
static inline uint32_t ll_plic_get_tar0_claim_id(plic_regs_t *plicx)
{
    return (plicx->claim_0 & PLIC_CLAIM_ID_MASK) >> PLIC_CLAIM_ID_SHIFT;
}

/**
 * @brief Get PLIC target1 claimed interrupt ID.
 * @return 0 if no interrupt is claimed, or normal PLIC source number 1~63.
 */
static inline uint32_t ll_plic_get_tar1_claim_id(plic_regs_t *plicx)
{
    return (plicx->claim_1 & PLIC_CLAIM_ID_MASK) >> PLIC_CLAIM_ID_SHIFT;
}

/**
 * @brief Notify PLIC target0 interrupt processing complete.
 * @param source_id Normal PLIC source number 1~63.
 */
static inline void ll_plic_complete_tar0(plic_regs_t *plicx, const uint32_t source_id)
{
    plicx->claim_0 = (source_id << PLIC_CLAIM_ID_SHIFT) & PLIC_CLAIM_ID_MASK;
}

/**
 * @brief Notify PLIC target1 interrupt processing complete.
 * @param source_id Normal PLIC source number 1~63.
 */
static inline void ll_plic_complete_tar1(plic_regs_t *plicx, const uint32_t source_id)
{
    plicx->claim_1 = (source_id << PLIC_CLAIM_ID_SHIFT) & PLIC_CLAIM_ID_MASK;
}

#ifdef __cplusplus
}
#endif

#endif /* LL_V1_PLIC_H */
