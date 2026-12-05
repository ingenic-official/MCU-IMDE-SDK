/**
 * @file ll_pwm.h
 * @brief Inline low-level helpers for the G32S10 PWM register block.
 * @note LL APIs do not validate parameters. The caller must pass a valid
 *       PWM controller register block and values within the documented
 *       hardware ranges.
 * @note Read-modify-write helpers are not serialized. The caller must
 *       synchronize concurrent access to shared registers.
 */
#ifndef LL_PWM_H
#define LL_PWM_H

#include "im_mmio.h"
#include "pwm_regs.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Check whether a pointer refers to a supported PWM controller.
 * @param pwmx PWM controller register block pointer.
 * @return true when @p pwmx is a known PWM controller, otherwise false.
 */
static inline bool ll_pwm_is_instance(const pwm_regs_t *pwmx)
{
    return (pwmx == PWM);
}

/**
 * @brief Set one PWM group's clock divider field.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_index PWM group index, 0 through 7.
 * @param div Divider exponent value. Hardware divides the source clock by 2^div.
 * @note The P and N outputs in the same PWM group share this divider and have
 *       the same base frequency.
 */
static inline void ll_pwm_set_clk_div(pwm_regs_t *pwmx,
                                      const uint8_t group_index,
                                      const uint8_t div)
{
    im_mmio_field_write_32((uintptr_t)&pwmx->ccfg0,
                           PWM_CCFG_DIV_MASK(group_index),
                           PWM_CCFG_DIV_SHIFT(group_index),
                           div);
}

/**
 * @brief Get one PWM group's clock divider field.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_index PWM group index, 0 through 7.
 * @return Divider exponent value.
 */
static inline uint32_t ll_pwm_get_clk_div(const pwm_regs_t *pwmx, const uint8_t group_index)
{
    return im_mmio_field_read_32((uintptr_t)&pwmx->ccfg0,
                                 PWM_CCFG_DIV_MASK(group_index),
                                 PWM_CCFG_DIV_SHIFT(group_index));
}

/**
 * @brief Enable selected PWM group clocks.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_mask PWM group mask. bit0-bit7 map to group 0-7.
 */
static inline void ll_pwm_clk_enable(pwm_regs_t *pwmx, const uint32_t group_mask)
{
    im_mmio_set_bits_32((uintptr_t)&pwmx->clken,
                        group_mask & PWM_CLKEN_EN_MASK_ALL);
}

/**
 * @brief Disable selected PWM group clocks.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_mask PWM group mask. bit0-bit7 map to group 0-7.
 */
static inline void ll_pwm_clk_disable(pwm_regs_t *pwmx, const uint32_t group_mask)
{
    im_mmio_clear_bits_32((uintptr_t)&pwmx->clken,
                          group_mask & PWM_CLKEN_EN_MASK_ALL);
}

/**
 * @brief Write the complete PWM group clock-enable bitmap.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_mask Complete PWM group clock-enable bitmap.
 * @note This overwrites PWM_CLKEN; bits not set in @p group_mask are disabled.
 */
static inline void ll_pwm_write_clk_enable_bits(pwm_regs_t *pwmx,
                                                const uint32_t group_mask)
{
    im_mmio_write_32((uintptr_t)&pwmx->clken,
                     group_mask & PWM_CLKEN_EN_MASK_ALL);
}

/**
 * @brief Check whether one PWM group clock is enabled.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_index PWM group index, 0 through 7.
 * @return true if the selected group clock is enabled, otherwise false.
 */
static inline bool ll_pwm_is_clk_enabled(const pwm_regs_t *pwmx, const uint8_t group_index)
{
    return im_mmio_read_bit_32((uintptr_t)&pwmx->clken, group_index) != 0U;
}

/**
 * @brief Write 1 to trigger a clock-enable update.
 * @param pwmx Valid PWM controller register block pointer.
 * @note PWM_CLK_UPDATE is a write-one trigger. LL does not check busy status;
 *       hardware may ignore a new trigger while an affected group is busy.
 */
static inline void ll_pwm_clk_update(pwm_regs_t *pwmx)
{
    im_mmio_write_32((uintptr_t)&pwmx->clk_update,
                     (1U << PWM_CLK_UPDATE_SHIFT) & PWM_CLK_UPDATE_MASK);
}

/**
 * @brief Check whether one PWM group clock update is busy.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_index PWM group index, 0 through 7.
 * @return true if the selected group is busy, otherwise false.
 */
static inline bool ll_pwm_is_clk_update_busy(const pwm_regs_t *pwmx, const uint8_t group_index)
{
    return im_mmio_read_bit_32((uintptr_t)&pwmx->clk_busy, group_index) != 0U;
}

/**
 * @brief Enable selected PWM group waveform counters.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_mask PWM group mask. bit0-bit7 map to group 0-7.
 */
static inline void ll_pwm_counter_enable(pwm_regs_t *pwmx, const uint32_t group_mask)
{
    im_mmio_set_bits_32((uintptr_t)&pwmx->cnt_en,
                        group_mask & PWM_CNTEN_EN_MASK_ALL);
}

/**
 * @brief Disable selected PWM group waveform counters.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_mask PWM group mask. bit0-bit7 map to group 0-7.
 */
static inline void ll_pwm_counter_disable(pwm_regs_t *pwmx, const uint32_t group_mask)
{
    im_mmio_clear_bits_32((uintptr_t)&pwmx->cnt_en,
                          group_mask & PWM_CNTEN_EN_MASK_ALL);
}

/**
 * @brief Write the complete PWM group counter-enable bitmap.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_mask Complete PWM group counter-enable bitmap.
 * @note This overwrites PWM_CNTEN; bits not set in @p group_mask are disabled.
 */
static inline void ll_pwm_write_counter_enable_bits(pwm_regs_t *pwmx,
                                                    const uint32_t group_mask)
{
    im_mmio_write_32((uintptr_t)&pwmx->cnt_en,
                     group_mask & PWM_CNTEN_EN_MASK_ALL);
}

/**
 * @brief Check whether one PWM group waveform counter is enabled.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_index PWM group index, 0 through 7.
 * @return true if the selected PWM counter is enabled, otherwise false.
 */
static inline bool ll_pwm_is_counter_enabled(const pwm_regs_t *pwmx, const uint8_t group_index)
{
    return im_mmio_read_bit_32((uintptr_t)&pwmx->cnt_en, group_index) != 0U;
}

/**
 * @brief Enable selected PWM group ADC event counters.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_mask PWM group mask. bit0-bit7 map to group 0-7.
 */
static inline void ll_pwm_event_enable(pwm_regs_t *pwmx, const uint32_t group_mask)
{
    im_mmio_set_bits_32((uintptr_t)&pwmx->evt_en,
                        group_mask & PWM_EVTEN_EN_MASK_ALL);
}

/**
 * @brief Disable selected PWM group ADC event counters.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_mask PWM group mask. bit0-bit7 map to group 0-7.
 */
static inline void ll_pwm_event_disable(pwm_regs_t *pwmx, const uint32_t group_mask)
{
    im_mmio_clear_bits_32((uintptr_t)&pwmx->evt_en,
                          group_mask & PWM_EVTEN_EN_MASK_ALL);
}

/**
 * @brief Write the complete PWM group ADC event-counter enable bitmap.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_mask Complete PWM group event-counter enable bitmap.
 * @note This overwrites PWM_EVTEN; bits not set in @p group_mask are disabled.
 */
static inline void ll_pwm_write_event_enable_bits(pwm_regs_t *pwmx,
                                                  const uint32_t group_mask)
{
    im_mmio_write_32((uintptr_t)&pwmx->evt_en,
                     group_mask & PWM_EVTEN_EN_MASK_ALL);
}

/**
 * @brief Check whether one PWM group ADC event counter is enabled.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_index PWM group index, 0 through 7.
 * @return true if the selected ADC event counter is enabled, otherwise false.
 */
static inline bool ll_pwm_is_event_enabled(const pwm_regs_t *pwmx, const uint8_t group_index)
{
    return im_mmio_read_bit_32((uintptr_t)&pwmx->evt_en, group_index) != 0U;
}

/**
 * @brief Trigger selected PWM compare parameter updates.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_mask PWM compare parameter update group mask.
 * @note PWM_UPDATE_PARAM is a write-only trigger register. LL does not check
 *       busy status; hardware may ignore a new trigger while an affected group is busy.
 */
static inline void ll_pwm_compare_param_update(pwm_regs_t *pwmx,
                                               const uint32_t group_mask)
{
    im_mmio_write_32((uintptr_t)&pwmx->update_param,
                     group_mask & PWM_UPDATE_PARAM_PWM_MASK_ALL);
}

/**
 * @brief Trigger selected ADC event parameter updates.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_mask ADC event parameter update group mask.
 * @note PWM_UPDATE_PARAM is a write-only trigger register. LL does not check
 *       busy status; hardware may ignore a new trigger while an affected group is busy.
 */
static inline void ll_pwm_event_param_update(pwm_regs_t *pwmx,
                                             const uint32_t group_mask)
{
    im_mmio_write_32((uintptr_t)&pwmx->update_param,
                     (group_mask << PWM_UPDATE_PARAM_EVT_SHIFT) &
                         PWM_UPDATE_PARAM_EVT_MASK_ALL);
}

/**
 * @brief Check whether one PWM group's compare parameter update is busy.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_index PWM group index, 0 through 7.
 * @return true if the selected compare parameter update is busy, otherwise false.
 */
static inline bool ll_pwm_is_compare_update_busy(const pwm_regs_t *pwmx, const uint8_t group_index)
{
    return im_mmio_read_bit_32((uintptr_t)&pwmx->param_busy, group_index) != 0U;
}

/**
 * @brief Check whether one PWM group's ADC event-parameter update is busy.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_index PWM group index, 0 through 7.
 * @return true if the selected event parameter update is busy, otherwise false.
 */
static inline bool ll_pwm_is_event_update_busy(const pwm_regs_t *pwmx, const uint8_t group_index)
{
    return im_mmio_read_bit_32((uintptr_t)&pwmx->param_busy,
                               PWM_BUSY_PARAM_EVT_SHIFT + group_index) != 0U;
}

/**
 * @brief Set one PWM group's waveform mode field.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_index PWM group index, 0 through 7.
 * @param mode Waveform mode field value.
 * @note Before selecting center-aligned complementary mode, program non-zero
 *       P and N dead-time thresholds. LL only writes the mode field and does
 *       not change dead-time thresholds automatically.
 */
static inline void ll_pwm_set_wave_mode(pwm_regs_t *pwmx,
                                        const uint8_t group_index,
                                        const uint8_t mode)
{
    im_mmio_field_write_32((uintptr_t)&pwmx->wmode,
                           PWM_WMODE_MASK(group_index),
                           PWM_WMODE_SHIFT(group_index),
                           mode);
}

/**
 * @brief Get one PWM group's waveform mode.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_index PWM group index, 0 through 7.
 * @return Waveform mode field value.
 */
static inline uint32_t ll_pwm_get_wave_mode(const pwm_regs_t *pwmx, const uint8_t group_index)
{
    return im_mmio_field_read_32((uintptr_t)&pwmx->wmode,
                                 PWM_WMODE_MASK(group_index),
                                 PWM_WMODE_SHIFT(group_index));
}

/**
 * @brief Set one PWM group's initial P/N output level field.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_index PWM group index, 0 through 7.
 * @param level Encoded P/N level field value.
 */
static inline void ll_pwm_set_init_level(pwm_regs_t *pwmx,
                                         const uint8_t group_index,
                                         const uint8_t level)
{
    im_mmio_field_write_32((uintptr_t)&pwmx->init_level,
                           PWM_INIT_LEVEL_GROUP_MASK(group_index),
                           PWM_INIT_LEVEL_GROUP_SHIFT(group_index),
                           level);
}

/**
 * @brief Get one PWM group's initial P/N output level field.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_index PWM group index, 0 through 7.
 * @return Encoded P/N level field value.
 */
static inline uint32_t ll_pwm_get_init_level(const pwm_regs_t *pwmx, const uint8_t group_index)
{
    return im_mmio_field_read_32((uintptr_t)&pwmx->init_level,
                                 PWM_INIT_LEVEL_GROUP_MASK(group_index),
                                 PWM_INIT_LEVEL_GROUP_SHIFT(group_index));
}

/**
 * @brief Set one PWM group's idle P/N output level field.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_index PWM group index, 0 through 7.
 * @param level Encoded P/N level field value.
 */
static inline void ll_pwm_set_idle_level(pwm_regs_t *pwmx,
                                         const uint8_t group_index,
                                         const uint8_t level)
{
    im_mmio_field_write_32((uintptr_t)&pwmx->idle_level,
                           PWM_IDLE_LEVEL_GROUP_MASK(group_index),
                           PWM_IDLE_LEVEL_GROUP_SHIFT(group_index),
                           level);
}

/**
 * @brief Get one PWM group's idle P/N output level field.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_index PWM group index, 0 through 7.
 * @return Encoded P/N level field value.
 */
static inline uint32_t ll_pwm_get_idle_level(const pwm_regs_t *pwmx, const uint8_t group_index)
{
    return im_mmio_field_read_32((uintptr_t)&pwmx->idle_level,
                                 PWM_IDLE_LEVEL_GROUP_MASK(group_index),
                                 PWM_IDLE_LEVEL_GROUP_SHIFT(group_index));
}

/**
 * @brief Set one PWM group's P output initial-level bit.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_index PWM group index, 0 through 7.
 * @param level P output level bit value.
 */
static inline void ll_pwm_set_p_init_level(pwm_regs_t *pwmx,
                                           const uint8_t group_index,
                                           const uint8_t level)
{
    im_mmio_field_write_32((uintptr_t)&pwmx->init_level,
                           PWM_INIT_LEVEL_P_MASK(group_index),
                           PWM_INIT_LEVEL_P_SHIFT(group_index),
                           level);
}

/**
 * @brief Get one PWM group's P output initial-level bit.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_index PWM group index, 0 through 7.
 * @return P output level bit value.
 */
static inline uint32_t ll_pwm_get_p_init_level(const pwm_regs_t *pwmx,
                                               const uint8_t group_index)
{
    return im_mmio_field_read_32((uintptr_t)&pwmx->init_level,
                                 PWM_INIT_LEVEL_P_MASK(group_index),
                                 PWM_INIT_LEVEL_P_SHIFT(group_index));
}

/**
 * @brief Set one PWM group's N output initial-level bit.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_index PWM group index, 0 through 7.
 * @param level N output level bit value.
 */
static inline void ll_pwm_set_n_init_level(pwm_regs_t *pwmx,
                                           const uint8_t group_index,
                                           const uint8_t level)
{
    im_mmio_field_write_32((uintptr_t)&pwmx->init_level,
                           PWM_INIT_LEVEL_N_MASK(group_index),
                           PWM_INIT_LEVEL_N_SHIFT(group_index),
                           level);
}

/**
 * @brief Get one PWM group's N output initial-level bit.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_index PWM group index, 0 through 7.
 * @return N output level bit value.
 */
static inline uint32_t ll_pwm_get_n_init_level(const pwm_regs_t *pwmx,
                                               const uint8_t group_index)
{
    return im_mmio_field_read_32((uintptr_t)&pwmx->init_level,
                                 PWM_INIT_LEVEL_N_MASK(group_index),
                                 PWM_INIT_LEVEL_N_SHIFT(group_index));
}

/**
 * @brief Set one PWM group's P output idle-level bit.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_index PWM group index, 0 through 7.
 * @param level P output level bit value.
 */
static inline void ll_pwm_set_p_idle_level(pwm_regs_t *pwmx,
                                           const uint8_t group_index,
                                           const uint8_t level)
{
    im_mmio_field_write_32((uintptr_t)&pwmx->idle_level,
                           PWM_IDLE_LEVEL_P_MASK(group_index),
                           PWM_IDLE_LEVEL_P_SHIFT(group_index),
                           level);
}

/**
 * @brief Get one PWM group's P output idle-level bit.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_index PWM group index, 0 through 7.
 * @return P output level bit value.
 */
static inline uint32_t ll_pwm_get_p_idle_level(const pwm_regs_t *pwmx,
                                               const uint8_t group_index)
{
    return im_mmio_field_read_32((uintptr_t)&pwmx->idle_level,
                                 PWM_IDLE_LEVEL_P_MASK(group_index),
                                 PWM_IDLE_LEVEL_P_SHIFT(group_index));
}

/**
 * @brief Set one PWM group's N output idle-level bit.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_index PWM group index, 0 through 7.
 * @param level N output level bit value.
 */
static inline void ll_pwm_set_n_idle_level(pwm_regs_t *pwmx,
                                           const uint8_t group_index,
                                           const uint8_t level)
{
    im_mmio_field_write_32((uintptr_t)&pwmx->idle_level,
                           PWM_IDLE_LEVEL_N_MASK(group_index),
                           PWM_IDLE_LEVEL_N_SHIFT(group_index),
                           level);
}

/**
 * @brief Get one PWM group's N output idle-level bit.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_index PWM group index, 0 through 7.
 * @return N output level bit value.
 */
static inline uint32_t ll_pwm_get_n_idle_level(const pwm_regs_t *pwmx,
                                               const uint8_t group_index)
{
    return im_mmio_field_read_32((uintptr_t)&pwmx->idle_level,
                                 PWM_IDLE_LEVEL_N_MASK(group_index),
                                 PWM_IDLE_LEVEL_N_SHIFT(group_index));
}

/**
 * @brief Set one PWM group's P output software control mode field.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_index PWM group index, 0 through 7.
 * @param oscr P output control field value: 0 uses threshold-generated PWM,
 *             1 forces low level, and 2 or 3 forces high level.
 * @note In center-aligned mode, N effective level follows P with inversion.
 *       OSCR changes take effect through PWM_UPDATE_PARAM; when OSCR is not
 *       0, that update takes effect immediately.
 */
static inline void ll_pwm_set_p_oscr(pwm_regs_t *pwmx,
                                     const uint8_t group_index,
                                     const uint8_t oscr)
{
    im_mmio_field_write_32((uintptr_t)&pwmx->oscr,
                           PWM_OSCR_P_MASK(group_index),
                           PWM_OSCR_P_SHIFT(group_index),
                           oscr);
}

/**
 * @brief Get one PWM group's P output software control mode.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_index PWM group index, 0 through 7.
 * @return P output control field value: 0 uses threshold-generated PWM,
 *         1 forces low level, and 2 or 3 forces high level.
 */
static inline uint32_t ll_pwm_get_p_oscr(const pwm_regs_t *pwmx, const uint8_t group_index)
{
    return im_mmio_field_read_32((uintptr_t)&pwmx->oscr,
                                 PWM_OSCR_P_MASK(group_index),
                                 PWM_OSCR_P_SHIFT(group_index));
}

/**
 * @brief Set one PWM group's N output software control mode field.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_index PWM group index, 0 through 7.
 * @param oscr N output control field value: 0 uses threshold-generated PWM,
 *             1 forces low level, and 2 or 3 forces high level.
 * @note In center-aligned mode, N effective level follows P with inversion.
 *       OSCR changes take effect through PWM_UPDATE_PARAM; when OSCR is not
 *       0, that update takes effect immediately.
 */
static inline void ll_pwm_set_n_oscr(pwm_regs_t *pwmx,
                                     const uint8_t group_index,
                                     const uint8_t oscr)
{
    im_mmio_field_write_32((uintptr_t)&pwmx->oscr,
                           PWM_OSCR_N_MASK(group_index),
                           PWM_OSCR_N_SHIFT(group_index),
                           oscr);
}

/**
 * @brief Get one PWM group's N output software control mode.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_index PWM group index, 0 through 7.
 * @return N output control field value: 0 uses threshold-generated PWM,
 *         1 forces low level, and 2 or 3 forces high level.
 */
static inline uint32_t ll_pwm_get_n_oscr(const pwm_regs_t *pwmx, const uint8_t group_index)
{
    return im_mmio_field_read_32((uintptr_t)&pwmx->oscr,
                                 PWM_OSCR_N_MASK(group_index),
                                 PWM_OSCR_N_SHIFT(group_index));
}

/**
 * @brief Set one PWM group's period count field.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_index PWM group index, 0 through 7.
 * @param count Period count field value.
 * @note The P and N outputs in the same PWM group share this period count
 *       and have the same output frequency.
 */
static inline void ll_pwm_set_period_count(pwm_regs_t *pwmx,
                                           const uint8_t group_index,
                                           const uint16_t count)
{
    im_mmio_write_32((uintptr_t)&pwmx->wth[group_index],
                     ((uint32_t)count << PWM_WTH_SHIFT) & PWM_WTH_MASK);
}

/**
 * @brief Get one PWM group's period count field.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_index PWM group index, 0 through 7.
 * @return Period count field value.
 */
static inline uint32_t ll_pwm_get_period_count(const pwm_regs_t *pwmx,
                                               const uint8_t group_index)
{
    return im_mmio_field_read_32((uintptr_t)&pwmx->wth[group_index],
                                 PWM_WTH_MASK,
                                 PWM_WTH_SHIFT);
}

/**
 * @brief Set one PWM group's P output threshold.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_index PWM group index, 0 through 7.
 * @param threshold P output threshold field value.
 */
static inline void ll_pwm_set_p_threshold(pwm_regs_t *pwmx,
                                          const uint8_t group_index,
                                          const uint16_t threshold)
{
    im_mmio_field_write_32((uintptr_t)&pwmx->wpnth[group_index],
                           PWM_WPNTH_P_MASK,
                           PWM_WPNTH_P_SHIFT,
                           threshold);
}

/**
 * @brief Set one PWM group's N output threshold.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_index PWM group index, 0 through 7.
 * @param threshold N output threshold field value.
 */
static inline void ll_pwm_set_n_threshold(pwm_regs_t *pwmx,
                                          const uint8_t group_index,
                                          const uint16_t threshold)
{
    im_mmio_field_write_32((uintptr_t)&pwmx->wpnth[group_index],
                           PWM_WPNTH_N_MASK,
                           PWM_WPNTH_N_SHIFT,
                           threshold);
}

/**
 * @brief Set one PWM group's P and N output thresholds.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_index PWM group index, 0 through 7.
 * @param p_threshold P output threshold field value.
 * @param n_threshold N output threshold field value.
 */
static inline void ll_pwm_set_pn_threshold(pwm_regs_t *pwmx,
                                           const uint8_t group_index,
                                           const uint16_t p_threshold,
                                           const uint16_t n_threshold)
{
    im_mmio_write_32((uintptr_t)&pwmx->wpnth[group_index],
                     (((uint32_t)p_threshold << PWM_WPNTH_P_SHIFT) & PWM_WPNTH_P_MASK) |
                         (((uint32_t)n_threshold << PWM_WPNTH_N_SHIFT) & PWM_WPNTH_N_MASK));
}

/**
 * @brief Get one PWM group's P threshold.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_index PWM group index, 0 through 7.
 * @return P output threshold field value.
 */
static inline uint32_t ll_pwm_get_p_threshold(const pwm_regs_t *pwmx,
                                              const uint8_t group_index)
{
    return im_mmio_field_read_32((uintptr_t)&pwmx->wpnth[group_index],
                                 PWM_WPNTH_P_MASK,
                                 PWM_WPNTH_P_SHIFT);
}

/**
 * @brief Get one PWM group's N threshold.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_index PWM group index, 0 through 7.
 * @return N output threshold field value.
 */
static inline uint32_t ll_pwm_get_n_threshold(const pwm_regs_t *pwmx,
                                              const uint8_t group_index)
{
    return im_mmio_field_read_32((uintptr_t)&pwmx->wpnth[group_index],
                                 PWM_WPNTH_N_MASK,
                                 PWM_WPNTH_N_SHIFT);
}

/**
 * @brief Set one PWM group's P dead-time threshold.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_index PWM group index, 0 through 7.
 * @param dead_time P dead-time threshold field value.
 * @note For center-aligned complementary mode, set both P and N dead-time
 *       thresholds to non-zero before selecting the mode.
 */
static inline void ll_pwm_set_p_dead_time(pwm_regs_t *pwmx,
                                          const uint8_t group_index,
                                          const uint16_t dead_time)
{
    im_mmio_field_write_32((uintptr_t)&pwmx->wpndth[group_index],
                           PWM_WPNDTH_P_MASK,
                           PWM_WPNDTH_P_SHIFT,
                           dead_time);
}

/**
 * @brief Set one PWM group's N dead-time threshold.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_index PWM group index, 0 through 7.
 * @param dead_time N dead-time threshold field value.
 * @note For center-aligned complementary mode, set both P and N dead-time
 *       thresholds to non-zero before selecting the mode.
 */
static inline void ll_pwm_set_n_dead_time(pwm_regs_t *pwmx,
                                          const uint8_t group_index,
                                          const uint16_t dead_time)
{
    im_mmio_field_write_32((uintptr_t)&pwmx->wpndth[group_index],
                           PWM_WPNDTH_N_MASK,
                           PWM_WPNDTH_N_SHIFT,
                           dead_time);
}

/**
 * @brief Set one PWM group's P and N dead-time thresholds.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_index PWM group index, 0 through 7.
 * @param p_dead_time P dead-time threshold field value.
 * @param n_dead_time N dead-time threshold field value.
 * @note For center-aligned complementary mode, set both P and N dead-time
 *       thresholds to non-zero before selecting the mode.
 */
static inline void ll_pwm_set_pn_dead_time(pwm_regs_t *pwmx,
                                           const uint8_t group_index,
                                           const uint16_t p_dead_time,
                                           const uint16_t n_dead_time)
{
    im_mmio_write_32((uintptr_t)&pwmx->wpndth[group_index],
                     (((uint32_t)p_dead_time << PWM_WPNDTH_P_SHIFT) & PWM_WPNDTH_P_MASK) |
                         (((uint32_t)n_dead_time << PWM_WPNDTH_N_SHIFT) & PWM_WPNDTH_N_MASK));
}

/**
 * @brief Get one PWM group's P dead-time threshold.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_index PWM group index, 0 through 7.
 * @return P dead-time threshold field value.
 */
static inline uint32_t ll_pwm_get_p_dead_time(const pwm_regs_t *pwmx,
                                              const uint8_t group_index)
{
    return im_mmio_field_read_32((uintptr_t)&pwmx->wpndth[group_index],
                                 PWM_WPNDTH_P_MASK,
                                 PWM_WPNDTH_P_SHIFT);
}

/**
 * @brief Get one PWM group's N dead-time threshold.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_index PWM group index, 0 through 7.
 * @return N dead-time threshold field value.
 */
static inline uint32_t ll_pwm_get_n_dead_time(const pwm_regs_t *pwmx,
                                              const uint8_t group_index)
{
    return im_mmio_field_read_32((uintptr_t)&pwmx->wpndth[group_index],
                                 PWM_WPNDTH_N_MASK,
                                 PWM_WPNDTH_N_SHIFT);
}

/**
 * @brief Set one PWM group's ADC trigger thresholds.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_index PWM group index, 0 through 7.
 * @param threshold0 First ADC trigger threshold field value.
 * @param threshold1 Second ADC trigger threshold field value.
 * @note When both thresholds are used to trigger two ADC samples, the
 *       time/count interval between them must be greater than the debug signal
 *       hold time configured by ADC_DEBUG[31:16].
 */
static inline void ll_pwm_set_event_threshold(pwm_regs_t *pwmx,
                                              const uint8_t group_index,
                                              const uint16_t threshold0,
                                              const uint16_t threshold1)
{
    im_mmio_write_32((uintptr_t)&pwmx->tth[group_index],
                     (((uint32_t)threshold0 << PWM_TTH0_SHIFT) & PWM_TTH0_MASK) |
                         (((uint32_t)threshold1 << PWM_TTH1_SHIFT) & PWM_TTH1_MASK));
}

/**
 * @brief Get one PWM group's first ADC trigger threshold.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_index PWM group index, 0 through 7.
 * @return First ADC trigger threshold field value.
 */
static inline uint32_t ll_pwm_get_event_threshold0(const pwm_regs_t *pwmx,
                                                   const uint8_t group_index)
{
    return im_mmio_field_read_32((uintptr_t)&pwmx->tth[group_index],
                                 PWM_TTH0_MASK,
                                 PWM_TTH0_SHIFT);
}

/**
 * @brief Get one PWM group's second ADC trigger threshold.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_index PWM group index, 0 through 7.
 * @return Second ADC trigger threshold field value.
 */
static inline uint32_t ll_pwm_get_event_threshold1(const pwm_regs_t *pwmx,
                                                   const uint8_t group_index)
{
    return im_mmio_field_read_32((uintptr_t)&pwmx->tth[group_index],
                                 PWM_TTH1_MASK,
                                 PWM_TTH1_SHIFT);
}

/**
 * @brief Select one PWM group as an ADC trigger source.
 * @param pwmx Valid PWM controller register block pointer.
 * @param adc_trigger ADC trigger endpoint index, 0 through 3.
 * @param group_index PWM group index selected as the trigger source, 0 through 7.
 */
static inline void ll_pwm_set_adc_trigger_group(pwm_regs_t *pwmx,
                                                const uint8_t adc_trigger,
                                                const uint8_t group_index)
{
    im_mmio_field_write_32((uintptr_t)&pwmx->adc_sel_ch,
                           PWM_ADC_SEL_CH_MASK(adc_trigger),
                           PWM_ADC_SEL_CH_SHIFT(adc_trigger),
                           group_index);
}

/**
 * @brief Get the PWM group selected as one ADC trigger source.
 * @param pwmx Valid PWM controller register block pointer.
 * @param adc_trigger ADC trigger endpoint index, 0 through 3.
 * @return PWM group index selected as the trigger source.
 */
static inline uint32_t ll_pwm_get_adc_trigger_group(const pwm_regs_t *pwmx,
                                                    const uint8_t adc_trigger)
{
    return im_mmio_field_read_32((uintptr_t)&pwmx->adc_sel_ch,
                                 PWM_ADC_SEL_CH_MASK(adc_trigger),
                                 PWM_ADC_SEL_CH_SHIFT(adc_trigger));
}

/**
 * @brief Route one ADC trigger debug signal to a debug IO.
 * @param pwmx Valid PWM controller register block pointer.
 * @param adc_trigger ADC trigger endpoint index, 0 through 3.
 * @param debug_io ADC debug IO selector value, 0 through 3.
 * @note This function only programs the PWM debug route. Configure the
 *       selected debug IO pin mux separately: IO0 PA18, IO1 PA19, IO2 PA20,
 *       or IO3 PA21, all using GPIO_FUNC_3.
 */
static inline void ll_pwm_set_adc_debug_io(pwm_regs_t *pwmx,
                                           const uint8_t adc_trigger,
                                           const uint8_t debug_io)
{
    im_mmio_field_write_32((uintptr_t)&pwmx->adc_debug,
                           PWM_ADC_DEBUG_IO_MASK(adc_trigger),
                           PWM_ADC_DEBUG_IO_SHIFT(adc_trigger),
                           debug_io);
}

/**
 * @brief Get the debug IO selected for one ADC trigger.
 * @param pwmx Valid PWM controller register block pointer.
 * @param adc_trigger ADC trigger endpoint index, 0 through 3.
 * @return ADC debug IO selector value.
 */
static inline uint32_t ll_pwm_get_adc_debug_io(const pwm_regs_t *pwmx,
                                               const uint8_t adc_trigger)
{
    return im_mmio_field_read_32((uintptr_t)&pwmx->adc_debug,
                                 PWM_ADC_DEBUG_IO_MASK(adc_trigger),
                                 PWM_ADC_DEBUG_IO_SHIFT(adc_trigger));
}

/**
 * @brief Set the ADC debug signal hold count.
 * @param pwmx Valid PWM controller register block pointer.
 * @param hold_count ADC debug signal hold count field value.
 * @note This field applies to all four ADC trigger debug routes. When two ADC
 *       trigger thresholds are used, their time/count interval must be greater
 *       than the debug signal hold time configured by this field.
 */
static inline void ll_pwm_set_adc_debug_hold_count(pwm_regs_t *pwmx,
                                                   const uint16_t hold_count)
{
    im_mmio_field_write_32((uintptr_t)&pwmx->adc_debug,
                           PWM_ADC_DEBUG_HOLD_COUNT_MASK,
                           PWM_ADC_DEBUG_HOLD_COUNT_SHIFT,
                           hold_count);
}

/**
 * @brief Get the shared ADC debug signal hold count.
 * @param pwmx Valid PWM controller register block pointer.
 * @return ADC debug signal hold count field value.
 */
static inline uint32_t ll_pwm_get_adc_debug_hold_count(const pwm_regs_t *pwmx)
{
    return im_mmio_field_read_32((uintptr_t)&pwmx->adc_debug,
                                 PWM_ADC_DEBUG_HOLD_COUNT_MASK,
                                 PWM_ADC_DEBUG_HOLD_COUNT_SHIFT);
}

/**
 * @brief Check whether one PWM waveform counter is working.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_index PWM group index, 0 through 7.
 * @return true if the selected PWM counter is working, otherwise false.
 */
static inline bool ll_pwm_is_counter_working(const pwm_regs_t *pwmx, const uint8_t group_index)
{
    return im_mmio_read_bit_32((uintptr_t)&pwmx->work_st, group_index) != 0U;
}

/**
 * @brief Clear ADC trigger interrupt status bits by writing one.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_mask PWM group mask. bit0-bit7 map to group 0-7.
 */
static inline void ll_pwm_clear_adc_trigger_interrupt_status(pwm_regs_t *pwmx,
                                                             const uint32_t group_mask)
{
    im_mmio_write_32((uintptr_t)&pwmx->adc_trig_st,
                     group_mask & PWM_ADC_TRIG_ST_MASK_ALL);
}

/**
 * @brief Read the raw ADC trigger interrupt status register.
 * @param pwmx Valid PWM controller register block pointer.
 * @return Raw ADC trigger interrupt status group bitmap.
 */
static inline uint32_t ll_pwm_get_adc_trigger_interrupt_status_bits(const pwm_regs_t *pwmx)
{
    return im_mmio_read_32((uintptr_t)&pwmx->adc_trig_st) & PWM_ADC_TRIG_ST_MASK_ALL;
}

/**
 * @brief Check whether one PWM group ADC trigger interrupt is pending.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_index PWM group index, 0 through 7.
 * @return true if the selected ADC trigger interrupt is pending, otherwise false.
 */
static inline bool ll_pwm_is_adc_trigger_interrupt_pending(const pwm_regs_t *pwmx,
                                                           const uint8_t group_index)
{
    return im_mmio_read_bit_32((uintptr_t)&pwmx->adc_trig_st, group_index) != 0U;
}

/**
 * @brief Mask selected PWM group ADC trigger interrupts.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_mask PWM group mask. bit0-bit7 map to group 0-7.
 */
static inline void ll_pwm_adc_trigger_interrupt_mask(pwm_regs_t *pwmx, const uint32_t group_mask)
{
    im_mmio_set_bits_32((uintptr_t)&pwmx->adc_st_mask,
                        group_mask & PWM_ADCST_MASK_MASK_ALL);
}

/**
 * @brief Unmask selected PWM group ADC trigger interrupts.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_mask PWM group mask. bit0-bit7 map to group 0-7.
 */
static inline void ll_pwm_adc_trigger_interrupt_unmask(pwm_regs_t *pwmx, const uint32_t group_mask)
{
    im_mmio_clear_bits_32((uintptr_t)&pwmx->adc_st_mask,
                          group_mask & PWM_ADCST_MASK_MASK_ALL);
}

/**
 * @brief Read the raw ADC trigger interrupt mask register.
 * @param pwmx Valid PWM controller register block pointer.
 * @return Raw ADC trigger interrupt mask group bitmap. 0 means unmasked, 1 means masked.
 */
static inline uint32_t ll_pwm_get_adc_trigger_interrupt_mask_bits(const pwm_regs_t *pwmx)
{
    return im_mmio_read_32((uintptr_t)&pwmx->adc_st_mask) & PWM_ADCST_MASK_MASK_ALL;
}

/**
 * @brief Check whether one PWM group ADC trigger interrupt is masked.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_index PWM group index, 0 through 7.
 * @return true if the selected ADC trigger interrupt is masked, otherwise false.
 */
static inline bool ll_pwm_is_adc_trigger_interrupt_masked(const pwm_regs_t *pwmx,
                                                          const uint8_t group_index)
{
    return im_mmio_read_bit_32((uintptr_t)&pwmx->adc_st_mask, group_index) != 0U;
}

/**
 * @brief Set selected PWM group global control bits.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_mask PWM group mask to pause. bit0-bit7 map to group 0-7.
 */
static inline void ll_pwm_set_global(pwm_regs_t *pwmx, const uint32_t group_mask)
{
    im_mmio_set_bits_32((uintptr_t)&pwmx->global,
                        group_mask & PWM_GLOBAL_MASK_ALL);
}

/**
 * @brief Clear selected PWM group global control bits.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_mask PWM group mask to resume. bit0-bit7 map to group 0-7.
 */
static inline void ll_pwm_clear_global(pwm_regs_t *pwmx, const uint32_t group_mask)
{
    im_mmio_clear_bits_32((uintptr_t)&pwmx->global,
                          group_mask & PWM_GLOBAL_MASK_ALL);
}

/**
 * @brief Write the complete PWM global-control bitmap.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_mask Complete PWM global-control bitmap.
 * @note This overwrites PWM_GLOBAL; set bits pause the corresponding groups.
 */
static inline void ll_pwm_write_global_bits(pwm_regs_t *pwmx,
                                            const uint32_t group_mask)
{
    im_mmio_write_32((uintptr_t)&pwmx->global,
                     group_mask & PWM_GLOBAL_MASK_ALL);
}

/**
 * @brief Check whether one PWM group global control bit is set.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_index PWM group index, 0 through 7.
 * @return true if the selected group's global pause is enabled, otherwise false.
 */
static inline bool ll_pwm_is_global_set(const pwm_regs_t *pwmx, const uint8_t group_index)
{
    return im_mmio_read_bit_32((uintptr_t)&pwmx->global, group_index) != 0U;
}

/**
 * @brief Clear global interrupt status bits by writing one.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_mask PWM group mask. bit0-bit7 map to group 0-7.
 */
static inline void ll_pwm_clear_global_interrupt_status(pwm_regs_t *pwmx, const uint32_t group_mask)
{
    im_mmio_write_32((uintptr_t)&pwmx->global_int_status,
                     group_mask & PWM_GLOBAL_INT_MASK_ALL);
}

/**
 * @brief Read the raw global interrupt status register.
 * @param pwmx Valid PWM controller register block pointer.
 * @return Raw global interrupt status group bitmap.
 */
static inline uint32_t ll_pwm_get_global_interrupt_status_bits(const pwm_regs_t *pwmx)
{
    return im_mmio_read_32((uintptr_t)&pwmx->global_int_status) & PWM_GLOBAL_INT_MASK_ALL;
}

/**
 * @brief Check whether one PWM group global interrupt is pending.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_index PWM group index, 0 through 7.
 * @return true if the selected global interrupt is pending, otherwise false.
 */
static inline bool ll_pwm_is_global_interrupt_pending(const pwm_regs_t *pwmx,
                                                      const uint8_t group_index)
{
    return im_mmio_read_bit_32((uintptr_t)&pwmx->global_int_status, group_index) != 0U;
}

/**
 * @brief Mask selected PWM group global interrupts.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_mask PWM group mask. bit0-bit7 map to group 0-7.
 */
static inline void ll_pwm_global_interrupt_mask(pwm_regs_t *pwmx, const uint32_t group_mask)
{
    im_mmio_set_bits_32((uintptr_t)&pwmx->global_int_mask,
                        group_mask & PWM_GLOBAL_MASK_MASK_ALL);
}

/**
 * @brief Unmask selected PWM group global interrupts.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_mask PWM group mask. bit0-bit7 map to group 0-7.
 */
static inline void ll_pwm_global_interrupt_unmask(pwm_regs_t *pwmx, const uint32_t group_mask)
{
    im_mmio_clear_bits_32((uintptr_t)&pwmx->global_int_mask,
                          group_mask & PWM_GLOBAL_MASK_MASK_ALL);
}

/**
 * @brief Read the raw global interrupt mask register.
 * @param pwmx Valid PWM controller register block pointer.
 * @return Raw global interrupt mask group bitmap. 0 means unmasked, 1 means masked.
 */
static inline uint32_t ll_pwm_get_global_interrupt_mask_bits(const pwm_regs_t *pwmx)
{
    return im_mmio_read_32((uintptr_t)&pwmx->global_int_mask) & PWM_GLOBAL_MASK_MASK_ALL;
}

/**
 * @brief Check whether one PWM group global interrupt is masked.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_index PWM group index, 0 through 7.
 * @return true if the selected global interrupt is masked, otherwise false.
 */
static inline bool ll_pwm_is_global_interrupt_masked(const pwm_regs_t *pwmx,
                                                     const uint8_t group_index)
{
    return im_mmio_read_bit_32((uintptr_t)&pwmx->global_int_mask, group_index) != 0U;
}

/**
 * @brief Set one PWM group's fail enable mode.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_index PWM group index, 0 through 7.
 * @param mode Fail enable mode field value.
 */
static inline void ll_pwm_set_fail_enable_mode(pwm_regs_t *pwmx,
                                               const uint8_t group_index,
                                               const uint8_t mode)
{
    im_mmio_field_write_32((uintptr_t)&pwmx->fen,
                           PWM_FEN_MASK(group_index),
                           PWM_FEN_SHIFT(group_index),
                           mode);
}

/**
 * @brief Get one PWM group's fail enable mode.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_index PWM group index, 0 through 7.
 * @return Fail enable mode field value.
 */
static inline uint32_t ll_pwm_get_fail_enable_mode(const pwm_regs_t *pwmx,
                                                   const uint8_t group_index)
{
    return im_mmio_field_read_32((uintptr_t)&pwmx->fen,
                                 PWM_FEN_MASK(group_index),
                                 PWM_FEN_SHIFT(group_index));
}

/**
 * @brief Set one PWM group's fail source selection.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_index PWM group index, 0 through 7.
 * @param source Two-bit FSEL field value: bit0 selects IO fail source 0 or 1,
 *               and bit1 selects ADC fail source 0 or 1.
 */
static inline void ll_pwm_set_fail_source(pwm_regs_t *pwmx,
                                          const uint8_t group_index,
                                          const uint8_t source)
{
    im_mmio_field_write_32((uintptr_t)&pwmx->fsel,
                           PWM_FSEL_MASK(group_index),
                           PWM_FSEL_SHIFT(group_index),
                           source);
}

/**
 * @brief Get one PWM group's fail source selection.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_index PWM group index, 0 through 7.
 * @return Two-bit FSEL field value.
 */
static inline uint32_t ll_pwm_get_fail_source(const pwm_regs_t *pwmx,
                                              const uint8_t group_index)
{
    return im_mmio_field_read_32((uintptr_t)&pwmx->fsel,
                                 PWM_FSEL_MASK(group_index),
                                 PWM_FSEL_SHIFT(group_index));
}

/**
 * @brief Set one PWM group's IO fail valid level.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_index PWM group index, 0 through 7.
 * @param valid_level IO fail valid level. 0 means active low, 1 means active high.
 */
static inline void ll_pwm_set_fail_io_valid_level(pwm_regs_t *pwmx,
                                                  const uint8_t group_index,
                                                  const uint8_t valid_level)
{
    im_mmio_field_write_32((uintptr_t)&pwmx->fval,
                           PWM_FVAL_MASK(group_index),
                           PWM_FVAL_SHIFT(group_index),
                           valid_level);
}

/**
 * @brief Get one PWM group's IO fail valid level.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_index PWM group index, 0 through 7.
 * @return IO fail valid level. 0 means active low, 1 means active high.
 */
static inline uint32_t ll_pwm_get_fail_io_valid_level(const pwm_regs_t *pwmx,
                                                      const uint8_t group_index)
{
    return im_mmio_field_read_32((uintptr_t)&pwmx->fval,
                                 PWM_FVAL_MASK(group_index),
                                 PWM_FVAL_SHIFT(group_index));
}

/**
 * @brief Set one PWM group's P fail default output level.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_index PWM group index, 0 through 7.
 * @param level P fail default output level bit value.
 */
static inline void ll_pwm_set_p_fail_default_output(pwm_regs_t *pwmx,
                                                    const uint8_t group_index,
                                                    const uint8_t level)
{
    im_mmio_field_write_32((uintptr_t)&pwmx->fdefault,
                           PWM_FDEFAULT_P_MASK(group_index),
                           PWM_FDEFAULT_P_SHIFT(group_index),
                           level);
}

/**
 * @brief Set one PWM group's N fail default output level.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_index PWM group index, 0 through 7.
 * @param level N fail default output level bit value.
 */
static inline void ll_pwm_set_n_fail_default_output(pwm_regs_t *pwmx,
                                                    const uint8_t group_index,
                                                    const uint8_t level)
{
    im_mmio_field_write_32((uintptr_t)&pwmx->fdefault,
                           PWM_FDEFAULT_N_MASK(group_index),
                           PWM_FDEFAULT_N_SHIFT(group_index),
                           level);
}

/**
 * @brief Set one PWM group's P/N fail default output levels.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_index PWM group index, 0 through 7.
 * @param level Encoded P/N fail default output level field value.
 */
static inline void ll_pwm_set_fail_default_output(pwm_regs_t *pwmx,
                                                  const uint8_t group_index,
                                                  const uint8_t level)
{
    im_mmio_field_write_32((uintptr_t)&pwmx->fdefault,
                           PWM_FDEFAULT_MASK(group_index),
                           PWM_FDEFAULT_SHIFT(group_index),
                           level);
}

/**
 * @brief Get one PWM group's P fail default output level.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_index PWM group index, 0 through 7.
 * @return P fail default output level bit value.
 */
static inline uint32_t ll_pwm_get_p_fail_default_output(const pwm_regs_t *pwmx,
                                                        const uint8_t group_index)
{
    return im_mmio_field_read_32((uintptr_t)&pwmx->fdefault,
                                 PWM_FDEFAULT_P_MASK(group_index),
                                 PWM_FDEFAULT_P_SHIFT(group_index));
}

/**
 * @brief Get one PWM group's N fail default output level.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_index PWM group index, 0 through 7.
 * @return N fail default output level bit value.
 */
static inline uint32_t ll_pwm_get_n_fail_default_output(const pwm_regs_t *pwmx,
                                                        const uint8_t group_index)
{
    return im_mmio_field_read_32((uintptr_t)&pwmx->fdefault,
                                 PWM_FDEFAULT_N_MASK(group_index),
                                 PWM_FDEFAULT_N_SHIFT(group_index));
}

/**
 * @brief Set one PWM group's IO fail filter divider.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_index PWM group index, 0 through 7.
 * @param div IO fail filter divider field value.
 */
static inline void ll_pwm_set_fail_io_filter_div(pwm_regs_t *pwmx,
                                                 const uint8_t group_index,
                                                 const uint8_t div)
{
    im_mmio_write_32((uintptr_t)&pwmx->fcdiv[group_index],
                     ((uint32_t)div << PWM_FCDIV_SHIFT) & PWM_FCDIV_MASK);
}

/**
 * @brief Get one PWM group's IO fail filter divider.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_index PWM group index, 0 through 7.
 * @return IO fail filter divider field value.
 */
static inline uint32_t ll_pwm_get_fail_io_filter_div(const pwm_regs_t *pwmx,
                                                     const uint8_t group_index)
{
    return im_mmio_field_read_32((uintptr_t)&pwmx->fcdiv[group_index],
                                 PWM_FCDIV_MASK,
                                 PWM_FCDIV_SHIFT);
}

/**
 * @brief Clear fail status bits by writing one.
 * @param pwmx Valid PWM controller register block pointer.
 * @param status_bits Raw 16-bit fail status bitmap to clear. Within each
 *        group's two-bit field, bit0 is IO fail and bit1 is ADC fail.
 */
static inline void ll_pwm_clear_fail_status_bits(pwm_regs_t *pwmx, const uint16_t status_bits)
{
    im_mmio_write_32((uintptr_t)&pwmx->fst,
                     status_bits & PWM_FST_MASK_ALL);
}

/**
 * @brief Read the raw fail status register.
 * @param pwmx Valid PWM controller register block pointer.
 * @return Raw 16-bit fail status bitmap. Each group owns one two-bit field.
 */
static inline uint32_t ll_pwm_get_fail_status_bits(const pwm_regs_t *pwmx)
{
    return im_mmio_read_32((uintptr_t)&pwmx->fst) & PWM_FST_MASK_ALL;
}

/**
 * @brief Clear one PWM group's fail status bits by writing one.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_index PWM group index, 0 through 7.
 * @param fail_bits Two-bit FAILn bits to clear. bit0 is IO fail and bit1 is ADC fail.
 */
static inline void ll_pwm_clear_fail_status(pwm_regs_t *pwmx,
                                            const uint8_t group_index,
                                            const uint8_t fail_bits)
{
    im_mmio_write_32((uintptr_t)&pwmx->fst,
                     (fail_bits << PWM_FST_SHIFT(group_index)) &
                         PWM_FST_MASK(group_index));
}

/**
 * @brief Get one PWM group's fail status.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_index PWM group index, 0 through 7.
 * @return Two-bit FAILn field value. bit0 is IO fail, and bit1 is ADC fail.
 */
static inline uint32_t ll_pwm_get_fail_status(const pwm_regs_t *pwmx,
                                              const uint8_t group_index)
{
    return im_mmio_field_read_32((uintptr_t)&pwmx->fst,
                                 PWM_FST_MASK(group_index),
                                 PWM_FST_SHIFT(group_index));
}

/**
 * @brief Mask one PWM group's fail interrupts.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_index PWM group index, 0 through 7.
 * @param fail_bits Two-bit FST_MASKn bits to mask. bit0 is IO fail interrupt
 *                  and bit1 is ADC fail interrupt.
 */
static inline void ll_pwm_fail_interrupt_mask(pwm_regs_t *pwmx,
                                              const uint8_t group_index,
                                              const uint8_t fail_bits)
{
    im_mmio_set_bits_32((uintptr_t)&pwmx->fst_mask,
                        (fail_bits << PWM_FST_MASK_SHIFT(group_index)) &
                            PWM_FST_MASK_MASK(group_index));
}

/**
 * @brief Unmask one PWM group's fail interrupts.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_index PWM group index, 0 through 7.
 * @param fail_bits Two-bit FST_MASKn bits to unmask. bit0 is IO fail interrupt
 *                  and bit1 is ADC fail interrupt.
 */
static inline void ll_pwm_fail_interrupt_unmask(pwm_regs_t *pwmx,
                                                const uint8_t group_index,
                                                const uint8_t fail_bits)
{
    im_mmio_clear_bits_32((uintptr_t)&pwmx->fst_mask,
                          (fail_bits << PWM_FST_MASK_SHIFT(group_index)) &
                              PWM_FST_MASK_MASK(group_index));
}

/**
 * @brief Get one PWM group's fail interrupt mask.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_index PWM group index, 0 through 7.
 * @return Two-bit FST_MASKn field value. bit0 is IO fail, and bit1 is ADC fail.
 *         For each returned bit, 0 means unmasked and 1 means masked.
 */
static inline uint32_t ll_pwm_get_fail_interrupt_mask(const pwm_regs_t *pwmx,
                                                      const uint8_t group_index)
{
    return im_mmio_field_read_32((uintptr_t)&pwmx->fst_mask,
                                 PWM_FST_MASK_MASK(group_index),
                                 PWM_FST_MASK_SHIFT(group_index));
}

/**
 * @brief Read the raw fail interrupt mask register.
 * @param pwmx Valid PWM controller register block pointer.
 * @return Raw 16-bit fail interrupt mask bitmap. 0 means unmasked, 1 means masked.
 */
static inline uint32_t ll_pwm_get_fail_interrupt_mask_bits(const pwm_regs_t *pwmx)
{
    return im_mmio_read_32((uintptr_t)&pwmx->fst_mask) & PWM_FST_MASK_MASK_ALL;
}

/**
 * @brief Read one PWM group's current counter.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_index PWM group index, 0 through 7.
 * @return Current 17-bit PWM counter value.
 */
static inline uint32_t ll_pwm_get_counter(const pwm_regs_t *pwmx, const uint8_t group_index)
{
    return im_mmio_field_read_32((uintptr_t)&pwmx->cnt[group_index],
                                 PWM_CNT_MASK,
                                 PWM_CNT_SHIFT);
}

/**
 * @brief Clear update interrupt status bits by writing one.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_mask PWM group mask. bit0-bit7 map to group 0-7.
 */
static inline void ll_pwm_clear_update_interrupt_status(pwm_regs_t *pwmx, const uint32_t group_mask)
{
    im_mmio_write_32((uintptr_t)&pwmx->update_int_status,
                     group_mask & PWM_UPDATE_INT_MASK_ALL);
}

/**
 * @brief Read the raw update interrupt status register.
 * @param pwmx Valid PWM controller register block pointer.
 * @return Raw update interrupt status group bitmap.
 */
static inline uint32_t ll_pwm_get_update_interrupt_status_bits(const pwm_regs_t *pwmx)
{
    return im_mmio_read_32((uintptr_t)&pwmx->update_int_status) &
           PWM_UPDATE_INT_MASK_ALL;
}

/**
 * @brief Check whether one PWM group update interrupt is pending.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_index PWM group index, 0 through 7.
 * @return true if the selected update interrupt is pending, otherwise false.
 */
static inline bool ll_pwm_is_update_interrupt_pending(const pwm_regs_t *pwmx,
                                                      const uint8_t group_index)
{
    return im_mmio_read_bit_32((uintptr_t)&pwmx->update_int_status, group_index) != 0U;
}

/**
 * @brief Mask selected PWM group update interrupts.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_mask PWM group mask. bit0-bit7 map to group 0-7.
 */
static inline void ll_pwm_update_interrupt_mask(pwm_regs_t *pwmx, const uint32_t group_mask)
{
    im_mmio_set_bits_32((uintptr_t)&pwmx->update_int_mask,
                        group_mask & PWM_UPDATE_MASK_MASK_ALL);
}

/**
 * @brief Unmask selected PWM group update interrupts.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_mask PWM group mask. bit0-bit7 map to group 0-7.
 */
static inline void ll_pwm_update_interrupt_unmask(pwm_regs_t *pwmx, const uint32_t group_mask)
{
    im_mmio_clear_bits_32((uintptr_t)&pwmx->update_int_mask,
                          group_mask & PWM_UPDATE_MASK_MASK_ALL);
}

/**
 * @brief Read the raw update interrupt mask register.
 * @param pwmx Valid PWM controller register block pointer.
 * @return Raw update interrupt mask group bitmap. 0 means unmasked, 1 means masked.
 */
static inline uint32_t ll_pwm_get_update_interrupt_mask_bits(const pwm_regs_t *pwmx)
{
    return im_mmio_read_32((uintptr_t)&pwmx->update_int_mask) &
           PWM_UPDATE_MASK_MASK_ALL;
}

/**
 * @brief Check whether one PWM group update interrupt is masked.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_index PWM group index, 0 through 7.
 * @return true if the selected update interrupt is masked, otherwise false.
 */
static inline bool ll_pwm_is_update_interrupt_masked(const pwm_regs_t *pwmx,
                                                     const uint8_t group_index)
{
    return im_mmio_read_bit_32((uintptr_t)&pwmx->update_int_mask, group_index) != 0U;
}

/**
 * @brief Set one PWM group's update interrupt period count field.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_index PWM group index, 0 through 7.
 * @param count IRQ_CNTn field value, 0 through 0x1FFFF. The update interrupt
 *              triggers after (count + 1) completed PWM periods.
 */
static inline void ll_pwm_set_update_irq_count(pwm_regs_t *pwmx,
                                               const uint8_t group_index,
                                               const uint32_t count)
{
    im_mmio_write_32((uintptr_t)&pwmx->irq_cnt[group_index],
                     (count << PWM_IRQ_CNT_SHIFT) & PWM_IRQ_CNT_MASK);
}

/**
 * @brief Get one PWM group's update interrupt period count field.
 * @param pwmx Valid PWM controller register block pointer.
 * @param group_index PWM group index, 0 through 7.
 * @return IRQ_CNTn field value, 0 through 0x1FFFF. Add 1 to get the number of
 *         completed PWM periods between update interrupts.
 */
static inline uint32_t ll_pwm_get_update_irq_count(const pwm_regs_t *pwmx,
                                                   const uint8_t group_index)
{
    return im_mmio_field_read_32((uintptr_t)&pwmx->irq_cnt[group_index],
                                 PWM_IRQ_CNT_MASK,
                                 PWM_IRQ_CNT_SHIFT);
}

/**
 * @brief Trigger PWM software reset.
 * @param pwmx Valid PWM controller register block pointer.
 * @note SOFT_RESET bit0 is active low and is automatically restored by hardware.
 */
static inline void ll_pwm_soft_reset(pwm_regs_t *pwmx)
{
    im_mmio_write_32((uintptr_t)&pwmx->soft_reset,
                     PWM_SOFT_RESET_TRIGGER_VALUE);
}

/**
 * @brief Read PWM software reset control bit.
 * @param pwmx Valid PWM controller register block pointer.
 * @return SOFT_RESET bit0 value. 0 indicates reset is requested, and 1
 *         indicates the reset request has been cleared by hardware.
 */
static inline uint32_t ll_pwm_get_soft_reset(const pwm_regs_t *pwmx)
{
    return im_mmio_field_read_32((uintptr_t)&pwmx->soft_reset,
                                 PWM_SOFT_RESET_MASK,
                                 PWM_SOFT_RESET_SHIFT);
}

/**
 * @brief Read PWM software reset status.
 * @param pwmx Valid PWM controller register block pointer.
 * @return SOFT_RESET_STATUS bit0 value. 0 indicates software reset happened,
 *         and 1 indicates no uncleared software reset status.
 */
static inline uint32_t ll_pwm_get_soft_reset_status(const pwm_regs_t *pwmx)
{
    return im_mmio_field_read_32((uintptr_t)&pwmx->soft_reset_st,
                                 PWM_SOFT_RESET_STATUS_MASK,
                                 PWM_SOFT_RESET_STATUS_SHIFT);
}

/**
 * @brief Clear PWM software reset status.
 * @param pwmx Valid PWM controller register block pointer.
 */
static inline void ll_pwm_clear_soft_reset_status(pwm_regs_t *pwmx)
{
    im_mmio_write_32((uintptr_t)&pwmx->soft_reset_st,
                     (1U << PWM_SOFT_RESET_STATUS_SHIFT) &
                         PWM_SOFT_RESET_STATUS_MASK);
}

#ifdef __cplusplus
}
#endif

#endif /* LL_PWM_H */
