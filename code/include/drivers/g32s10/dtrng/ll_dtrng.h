/**
 * @file ll_dtrng.h
 * @brief Inline low-level helpers for the G32S10 DTRNG register block.
 */
#ifndef LL_DTRNG_H
#define LL_DTRNG_H

#include <stdbool.h>

#include "dtrng_regs.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Check whether a pointer refers to the supported DTRNG instance.
 * @param dtrngx DTRNG register block pointer.
 * @return true when @p dtrngx is the known DTRNG instance, otherwise false.
 */
static inline bool ll_dtrng_is_instance(const dtrng_regs_t *dtrngx)
{
    return (dtrngx == DTRNG);
}

/**
 * @brief Enable the DTRNG generator.
 * @param dtrngx Valid DTRNG register block pointer; must not be NULL.
 */
static inline void ll_dtrng_enable(dtrng_regs_t *dtrngx)
{
    dtrngx->cfg |= DTRNG_CFG_GEN_EN;
}

/**
 * @brief Disable the DTRNG generator.
 * @param dtrngx Valid DTRNG register block pointer; must not be NULL.
 */
static inline void ll_dtrng_disable(dtrng_regs_t *dtrngx)
{
    dtrngx->cfg &= ~((uint32_t)DTRNG_CFG_GEN_EN);
}

/**
 * @brief Program the DTRNG entropy line enable field.
 * @param dtrngx Valid DTRNG register block pointer; must not be NULL.
 * @param line_mask Valid DTRNG_CFG.LINE_EN field value, 0 through 0xFF.
 */
static inline void ll_dtrng_line_enable_set(dtrng_regs_t *dtrngx, uint32_t line_mask)
{
    DTRNG_WRITE_FIELD(dtrngx, cfg,
                      DTRNG_CFG_LINE_EN_MASK,
                      DTRNG_CFG_LINE_EN_SHIFT,
                      line_mask);
}

/**
 * @brief Read the DTRNG entropy line enable field.
 * @param dtrngx Valid DTRNG register block pointer; must not be NULL.
 * @return DTRNG_CFG.LINE_EN field value.
 */
static inline uint32_t ll_dtrng_line_enable_get(const dtrng_regs_t *dtrngx)
{
    return (dtrngx->cfg & DTRNG_CFG_LINE_EN_MASK) >> DTRNG_CFG_LINE_EN_SHIFT;
}

/**
 * @brief Program the DTRNG divider field.
 * @param dtrngx Valid DTRNG register block pointer; must not be NULL.
 * @param div_num Valid DTRNG_CFG.DIV_NUM field value, 0 through 0x3FF.
 */
static inline void ll_dtrng_div_num_set(dtrng_regs_t *dtrngx, uint32_t div_num)
{
    DTRNG_WRITE_FIELD(dtrngx, cfg,
                      DTRNG_CFG_DIV_NUM_MASK,
                      DTRNG_CFG_DIV_NUM_SHIFT,
                      div_num);
}

/**
 * @brief Read the DTRNG divider field.
 * @param dtrngx Valid DTRNG register block pointer; must not be NULL.
 * @return DTRNG_CFG.DIV_NUM field value.
 */
static inline uint32_t ll_dtrng_div_num_get(const dtrng_regs_t *dtrngx)
{
    return (dtrngx->cfg & DTRNG_CFG_DIV_NUM_MASK) >> DTRNG_CFG_DIV_NUM_SHIFT;
}

/**
 * @brief Mask the DTRNG interrupt output.
 * @param dtrngx Valid DTRNG register block pointer; must not be NULL.
 */
static inline void ll_dtrng_interrupt_mask(dtrng_regs_t *dtrngx)
{
    dtrngx->cfg |= DTRNG_CFG_INT_MASK;
}

/**
 * @brief Unmask the DTRNG interrupt output.
 * @param dtrngx Valid DTRNG register block pointer; must not be NULL.
 */
static inline void ll_dtrng_interrupt_unmask(dtrng_regs_t *dtrngx)
{
    dtrngx->cfg &= ~((uint32_t)DTRNG_CFG_INT_MASK);
}

/**
 * @brief Check whether DTRNG interrupt output is masked.
 * @param dtrngx Valid DTRNG register block pointer; must not be NULL.
 * @return true when interrupt output is masked, otherwise false.
 */
static inline bool ll_dtrng_interrupt_is_masked(const dtrng_regs_t *dtrngx)
{
    return (dtrngx->cfg & DTRNG_CFG_INT_MASK) != 0U;
}

/**
 * @brief Clear the DTRNG random-ready flag with a pulse on RDY_CLR.
 * @param dtrngx Valid DTRNG register block pointer; must not be NULL.
 */
static inline void ll_dtrng_ready_clear(dtrng_regs_t *dtrngx)
{
    dtrngx->cfg |= DTRNG_CFG_RDY_CLR;
    dtrngx->cfg &= ~((uint32_t)DTRNG_CFG_RDY_CLR);
}

/**
 * @brief Assert the DTRNG low-active reset signal.
 * @param dtrngx Valid DTRNG register block pointer; must not be NULL.
 */
static inline void ll_dtrng_reset_assert(dtrng_regs_t *dtrngx)
{
    dtrngx->cfg &= ~((uint32_t)DTRNG_CFG_RSTN);
}

/**
 * @brief Release the DTRNG reset signal.
 * @param dtrngx Valid DTRNG register block pointer; must not be NULL.
 */
static inline void ll_dtrng_reset_release(dtrng_regs_t *dtrngx)
{
    dtrngx->cfg |= DTRNG_CFG_RSTN;
}

/**
 * @brief Check whether the DTRNG reset signal is released.
 * @param dtrngx Valid DTRNG register block pointer; must not be NULL.
 * @return true when DTRNG_CFG.RSTN reads back as 1, otherwise false.
 */
static inline bool ll_dtrng_reset_is_released(const dtrng_regs_t *dtrngx)
{
    return (dtrngx->cfg & DTRNG_CFG_RSTN) != 0U;
}

/**
 * @brief Read the DTRNG random number register.
 * @param dtrngx Valid DTRNG register block pointer; must not be NULL.
 * @return Current DTRNG random output word.
 */
static inline uint32_t ll_dtrng_random_get(const dtrng_regs_t *dtrngx)
{
    return dtrngx->randomnum;
}

/**
 * @brief Read the DTRNG status register.
 * @param dtrngx Valid DTRNG register block pointer; must not be NULL.
 * @return Current DTRNG status register value.
 */
static inline uint32_t ll_dtrng_status_get(const dtrng_regs_t *dtrngx)
{
    return dtrngx->stat;
}

/**
 * @brief Check whether a random value is ready.
 * @param dtrngx Valid DTRNG register block pointer; must not be NULL.
 * @return true when DTRNG_STAT.RANDOM_RDY is set, otherwise false.
 */
static inline bool ll_dtrng_random_ready(const dtrng_regs_t *dtrngx)
{
    return (dtrngx->stat & DTRNG_STAT_RANDOM_RDY) != 0U;
}

#ifdef __cplusplus
}
#endif

#endif /* LL_DTRNG_H */
