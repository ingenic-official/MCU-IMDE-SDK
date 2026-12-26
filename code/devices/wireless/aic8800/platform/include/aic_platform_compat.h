/**
 * @file aic_platform_compat.h
 * @brief Platform compatibility header for AIC8800 driver.
 *
 */
#ifndef AIC_PLATFORM_COMPAT_H
#define AIC_PLATFORM_COMPAT_H

#include <stdint.h>
#include <stddef.h>
#include <stdio.h>

#include "im_error.h"
#include "im_log.h"
#include <os/thread.h>           /* os_msleep() */

#include "hal_gpio.h"
#include <base.h>               /* GPIOx_BASE */

#ifdef __cplusplus
extern "C" {
#endif

/* --------------------------------------------------------------------------
 *  GPIO number → (gpiox, pin_mask) conversion
 * -------------------------------------------------------------------------- */

/** Maximum GPIO number supported by the compat layer. */
#define AIC_COMPAT_GPIO_MAX  159

/**
 * @brief Get the GPIO port base pointer for a given GPIO number.
 *
 *   GPIO0–31   → GPIOA (0x10020000)
 *   GPIO32–63  → GPIOB (0x10021000)
 *   GPIO64–95  → GPIOC (0x10022000)
 *   GPIO96–127 → GPIOD (0x100C3000)
 *   GPIO128–159→ GPIOE (0x10024000)
 *
 * @param gpio  GPIO number (0–159).
 * @return GPIO port register pointer, or NULL if out of range.
 */
static inline gpio_regs_t *aic_compat_gpio_port(int gpio)
{
    if ((gpio >= 0) && (gpio < 32)) {
        return (gpio_regs_t *)(uintptr_t)GPIOA_BASE;
    } else if ((gpio >= 32) && (gpio < 64)) {
        return (gpio_regs_t *)(uintptr_t)GPIOB_BASE;
    } else if ((gpio >= 64) && (gpio < 96)) {
        return (gpio_regs_t *)(uintptr_t)GPIOC_BASE;
    } else if ((gpio >= 96) && (gpio < 128)) {
        return (gpio_regs_t *)(uintptr_t)GPIOD_BASE;
    } else if ((gpio >= 128) && (gpio < 160)) {
        return (gpio_regs_t *)(uintptr_t)GPIOE_BASE;
    }
    return NULL;
}

/**
 * @brief Get the pin bitmask for a given GPIO number.
 * @param gpio  GPIO number.
 * @return Single-pin bitmask.
 */
static inline uint32_t aic_compat_gpio_pin_mask(int gpio)
{
    return (uint32_t)(1U << (gpio % 32));
}

/* --------------------------------------------------------------------------
 *  GPIO pin type emulation
 * -------------------------------------------------------------------------- */

/**
 * @brief Emulated gpio_pin structure.
 *
 * The original code used:
 *   static struct gpio_pin pin = { GPIO_PD(0), 0 };
 *   gpio_pin_request(pin, "name");
 *
 * The second field (enable_level) was the active level; it is retained
 * for ABI compatibility but is unused by the proj compat layer.
 */
struct gpio_pin {
    int gpio;
    int enable_level;
};

/**
 * @brief GPIO_PD(N) → GPIO number for Port D pin N.
 */
#ifndef GPIO_PD
#define GPIO_PD(pin)  (96 + (pin))
#endif

/**
 * @brief Map gpio_pin_request() → proj hal_gpio_request_pin().
 *
 * Also initializes the pin as an output .
 *
 * @param pin   GPIO pin descriptor.
 * @param name  Owner name for the pin request.
 * @return 0 on success, negative on error.
 */
static inline int gpio_pin_request(struct gpio_pin pin, const char *name)
{
    gpio_regs_t *gpiox;
    uint32_t mask;
    error_code_t ret;

    gpiox = aic_compat_gpio_port(pin.gpio);
    mask  = aic_compat_gpio_pin_mask(pin.gpio);
    if (gpiox == NULL) {
        return -1;
    }

    ret = hal_gpio_request_pin(gpiox, mask, name);
    return (ret == IM_OK) ? 0 : -1;
}

/**
 * @brief proj hal_gpio_release_pin().
 *
 * @param pin  GPIO pin descriptor.
 * @return 0 on success, negative on error.
 */
static inline int gpio_pin_release(struct gpio_pin pin)
{
    gpio_regs_t *gpiox;
    uint32_t mask;
    error_code_t ret;

    gpiox = aic_compat_gpio_port(pin.gpio);
    mask  = aic_compat_gpio_pin_mask(pin.gpio);
    if (gpiox == NULL) {
        return -1;
    }

    /* Restore to default input state. */
    ret = hal_gpio_release_pin(gpiox, mask);
    return (ret == IM_OK) ? 0 : -1;
}

/**
 * @brief proj hal_gpio_write_pin(set).
 *
 * @param pin  GPIO pin descriptor.
 * @return 0 on success, negative on error.
 */
static inline int gpio_pin_output_enable(struct gpio_pin pin)
{
    gpio_regs_t *gpiox;
    uint32_t mask;
    error_code_t ret;

    gpiox = aic_compat_gpio_port(pin.gpio);
    mask  = aic_compat_gpio_pin_mask(pin.gpio);
    if (gpiox == NULL) {
        return -1;
    }

    ret = hal_gpio_write_pin(gpiox, mask, HAL_GPIO_PIN_SET);
    return (ret == IM_OK) ? 0 : -1;
}

/**
 * @brief proj hal_gpio_write_pin(reset).
 *
 * @param pin GPIO pin descriptor.
 * @return 0 on success, negative on error.
 */
static inline int gpio_pin_output_disable(struct gpio_pin pin)
{
    gpio_regs_t *gpiox;
    uint32_t mask;
    error_code_t ret;

    gpiox = aic_compat_gpio_port(pin.gpio);
    mask  = aic_compat_gpio_pin_mask(pin.gpio);
    if (gpiox == NULL) {
        return -1;
    }

    ret = hal_gpio_write_pin(gpiox, mask, HAL_GPIO_PIN_RESET);
    return (ret == IM_OK) ? 0 : -1;
}

/**
 * @brief proj hal_gpio_init(input mode).
 *
 * @param pin GPIO pin descriptor.
 * @return 0 on success, negative on error.
 */
static inline int gpio_pin_as_input(struct gpio_pin pin)
{
    gpio_regs_t *gpiox;
    uint32_t mask;
    hal_gpio_init_t init_cfg;
    error_code_t ret;

    gpiox = aic_compat_gpio_port(pin.gpio);
    mask  = aic_compat_gpio_pin_mask(pin.gpio);
    if (gpiox == NULL) {
        return -1;
    }

    hal_gpio_struct_init(&init_cfg);
    init_cfg.gpiox    = gpiox;
    init_cfg.pin_mask = mask;
    init_cfg.mode     = HAL_GPIO_FUNCTION_INPUT;
    init_cfg.pull     = HAL_GPIO_PULL_NONE;

    ret = hal_gpio_init(&init_cfg);
    return (ret == IM_OK) ? 0 : -1;
}

/**
 * @brief Format a GPIO number into a string.
 *
 * Emulates gpio_to_str(int gpio, char *buf, int len).
 *
 * @param gpio  Raw GPIO number.
 * @param buf   Output buffer.
 * @param len   Buffer length.
 * @return buf (for chaining).
 */
static inline char *gpio_to_str(int gpio, char *buf, size_t len)
{
    (void)snprintf(buf, len, "GPIO%d", gpio);
    return buf;
}

/**
 * @brief proj hal_gpio_write_pin().
 *
 * Used by plat_port.c debug trigger code.  Configures the pin as output
 * and sets the level in one call.
 *
 * @param gpio_num  Raw GPIO number.
 * @param value     Output level (0 or non-zero).
 * @return 0 on success, negative on error.
 */
static inline int gpio_direction_output(int gpio_num, int value)
{
    gpio_regs_t *gpiox;
    uint32_t mask;
    error_code_t ret;

    gpiox = aic_compat_gpio_port(gpio_num);
    mask  = aic_compat_gpio_pin_mask(gpio_num);
    if (gpiox == NULL) {
        return -1;
    }

    ret = hal_gpio_write_pin(gpiox, mask,
                             value ? HAL_GPIO_PIN_SET : HAL_GPIO_PIN_RESET);
    return (ret == IM_OK) ? 0 : -1;
}

/* --------------------------------------------------------------------------
 *  Logging redirect (printf → IM_LOGI for init-time messages)
 * -------------------------------------------------------------------------- */

#ifndef AIC_COMPAT_KEEP_PRINTF
#ifdef printf
#undef printf
#endif
#define printf(fmt, ...)  IM_LOGI(fmt, ##__VA_ARGS__)
#endif /* AIC_COMPAT_KEEP_PRINTF */

#ifdef __cplusplus
}
#endif

#endif /* AIC_PLATFORM_COMPAT_H */
