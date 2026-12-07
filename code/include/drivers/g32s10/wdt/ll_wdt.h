/**
 * @file ll_wdt.h
 * @brief Inline low-level helpers for the G32S10 WDT register block.
 * @note LL APIs do not validate parameters. The caller must pass a valid
 *       wdt_regs_t instance and values within the documented hardware ranges.
 */
#ifndef LL_WDT_H
#define LL_WDT_H

#include "wdt_regs.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Check whether a pointer refers to a supported WDT instance.
 * @param wdtx WDT register block pointer.
 * @return true when @p wdtx is a known WDT instance, otherwise false.
 */
static inline bool ll_wdt_is_instance(const wdt_regs_t *wdtx)
{
    return (wdtx == HP_WDT) || (wdtx == LP_WDT);
}

/**
 * @brief Check whether a pointer refers to the HP WDT instance.
 * @param wdtx WDT register block pointer.
 * @return true when @p wdtx is HP_WDT, otherwise false.
 */
static inline bool ll_wdt_is_hp_instance(const wdt_regs_t *wdtx)
{
    return wdtx == HP_WDT;
}

/**
 * @brief Read WDT clock status.
 * @param wdtx Valid WDT register block pointer; must not be NULL.
 * @return Clock status register value.
 */
static inline uint32_t ll_wdt_clock_status_get(wdt_regs_t *wdtx)
{
    return wdtx->clock_status;
}

/**
 * @brief Stop the WDT clock.
 * @param wdtx Valid WDT register block pointer; must not be NULL.
 */
static inline void ll_wdt_clock_disable(wdt_regs_t *wdtx)
{
    wdtx->clock_disable = WDT_CLOCK_MASK;
}

/**
 * @brief Enable the WDT clock.
 * @param wdtx Valid WDT register block pointer; must not be NULL.
 */
static inline void ll_wdt_clock_enable(wdt_regs_t *wdtx)
{
    wdtx->clock_enable = WDT_CLOCK_MASK;
}

/**
 * @brief Set the WDT full compare value.
 * @param wdtx Valid WDT register block pointer; must not be NULL.
 * @param full_value 16-bit full compare value.
 */
static inline void ll_wdt_full_set(wdt_regs_t *wdtx, uint32_t full_value)
{
    wdtx->full = full_value & WDT_COUNTER_MASK;
}

/**
 * @brief Read the WDT full compare value.
 * @param wdtx Valid WDT register block pointer; must not be NULL.
 * @return 16-bit full compare value.
 */
static inline uint32_t ll_wdt_full_get(wdt_regs_t *wdtx)
{
    return wdtx->full & WDT_COUNTER_MASK;
}

/**
 * @brief Enable the WDT counter.
 * @param wdtx Valid WDT register block pointer; must not be NULL.
 */
static inline void ll_wdt_counter_enable(wdt_regs_t *wdtx)
{
    wdtx->cnt_enable |= WDT_CNT_ENABLE_TCEN;
}

/**
 * @brief Disable the WDT counter.
 * @param wdtx Valid WDT register block pointer; must not be NULL.
 */
static inline void ll_wdt_counter_disable(wdt_regs_t *wdtx)
{
    wdtx->cnt_enable &= ~WDT_CNT_ENABLE_TCEN;
}

/**
 * @brief Read the current WDT counter value.
 * @param wdtx Valid WDT register block pointer; must not be NULL.
 * @return 16-bit current counter value.
 */
static inline uint32_t ll_wdt_count_get(wdt_regs_t *wdtx)
{
    return wdtx->count & WDT_COUNTER_MASK;
}

/**
 * @brief Clear the WDT counter.
 * @param wdtx Valid WDT register block pointer; must not be NULL.
 */
static inline void ll_wdt_counter_clear(wdt_regs_t *wdtx)
{
    wdtx->control |= WDT_CONTROL_CLRZ;
}

/**
 * @brief Read WDT control register.
 * @param wdtx Valid WDT register block pointer; must not be NULL.
 * @return Control register value.
 */
static inline uint32_t ll_wdt_control_get(wdt_regs_t *wdtx)
{
    return wdtx->control;
}

/**
 * @brief Set the WDT prescaler field.
 * @param wdtx Valid WDT register block pointer; must not be NULL.
 * @param prescaler Raw prescaler field value.
 */
static inline void ll_wdt_prescaler_set(wdt_regs_t *wdtx, uint8_t prescaler)
{
    WDT_WRITE_FIELD(wdtx, control, WDT_CONTROL_PRESCALE_MASK,
                    WDT_CONTROL_PRESCALE_SHIFT, prescaler);
}

/**
 * @brief Read the WDT prescaler field.
 * @param wdtx Valid WDT register block pointer; must not be NULL.
 * @return Raw prescaler field value.
 */
static inline uint8_t ll_wdt_prescaler_get(wdt_regs_t *wdtx)
{
    return (uint8_t)((wdtx->control & WDT_CONTROL_PRESCALE_MASK) >>
                     WDT_CONTROL_PRESCALE_SHIFT);
}

/**
 * @brief Enable RTC clock input for WDT.
 * @param wdtx Valid WDT register block pointer; must not be NULL.
 */
static inline void ll_wdt_rtc_clock_enable(wdt_regs_t *wdtx)
{
    wdtx->control |= WDT_CONTROL_RTC_EN;
}

/**
 * @brief Disable RTC clock input for WDT.
 * @param wdtx Valid WDT register block pointer; must not be NULL.
 */
static inline void ll_wdt_rtc_clock_disable(wdt_regs_t *wdtx)
{
    wdtx->control &= ~WDT_CONTROL_RTC_EN;
}

/**
 * @brief Set WDT reset mode.
 * @param wdtx Valid WDT register block pointer; must not be NULL.
 * @param reset_mode WDT_RESET_DIRECT or WDT_RESET_IRQ.
 */
static inline void ll_wdt_reset_mode_set(wdt_regs_t *wdtx, uint32_t reset_mode)
{
    WDT_WRITE_FIELD(wdtx, control, WDT_CONTROL_RST_MODE, 0U, reset_mode);
}

/**
 * @brief Read WDT reset mode.
 * @param wdtx Valid WDT register block pointer; must not be NULL.
 * @return WDT_RESET_DIRECT or WDT_RESET_IRQ.
 */
static inline uint32_t ll_wdt_reset_mode_get(wdt_regs_t *wdtx)
{
    return wdtx->control & WDT_CONTROL_RST_MODE;
}

/**
 * @brief Read WDT interrupt status.
 * @param wdtx Valid WDT register block pointer; must not be NULL.
 * @return Interrupt status register value.
 */
static inline uint32_t ll_wdt_interrupt_status_get(wdt_regs_t *wdtx)
{
    return wdtx->ir;
}

/**
 * @brief Clear the WDT full interrupt status after it is asserted.
 * @param wdtx Valid WDT register block pointer; must not be NULL.
 */
static inline void ll_wdt_interrupt_status_clear(wdt_regs_t *wdtx)
{
    if ((wdtx->ir & WDT_FLAG_FULL) != 0U) {
        wdtx->ir_clr = WDT_FLAG_FULL;
    }
}

/**
 * @brief Read WDT interrupt mask status.
 * @param wdtx Valid WDT register block pointer; must not be NULL.
 * @return Interrupt mask register value.
 */
static inline uint32_t ll_wdt_interrupt_mask_get(wdt_regs_t *wdtx)
{
    return wdtx->ie;
}

/**
 * @brief Enable the WDT full interrupt.
 * @param wdtx Valid WDT register block pointer; must not be NULL.
 * @note The WDT IE bit uses mask semantics: 0 means unmasked.
 */
static inline void ll_wdt_interrupt_enable(wdt_regs_t *wdtx)
{
    wdtx->ie_clr = WDT_FLAG_FULL;
}

/**
 * @brief Disable the WDT full interrupt.
 * @param wdtx Valid WDT register block pointer; must not be NULL.
 * @note The WDT IE bit uses mask semantics: 1 means masked.
 */
static inline void ll_wdt_interrupt_disable(wdt_regs_t *wdtx)
{
    wdtx->ie_set = WDT_FLAG_FULL;
}

/**
 * @brief Read unmasked pending WDT full interrupt status.
 * @param wdtx Valid WDT register block pointer; must not be NULL.
 * @return WDT_FLAG_FULL when full interrupt is pending and unmasked, otherwise 0.
 */
static inline uint32_t ll_wdt_pending_get(wdt_regs_t *wdtx)
{
    return wdtx->ir & ~wdtx->ie & WDT_FLAG_FULL;
}

/**
 * @brief Trigger WDT software reset.
 * @param wdtx Valid WDT register block pointer; must not be NULL.
 */
static inline void ll_wdt_soft_reset(wdt_regs_t *wdtx)
{
    wdtx->soft_rst = WDT_SOFT_RST_TRIGGER_VALUE;
}

/**
 * @brief Read WDT software reset status.
 * @param wdtx Valid WDT register block pointer; must not be NULL.
 * @return Software reset status register value.
 */
static inline uint32_t ll_wdt_soft_reset_status_get(wdt_regs_t *wdtx)
{
    return wdtx->soft_rst_st;
}

/**
 * @brief Clear WDT software reset done status.
 * @param wdtx Valid WDT register block pointer; must not be NULL.
 */
static inline void ll_wdt_soft_reset_status_clear(wdt_regs_t *wdtx)
{
    wdtx->soft_rst_st = WDT_SOFT_RST_STATUS_DONE;
}

#ifdef __cplusplus
}
#endif

#endif /* LL_WDT_H */
