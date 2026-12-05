/**
 * @file ll_gpio.h
 * @brief Inline low-level helpers for the G32S10 GPIO register block.
 */
#ifndef LL_GPIO_H
#define LL_GPIO_H

#include "gpio_regs.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Check whether a pointer refers to a supported GPIO port.
 * @param gpiox GPIO register block pointer.
 * @return true when @p gpiox is a known GPIO instance, otherwise false.
 */
static inline bool ll_gpio_is_instance(const gpio_regs_t *gpiox)
{
    return (gpiox == GPIOA) ||
           (gpiox == GPIOB) ||
           (gpiox == GPIOC) ||
           (gpiox == GPIOD) ||
           (gpiox == GPIOE);
}

/**
 * @brief Check whether a GPIO pin mask is non-empty.
 * @param pin_mask GPIO pin bitmask.
 * @return true when at least one pin bit is set, otherwise false.
 */
static inline bool ll_gpio_is_pin_mask_valid(uint32_t pin_mask)
{
    return pin_mask != 0U;
}

/**
 * @brief Check whether a GPIO pin mask selects exactly one pin.
 * @param pin_mask GPIO pin bitmask.
 * @return true when @p pin_mask has exactly one bit set, otherwise false.
 */
static inline bool ll_gpio_is_single_pin_mask(uint32_t pin_mask)
{
    return ll_gpio_is_pin_mask_valid(pin_mask) &&
           ((pin_mask & (pin_mask - 1U)) == 0U);
}

/**
 * @brief Convert a pin index to a GPIO pin bitmask.
 * @param pin_index Zero-based pin index within one GPIO port.
 * @return Pin mask for @p pin_index, or 0 when the index is out of range.
 */
static inline uint32_t ll_gpio_pin_mask_from_index(uint32_t pin_index)
{
    return pin_index < GPIO_PIN_COUNT ? ((uint32_t)1U << pin_index) : 0U;
}

/**
 * @brief Enable GPIO shadow update mode for one port.
 * @param gpiox GPIO register block pointer.
 */
static inline void ll_gpio_enable_shadow(gpio_regs_t *gpiox)
{
    gpiox->shadow_enable = GPIO_SHADOW_TRIGGER_VALUE;
}

/**
 * @brief Disable GPIO shadow update mode for one port.
 * @param gpiox GPIO register block pointer.
 */
static inline void ll_gpio_disable_shadow(gpio_regs_t *gpiox)
{
    gpiox->shadow_disable = GPIO_SHADOW_TRIGGER_VALUE;
}

/**
 * @brief Apply pending GPIO shadow register changes.
 * @param gpiox GPIO register block pointer.
 */
static inline void ll_gpio_trigger_shadow_update(gpio_regs_t *gpiox)
{
    gpiox->shadow_update = GPIO_SHADOW_TRIGGER_VALUE;
}

/**
 * @brief Select interrupt function for selected pins.
 * @param gpiox GPIO register block pointer.
 * @param pin_mask GPIO pin bitmask.
 */
static inline void ll_gpio_enable_interrupt_select(gpio_regs_t *gpiox,
                                                   uint32_t pin_mask)
{
    gpiox->interrupt_select_set = pin_mask;
}

/**
 * @brief Clear interrupt function selection for selected pins.
 * @param gpiox GPIO register block pointer.
 * @param pin_mask GPIO pin bitmask.
 */
static inline void ll_gpio_disable_interrupt_select(gpio_regs_t *gpiox,
                                                    uint32_t pin_mask)
{
    gpiox->interrupt_select_clear = pin_mask;
}

/**
 * @brief Set mask/function bits for selected pins.
 * @param gpiox GPIO register block pointer.
 * @param pin_mask GPIO pin bitmask.
 */
static inline void ll_gpio_set_pin_mask(gpio_regs_t *gpiox, uint32_t pin_mask)
{
    gpiox->mask_set = pin_mask;
}

/**
 * @brief Clear mask/function bits for selected pins.
 * @param gpiox GPIO register block pointer.
 * @param pin_mask GPIO pin bitmask.
 */
static inline void ll_gpio_clear_pin_mask(gpio_regs_t *gpiox, uint32_t pin_mask)
{
    gpiox->mask_clear = pin_mask;
}

/**
 * @brief Set pattern bit 1 for selected pins.
 * @param gpiox GPIO register block pointer.
 * @param pin_mask GPIO pin bitmask.
 */
static inline void ll_gpio_set_pattern_1(gpio_regs_t *gpiox, uint32_t pin_mask)
{
    gpiox->pattern_1_set = pin_mask;
}

/**
 * @brief Clear pattern bit 1 for selected pins.
 * @param gpiox GPIO register block pointer.
 * @param pin_mask GPIO pin bitmask.
 */
static inline void ll_gpio_clear_pattern_1(gpio_regs_t *gpiox, uint32_t pin_mask)
{
    gpiox->pattern_1_clear = pin_mask;
}

/**
 * @brief Set pattern bit 0 for selected pins.
 * @param gpiox GPIO register block pointer.
 * @param pin_mask GPIO pin bitmask.
 */
static inline void ll_gpio_set_pattern_0(gpio_regs_t *gpiox, uint32_t pin_mask)
{
    gpiox->pattern_0_set = pin_mask;
}

/**
 * @brief Clear pattern bit 0 for selected pins.
 * @param gpiox GPIO register block pointer.
 * @param pin_mask GPIO pin bitmask.
 */
static inline void ll_gpio_clear_pattern_0(gpio_regs_t *gpiox, uint32_t pin_mask)
{
    gpiox->pattern_0_clear = pin_mask;
}

/**
 * @brief Drive selected output pins high.
 * @param gpiox GPIO register block pointer.
 * @param pin_mask GPIO pin bitmask.
 */
static inline void ll_gpio_write_high(gpio_regs_t *gpiox, uint32_t pin_mask)
{
    gpiox->pattern_0_set = pin_mask;
}

/**
 * @brief Drive selected output pins low.
 * @param gpiox GPIO register block pointer.
 * @param pin_mask GPIO pin bitmask.
 */
static inline void ll_gpio_write_low(gpio_regs_t *gpiox, uint32_t pin_mask)
{
    gpiox->pattern_0_clear = pin_mask;
}

/**
 * @brief Read sampled input levels for one GPIO port.
 * @param gpiox GPIO register block pointer.
 * @return Current pin sample bits.
 */
static inline uint32_t ll_gpio_read_input_port(const gpio_regs_t *gpiox)
{
    return gpiox->pin;
}

/**
 * @brief Enable pull-up for selected pins.
 * @param gpiox GPIO register block pointer.
 * @param pin_mask GPIO pin bitmask.
 */
static inline void ll_gpio_enable_pull_up(gpio_regs_t *gpiox, uint32_t pin_mask)
{
    gpiox->pull_up_set = pin_mask;
}

/**
 * @brief Disable pull-up for selected pins.
 * @param gpiox GPIO register block pointer.
 * @param pin_mask GPIO pin bitmask.
 */
static inline void ll_gpio_disable_pull_up(gpio_regs_t *gpiox, uint32_t pin_mask)
{
    gpiox->pull_up_clear = pin_mask;
}

/**
 * @brief Enable pull-down for selected pins.
 * @param gpiox GPIO register block pointer.
 * @param pin_mask GPIO pin bitmask.
 */
static inline void ll_gpio_enable_pull_down(gpio_regs_t *gpiox, uint32_t pin_mask)
{
    gpiox->pull_down_set = pin_mask;
}

/**
 * @brief Disable pull-down for selected pins.
 * @param gpiox GPIO register block pointer.
 * @param pin_mask GPIO pin bitmask.
 */
static inline void ll_gpio_disable_pull_down(gpio_regs_t *gpiox, uint32_t pin_mask)
{
    gpiox->pull_down_clear = pin_mask;
}

/**
 * @brief Set drive-strength bit 0 for selected pins.
 * @param gpiox GPIO register block pointer.
 * @param pin_mask GPIO pin bitmask.
 */
static inline void ll_gpio_enable_drive_strength_bit_0(gpio_regs_t *gpiox,
                                                       uint32_t pin_mask)
{
    gpiox->drive_strength_bit_0_set = pin_mask;
}

/**
 * @brief Clear drive-strength bit 0 for selected pins.
 * @param gpiox GPIO register block pointer.
 * @param pin_mask GPIO pin bitmask.
 */
static inline void ll_gpio_disable_drive_strength_bit_0(gpio_regs_t *gpiox,
                                                        uint32_t pin_mask)
{
    gpiox->drive_strength_bit_0_clear = pin_mask;
}

/**
 * @brief Set drive-strength bit 1 for selected pins.
 * @param gpiox GPIO register block pointer.
 * @param pin_mask GPIO pin bitmask.
 */
static inline void ll_gpio_enable_drive_strength_bit_1(gpio_regs_t *gpiox,
                                                       uint32_t pin_mask)
{
    gpiox->drive_strength_bit_1_set = pin_mask;
}

/**
 * @brief Clear drive-strength bit 1 for selected pins.
 * @param gpiox GPIO register block pointer.
 * @param pin_mask GPIO pin bitmask.
 */
static inline void ll_gpio_disable_drive_strength_bit_1(gpio_regs_t *gpiox,
                                                        uint32_t pin_mask)
{
    gpiox->drive_strength_bit_1_clear = pin_mask;
}

/**
 * @brief Select fast slew rate for selected pins.
 * @param gpiox GPIO register block pointer.
 * @param pin_mask GPIO pin bitmask.
 */
static inline void ll_gpio_set_slew_rate_fast(gpio_regs_t *gpiox,
                                              uint32_t pin_mask)
{
    gpiox->slew_rate_set = pin_mask;
}

/**
 * @brief Select slow slew rate for selected pins.
 * @param gpiox GPIO register block pointer.
 * @param pin_mask GPIO pin bitmask.
 */
static inline void ll_gpio_set_slew_rate_slow(gpio_regs_t *gpiox,
                                              uint32_t pin_mask)
{
    gpiox->slew_rate_clear = pin_mask;
}

/**
 * @brief Enable Schmitt trigger for selected pins.
 * @param gpiox GPIO register block pointer.
 * @param pin_mask GPIO pin bitmask.
 */
static inline void ll_gpio_enable_schmitt(gpio_regs_t *gpiox, uint32_t pin_mask)
{
    gpiox->schmitt_set = pin_mask;
}

/**
 * @brief Disable Schmitt trigger for selected pins.
 * @param gpiox GPIO register block pointer.
 * @param pin_mask GPIO pin bitmask.
 */
static inline void ll_gpio_disable_schmitt(gpio_regs_t *gpiox, uint32_t pin_mask)
{
    gpiox->schmitt_clear = pin_mask;
}

/**
 * @brief Clear pending interrupt flags for selected pins.
 * @param gpiox GPIO register block pointer.
 * @param pin_mask GPIO pin bitmask.
 */
static inline void ll_gpio_clear_interrupt_flag(gpio_regs_t *gpiox,
                                                uint32_t pin_mask)
{
    gpiox->interrupt_flag_clear = pin_mask;
}

/**
 * @brief Read interrupt selection bits for one GPIO port.
 * @param gpiox GPIO register block pointer.
 * @return Interrupt selection bits.
 */
static inline uint32_t ll_gpio_get_interrupt_select(const gpio_regs_t *gpiox)
{
    return gpiox->interrupt_select;
}

/**
 * @brief Read pending interrupt flags for one GPIO port.
 * @param gpiox GPIO register block pointer.
 * @return Pending interrupt flag bits.
 */
static inline uint32_t ll_gpio_get_interrupt_flags(const gpio_regs_t *gpiox)
{
    return gpiox->interrupt_flag;
}

/**
 * @brief Read mask/function bits for one GPIO port.
 * @param gpiox GPIO register block pointer.
 * @return Mask/function bits.
 */
static inline uint32_t ll_gpio_get_pin_mask_bits(const gpio_regs_t *gpiox)
{
    return gpiox->mask;
}

/**
 * @brief Read pattern bit 1 state for one GPIO port.
 * @param gpiox GPIO register block pointer.
 * @return Pattern bit 1 state bits.
 */
static inline uint32_t ll_gpio_get_pattern_1_bits(const gpio_regs_t *gpiox)
{
    return gpiox->pattern_1;
}

/**
 * @brief Read pattern bit 0 state for one GPIO port.
 * @param gpiox GPIO register block pointer.
 * @return Pattern bit 0 state bits.
 */
static inline uint32_t ll_gpio_get_pattern_0_bits(const gpio_regs_t *gpiox)
{
    return gpiox->pattern_0;
}

/**
 * @brief Read interrupt mask bits for one GPIO port.
 * @param gpiox GPIO register block pointer.
 * @return Interrupt mask bits.
 */
static inline uint32_t ll_gpio_get_interrupt_mask(const gpio_regs_t *gpiox)
{
    return gpiox->mask;
}

/**
 * @brief Read pull-up enable bits for one GPIO port.
 * @param gpiox GPIO register block pointer.
 * @return Pull-up enable bits.
 */
static inline uint32_t ll_gpio_get_pull_up_bits(const gpio_regs_t *gpiox)
{
    return gpiox->pull_up;
}

/**
 * @brief Read pull-down enable bits for one GPIO port.
 * @param gpiox GPIO register block pointer.
 * @return Pull-down enable bits.
 */
static inline uint32_t ll_gpio_get_pull_down_bits(const gpio_regs_t *gpiox)
{
    return gpiox->pull_down;
}

/**
 * @brief Read drive-strength bit 0 state for one GPIO port.
 * @param gpiox GPIO register block pointer.
 * @return Drive-strength bit 0 state bits.
 */
static inline uint32_t ll_gpio_get_drive_strength_bit_0_bits(const gpio_regs_t *gpiox)
{
    return gpiox->drive_strength_bit_0;
}

/**
 * @brief Read drive-strength bit 1 state for one GPIO port.
 * @param gpiox GPIO register block pointer.
 * @return Drive-strength bit 1 state bits.
 */
static inline uint32_t ll_gpio_get_drive_strength_bit_1_bits(const gpio_regs_t *gpiox)
{
    return gpiox->drive_strength_bit_1;
}

/**
 * @brief Read slew-rate state bits for one GPIO port.
 * @param gpiox GPIO register block pointer.
 * @return Slew-rate state bits.
 */
static inline uint32_t ll_gpio_get_slew_rate_bits(const gpio_regs_t *gpiox)
{
    return gpiox->slew_rate;
}

/**
 * @brief Read Schmitt trigger enable bits for one GPIO port.
 * @param gpiox GPIO register block pointer.
 * @return Schmitt trigger enable bits.
 */
static inline uint32_t ll_gpio_get_schmitt_bits(const gpio_regs_t *gpiox)
{
    return gpiox->schmitt;
}

#ifdef __cplusplus
}
#endif

#endif /* LL_GPIO_H */
