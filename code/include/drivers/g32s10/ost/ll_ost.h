/**
 * @file ll_ost.h
 * @brief Inline low-level helpers for the G32S10 OST register block.
 * @note LL APIs do not validate parameters. The caller must pass a valid
 *       ost_regs_t instance and values within the documented hardware ranges.
 */
#ifndef LL_OST_H
#define LL_OST_H

#include <stdbool.h>

#include "ost_regs.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Check whether a pointer refers to a supported OST instance.
 * @param ostx OST register block pointer.
 * @return true when @p ostx is the OST instance, otherwise false.
 */
static inline bool ll_ost_is_instance(const ost_regs_t *ostx)
{
    return ostx == OST;
}

/**
 * @brief Read OST counter status.
 * @param ostx Valid OST register block pointer; must not be NULL.
 * @return OST_COUNTER_ENABLE_MASK when bit15 is set, otherwise 0.
 */
static inline uint32_t ll_ost_counter_status_get(ost_regs_t *ostx)
{
    return ostx->cnt_status & OST_COUNTER_ENABLE_MASK;
}

/**
 * @brief Enable the OST counter.
 * @param ostx Valid OST register block pointer; must not be NULL.
 */
static inline void ll_ost_counter_enable(ost_regs_t *ostx)
{
    ostx->cnt_enable = OST_COUNTER_ENABLE_MASK;
}

/**
 * @brief Disable the OST counter.
 * @param ostx Valid OST register block pointer; must not be NULL.
 */
static inline void ll_ost_counter_disable(ost_regs_t *ostx)
{
    ostx->cnt_disable = OST_COUNTER_ENABLE_MASK;
}

/**
 * @brief Read OST clock status.
 * @param ostx Valid OST register block pointer; must not be NULL.
 * @return OST_CLOCK_MASK when bit15 is set, otherwise 0.
 */
static inline uint32_t ll_ost_clock_status_get(ost_regs_t *ostx)
{
    return ostx->clock_status & OST_CLOCK_MASK;
}

/**
 * @brief Enable the OST clock.
 * @param ostx Valid OST register block pointer; must not be NULL.
 */
static inline void ll_ost_clock_enable(ost_regs_t *ostx)
{
    ostx->clock_enable = OST_CLOCK_MASK;
}

/**
 * @brief Stop the OST clock.
 * @param ostx Valid OST register block pointer; must not be NULL.
 */
static inline void ll_ost_clock_disable(ost_regs_t *ostx)
{
    ostx->clock_disable = OST_CLOCK_MASK;
}

/**
 * @brief Set the OST full compare value.
 * @param ostx Valid OST register block pointer; must not be NULL.
 * @param full_value 32-bit full compare value.
 */
static inline void ll_ost_full_set(ost_regs_t *ostx, uint32_t full_value)
{
    ostx->full = full_value;
}

/**
 * @brief Read the OST full compare value.
 * @param ostx Valid OST register block pointer; must not be NULL.
 * @return 32-bit full compare value.
 */
static inline uint32_t ll_ost_full_get(ost_regs_t *ostx)
{
    return ostx->full;
}

/**
 * @brief Set the OST counter value.
 * @param ostx Valid OST register block pointer; must not be NULL.
 * @param value 32-bit counter value.
 */
static inline void ll_ost_count_set(ost_regs_t *ostx, uint32_t value)
{
    ostx->count = value;
}

/**
 * @brief Read the current OST counter value.
 * @param ostx Valid OST register block pointer; must not be NULL.
 * @return 32-bit current counter value.
 */
static inline uint32_t ll_ost_count_get(ost_regs_t *ostx)
{
    return ostx->count;
}

/**
 * @brief Read OST control register.
 * @param ostx Valid OST register block pointer; must not be NULL.
 * @return Control register value.
 */
static inline uint32_t ll_ost_control_get(ost_regs_t *ostx)
{
    return ostx->control;
}

/**
 * @brief Write OST control register.
 * @param ostx Valid OST register block pointer; must not be NULL.
 * @param control Raw control register value.
 */
static inline void ll_ost_control_set(ost_regs_t *ostx, uint32_t control)
{
    ostx->control = control;
}

/**
 * @brief Select one OST clock source.
 * @param ostx Valid OST register block pointer; must not be NULL.
 * @param clock_source One of OST_CONTROL_HCLK_EN, OST_CONTROL_RTC_EN, or
 *        OST_CONTROL_EXT_EN.
 */
static inline void ll_ost_clock_source_set(ost_regs_t *ostx, uint8_t clock_source)
{
    OST_WRITE_FIELD(ostx, control, OST_CONTROL_CLOCK_MASK, 0U, clock_source);
}

/**
 * @brief Read OST clock source bits.
 * @param ostx Valid OST register block pointer; must not be NULL.
 * @return Current OST_CONTROL_*_EN clock source bits.
 */
static inline uint8_t ll_ost_clock_source_get(ost_regs_t *ostx)
{
    return (uint8_t)(ostx->control & OST_CONTROL_CLOCK_MASK);
}

/**
 * @brief Set the OST prescaler field.
 * @param ostx Valid OST register block pointer; must not be NULL.
 * @param prescaler Raw prescaler field value.
 */
static inline void ll_ost_prescaler_set(ost_regs_t *ostx, uint8_t prescaler)
{
    OST_WRITE_FIELD(ostx, control, OST_CONTROL_PRESCALE_MASK,
                    OST_CONTROL_PRESCALE_SHIFT, prescaler);
}

/**
 * @brief Read the OST prescaler field.
 * @param ostx Valid OST register block pointer; must not be NULL.
 * @return Raw prescaler field value.
 */
static inline uint8_t ll_ost_prescaler_get(ost_regs_t *ostx)
{
    return (uint8_t)((ostx->control & OST_CONTROL_PRESCALE_MASK) >>
                     OST_CONTROL_PRESCALE_SHIFT);
}

/**
 * @brief Set OST shutdown mode.
 * @param ostx Valid OST register block pointer; must not be NULL.
 * @param mode OST_SHUTDOWN_SLOW_DOWN or OST_SHUTDOWN_FAST_DOWN.
 */
static inline void ll_ost_shutdown_mode_set(ost_regs_t *ostx, uint8_t mode)
{
    OST_WRITE_FIELD(ostx, control, OST_CONTROL_SD,
                    OST_CONTROL_SD_SHIFT, mode);
}

/**
 * @brief Read OST shutdown mode.
 * @param ostx Valid OST register block pointer; must not be NULL.
 * @return OST_SHUTDOWN_SLOW_DOWN or OST_SHUTDOWN_FAST_DOWN.
 */
static inline uint8_t ll_ost_shutdown_mode_get(ost_regs_t *ostx)
{
    return (uint8_t)((ostx->control & OST_CONTROL_SD) >> OST_CONTROL_SD_SHIFT);
}

/**
 * @brief Set OST count mode.
 * @param ostx Valid OST register block pointer; must not be NULL.
 * @param mode OST_COUNT_MODE_COUNT_TO_PERIOD or OST_COUNT_MODE_COUNT_TO_MAX.
 */
static inline void ll_ost_count_mode_set(ost_regs_t *ostx, uint8_t mode)
{
    OST_WRITE_FIELD(ostx, control, OST_CONTROL_CNT_MODE,
                    OST_CONTROL_CNT_MODE_SHIFT, mode);
}

/**
 * @brief Read OST count mode.
 * @param ostx Valid OST register block pointer; must not be NULL.
 * @return OST_COUNT_MODE_COUNT_TO_PERIOD or OST_COUNT_MODE_COUNT_TO_MAX.
 */
static inline uint8_t ll_ost_count_mode_get(ost_regs_t *ostx)
{
    return (uint8_t)((ostx->control & OST_CONTROL_CNT_MODE) >>
                     OST_CONTROL_CNT_MODE_SHIFT);
}

/**
 * @brief Read OST full interrupt status.
 * @param ostx Valid OST register block pointer; must not be NULL.
 * @return OST_FLAG_FULL when set, otherwise 0.
 */
static inline uint32_t ll_ost_interrupt_status_get(ost_regs_t *ostx)
{
    return ostx->ir & OST_FLAG_FULL;
}

/**
 * @brief Set the OST full interrupt status bit.
 * @param ostx Valid OST register block pointer; must not be NULL.
 */
static inline void ll_ost_interrupt_status_set(ost_regs_t *ostx)
{
    ostx->ir_set = OST_FLAG_FULL;
}

/**
 * @brief Clear the OST full interrupt status bit.
 * @param ostx Valid OST register block pointer; must not be NULL.
 */
static inline void ll_ost_interrupt_status_clear(ost_regs_t *ostx)
{
    ostx->ir_clr = OST_FLAG_FULL;
}

/**
 * @brief Read OST interrupt mask status.
 * @param ostx Valid OST register block pointer; must not be NULL.
 * @return OST_FLAG_FULL when masked, otherwise 0.
 */
static inline uint32_t ll_ost_interrupt_mask_get(ost_regs_t *ostx)
{
    return ostx->ie & OST_FLAG_FULL;
}

/**
 * @brief Enable the OST full interrupt.
 * @param ostx Valid OST register block pointer; must not be NULL.
 * @note The OST IE bit uses mask semantics: 0 means unmasked.
 */
static inline void ll_ost_interrupt_enable(ost_regs_t *ostx)
{
    ostx->ie_clr = OST_FLAG_FULL;
}

/**
 * @brief Disable the OST full interrupt.
 * @param ostx Valid OST register block pointer; must not be NULL.
 * @note The OST IE bit uses mask semantics: 1 means masked.
 */
static inline void ll_ost_interrupt_disable(ost_regs_t *ostx)
{
    ostx->ie_set = OST_FLAG_FULL;
}

/**
 * @brief Read unmasked pending OST full interrupt status.
 * @param ostx Valid OST register block pointer; must not be NULL.
 * @return OST_FLAG_FULL when full interrupt is pending and unmasked, otherwise 0.
 */
static inline uint32_t ll_ost_pending_get(ost_regs_t *ostx)
{
    return ostx->ir & ~ostx->ie & OST_FLAG_FULL;
}

/**
 * @brief Trigger OST software reset.
 * @param ostx Valid OST register block pointer; must not be NULL.
 * @note This register is shared by TCU, WDT, and OST.
 */
static inline void ll_ost_soft_reset(ost_regs_t *ostx)
{
    ostx->soft_rst = OST_SOFT_RST_TRIGGER;
}

/**
 * @brief Read OST software reset status.
 * @param ostx Valid OST register block pointer; must not be NULL.
 * @return Software reset status register value.
 */
static inline uint32_t ll_ost_soft_reset_status_get(ost_regs_t *ostx)
{
    return ostx->soft_rst_st;
}

/**
 * @brief Clear OST software reset done status.
 * @param ostx Valid OST register block pointer; must not be NULL.
 */
static inline void ll_ost_soft_reset_status_clear(ost_regs_t *ostx)
{
    ostx->soft_rst_st = OST_SOFT_RST_STATUS;
}

#ifdef __cplusplus
}
#endif

#endif /* LL_OST_H */
