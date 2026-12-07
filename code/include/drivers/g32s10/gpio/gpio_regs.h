/**
 * @file gpio_regs.h
 * @brief G32S10 GPIO base addresses, pins, register layout, and helpers.
 */
#ifndef G32S10_GPIO_REGS_H
#define G32S10_GPIO_REGS_H

#include <stddef.h>

#include "base.h"
#include "im_reg.h"
#include "im_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief G32S10 GPIO port register layout.
 */
struct gpio_regs {
    __I  uint32_t pin;                         /**< 0x000 Pin level sample register. */
    uint32_t reserved_0[3];                    /**< 0x004-0x00C Reserved. */
    __IO uint32_t interrupt_select;            /**< 0x010 Interrupt selection state. */
    __O  uint32_t interrupt_select_set;        /**< 0x014 Interrupt selection set. */
    __O  uint32_t interrupt_select_clear;      /**< 0x018 Interrupt selection clear. */
    uint32_t reserved_1[1];                    /**< 0x01C Reserved. */
    __IO uint32_t mask;                        /**< 0x020 Mask/function state. */
    __O  uint32_t mask_set;                    /**< 0x024 Mask/function set. */
    __O  uint32_t mask_clear;                  /**< 0x028 Mask/function clear. */
    uint32_t reserved_2[1];                    /**< 0x02C Reserved. */
    __IO uint32_t pattern_1;                   /**< 0x030 Pattern bit1 state. */
    __O  uint32_t pattern_1_set;               /**< 0x034 Pattern bit1 set. */
    __O  uint32_t pattern_1_clear;             /**< 0x038 Pattern bit1 clear. */
    uint32_t reserved_3[1];                    /**< 0x03C Reserved. */
    __IO uint32_t pattern_0;                   /**< 0x040 Pattern bit0 state. */
    __O  uint32_t pattern_0_set;               /**< 0x044 Pattern bit0 set. */
    __O  uint32_t pattern_0_clear;             /**< 0x048 Pattern bit0 clear. */
    uint32_t reserved_4[1];                    /**< 0x04C Reserved. */
    __I  uint32_t interrupt_flag;              /**< 0x050 Pending interrupt flag. */
    uint32_t reserved_5[1];                    /**< 0x054 Reserved. */
    __O  uint32_t interrupt_flag_clear;        /**< 0x058 Interrupt flag clear. */
    uint32_t reserved_6[45];                   /**< 0x05C-0x10C Reserved. */
    __IO uint32_t pull_up;                     /**< 0x110 Pull-up state. */
    __O  uint32_t pull_up_set;                 /**< 0x114 Pull-up set. */
    __O  uint32_t pull_up_clear;               /**< 0x118 Pull-up clear. */
    uint32_t reserved_7[1];                    /**< 0x11C Reserved. */
    __IO uint32_t pull_down;                   /**< 0x120 Pull-down state. */
    __O  uint32_t pull_down_set;               /**< 0x124 Pull-down set. */
    __O  uint32_t pull_down_clear;             /**< 0x128 Pull-down clear. */
    uint32_t reserved_8[1];                    /**< 0x12C Reserved. */
    __IO uint32_t drive_strength_bit_0;        /**< 0x130 Drive-strength bit0 state. */
    __O  uint32_t drive_strength_bit_0_set;    /**< 0x134 Drive-strength bit0 set. */
    __O  uint32_t drive_strength_bit_0_clear;  /**< 0x138 Drive-strength bit0 clear. */
    uint32_t reserved_9[1];                    /**< 0x13C Reserved. */
    __IO uint32_t drive_strength_bit_1;        /**< 0x140 Drive-strength bit1 state. */
    __O  uint32_t drive_strength_bit_1_set;    /**< 0x144 Drive-strength bit1 set. */
    __O  uint32_t drive_strength_bit_1_clear;  /**< 0x148 Drive-strength bit1 clear. */
    uint32_t reserved_10[5];                   /**< 0x14C-0x15C Reserved. */
    __IO uint32_t slew_rate;                   /**< 0x160 Slew-rate state. */
    __O  uint32_t slew_rate_set;               /**< 0x164 Slew-rate set. */
    __O  uint32_t slew_rate_clear;             /**< 0x168 Slew-rate clear. */
    uint32_t reserved_11[1];                   /**< 0x16C Reserved. */
    __IO uint32_t schmitt;                     /**< 0x170 Schmitt trigger state. */
    __O  uint32_t schmitt_set;                 /**< 0x174 Schmitt trigger set. */
    __O  uint32_t schmitt_clear;               /**< 0x178 Schmitt trigger clear. */
    uint32_t reserved_12[22];                  /**< 0x17C-0x1D0 Reserved. */
    __O  uint32_t shadow_enable;               /**< 0x1D4 Shadow-enable trigger. */
    __O  uint32_t shadow_disable;              /**< 0x1D8 Shadow-disable trigger. */
    uint32_t reserved_13[2];                   /**< 0x1DC-0x1E0 Reserved. */
    __O  uint32_t shadow_update;               /**< 0x1E4 Shadow-update trigger. */
};

/** @brief GPIO port register block type. */
typedef struct gpio_regs gpio_regs_t;

/** @name GPIO pin masks
 *  @{
 */
#define GPIO_PIN_0   ((uint32_t)0x00000001UL) /**< GPIO pin 0 mask. */
#define GPIO_PIN_1   ((uint32_t)0x00000002UL) /**< GPIO pin 1 mask. */
#define GPIO_PIN_2   ((uint32_t)0x00000004UL) /**< GPIO pin 2 mask. */
#define GPIO_PIN_3   ((uint32_t)0x00000008UL) /**< GPIO pin 3 mask. */
#define GPIO_PIN_4   ((uint32_t)0x00000010UL) /**< GPIO pin 4 mask. */
#define GPIO_PIN_5   ((uint32_t)0x00000020UL) /**< GPIO pin 5 mask. */
#define GPIO_PIN_6   ((uint32_t)0x00000040UL) /**< GPIO pin 6 mask. */
#define GPIO_PIN_7   ((uint32_t)0x00000080UL) /**< GPIO pin 7 mask. */
#define GPIO_PIN_8   ((uint32_t)0x00000100UL) /**< GPIO pin 8 mask. */
#define GPIO_PIN_9   ((uint32_t)0x00000200UL) /**< GPIO pin 9 mask. */
#define GPIO_PIN_10  ((uint32_t)0x00000400UL) /**< GPIO pin 10 mask. */
#define GPIO_PIN_11  ((uint32_t)0x00000800UL) /**< GPIO pin 11 mask. */
#define GPIO_PIN_12  ((uint32_t)0x00001000UL) /**< GPIO pin 12 mask. */
#define GPIO_PIN_13  ((uint32_t)0x00002000UL) /**< GPIO pin 13 mask. */
#define GPIO_PIN_14  ((uint32_t)0x00004000UL) /**< GPIO pin 14 mask. */
#define GPIO_PIN_15  ((uint32_t)0x00008000UL) /**< GPIO pin 15 mask. */
#define GPIO_PIN_16  ((uint32_t)0x00010000UL) /**< GPIO pin 16 mask. */
#define GPIO_PIN_17  ((uint32_t)0x00020000UL) /**< GPIO pin 17 mask. */
#define GPIO_PIN_18  ((uint32_t)0x00040000UL) /**< GPIO pin 18 mask. */
#define GPIO_PIN_19  ((uint32_t)0x00080000UL) /**< GPIO pin 19 mask. */
#define GPIO_PIN_20  ((uint32_t)0x00100000UL) /**< GPIO pin 20 mask. */
#define GPIO_PIN_21  ((uint32_t)0x00200000UL) /**< GPIO pin 21 mask. */
#define GPIO_PIN_22  ((uint32_t)0x00400000UL) /**< GPIO pin 22 mask. */
#define GPIO_PIN_23  ((uint32_t)0x00800000UL) /**< GPIO pin 23 mask. */
#define GPIO_PIN_24  ((uint32_t)0x01000000UL) /**< GPIO pin 24 mask. */
#define GPIO_PIN_25  ((uint32_t)0x02000000UL) /**< GPIO pin 25 mask. */
#define GPIO_PIN_26  ((uint32_t)0x04000000UL) /**< GPIO pin 26 mask. */
#define GPIO_PIN_27  ((uint32_t)0x08000000UL) /**< GPIO pin 27 mask. */
#define GPIO_PIN_28  ((uint32_t)0x10000000UL) /**< GPIO pin 28 mask. */
#define GPIO_PIN_29  ((uint32_t)0x20000000UL) /**< GPIO pin 29 mask. */
#define GPIO_PIN_30  ((uint32_t)0x40000000UL) /**< GPIO pin 30 mask. */
#define GPIO_PIN_31  ((uint32_t)0x80000000UL) /**< GPIO pin 31 mask. */
#define GPIO_PIN_ALL ((uint32_t)0xFFFFFFFFUL) /**< All GPIO pins mask. */
/** @} */

/** @name GPIO port instances
 *  @{
 */
#define GPIOA  ((gpio_regs_t *)(uintptr_t)GPIOA_BASE) /**< GPIO port A registers. */
#define GPIOB  ((gpio_regs_t *)(uintptr_t)GPIOB_BASE) /**< GPIO port B registers. */
#define GPIOC  ((gpio_regs_t *)(uintptr_t)GPIOC_BASE) /**< GPIO port C registers. */
#define GPIOD  ((gpio_regs_t *)(uintptr_t)GPIOD_BASE) /**< GPIO port D registers. */
#define GPIOE  ((gpio_regs_t *)(uintptr_t)GPIOE_BASE) /**< GPIO port E registers. */
/** @} */

/** @brief Number of pins represented by one GPIO port. */
#define GPIO_PIN_COUNT  32U

/** @brief Value written to GPIO shadow control trigger registers. */
#define GPIO_SHADOW_TRIGGER_VALUE  1U

#ifdef __cplusplus
}
#endif

#endif /* G32S10_GPIO_REGS_H */
