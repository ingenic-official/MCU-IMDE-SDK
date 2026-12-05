/**
 * @file wdt_regs.h
 * @brief G32S10 WDT base address, register layout, and helpers.
 */
#ifndef G32S10_WDT_REGS_H
#define G32S10_WDT_REGS_H

#include "base.h"
#include "im_mmio.h"
#include "im_reg.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief G32S10 WDT register layout.
 */
struct wdt_regs {
    __IO uint32_t full;                          /**< 0x000 WDT full compare register. */
    __IO uint32_t cnt_enable;                    /**< 0x004 WDT counter enable register. */
    __I  uint32_t count;                         /**< 0x008 WDT counter register. */
    __IO uint32_t control;                       /**< 0x00C WDT control register. */
    uint32_t reserved_0[3];                      /**< 0x010-0x018 Reserved. */
    __I  uint32_t clock_status;                  /**< 0x01C WDT clock status register. */
    __I  uint32_t ir;                            /**< 0x020 WDT interrupt status register. */
    uint32_t reserved_1[1];                      /**< 0x024 Reserved. */
    __O  uint32_t ir_clr;                        /**< 0x028 WDT interrupt status clear register. */
    __O  uint32_t clock_disable;                 /**< 0x02C WDT clock disable register. */
    __I  uint32_t ie;                            /**< 0x030 WDT interrupt mask status register. */
    __O  uint32_t ie_set;                        /**< 0x034 WDT interrupt mask set register. */
    __O  uint32_t ie_clr;                        /**< 0x038 WDT interrupt mask clear register. */
    __O  uint32_t clock_enable;                  /**< 0x03C WDT clock enable register. */
    uint32_t reserved_2[136];                    /**< 0x040-0x25C Reserved. */
    __IO uint32_t soft_rst;                      /**< 0x260 WDT software reset control register. */
    uint32_t reserved_3[3];                      /**< 0x264-0x26C Reserved. */
    __IO uint32_t soft_rst_st;                   /**< 0x270 WDT software reset status register. */
};

/** @brief WDT register block type. */
typedef struct wdt_regs wdt_regs_t;

/** @name WDT instances
 *  @{
 */
#define HP_WDT                              ((wdt_regs_t *)(uintptr_t)HP_WDT_IOBASE)
#define LP_WDT                              ((wdt_regs_t *)(uintptr_t)LP_WDT_IOBASE)
/** @} */

/**
 * @brief WDT full-bit mask used when an LL API needs to operate all bits in a register.
 * @note Use this with WDT interrupt/status clear or mask APIs instead of literal 0xFFFFFFFF.
 */
#define WDT_MASK_ALL                        (0xFFFFFFFFUL)

/**
 * @brief WDT 16-bit counter value helpers.
 * @note These macros operate full(0x000) and count(0x008). full stores the
 *       timeout compare value, while count reports the current counter value.
 */
#define WDT_COUNTER_MASK                    (0xFFFFUL)
#define WDT_COUNTER_MAX                     (0xFFFFUL)

/**
 * @brief WDT counter enable bit.
 * @note This bit operates cnt_enable(0x004) TCEN.
 */
#define WDT_CNT_ENABLE_TCEN                 (1UL)

/**
 * @brief WDT clock bit shared by clock status, disable, and enable registers.
 * @note clock_status(0x01C), clock_disable(0x02C), and clock_enable(0x03C)
 *       share bit16. Read this bit from clock_status to check the stopped state,
 *       write it to clock_disable to stop the clock, and write it to
 *       clock_enable to enable the clock.
 */
#define WDT_CLOCK_MASK                      (1UL << 16U)

/**
 * @brief WDT full compare interrupt flag and mask bit.
 * @note These macros operate ir(0x020), ir_clr(0x028), ie(0x030),
 *       ie_set(0x034), and ie_clr(0x038).
 */
#define WDT_FLAG_FULL                       (1UL << 25U)

/**
 * @brief WDT control register field definitions.
 * @note These macros operate control(0x00C) fields: RST_MODE, RTC_EN,
 *       PRESCALE, and CLRZ.
 */
#define WDT_CONTROL_RST_MODE                (1UL)
#define WDT_CONTROL_RTC_EN                  (1UL << 1U)
#define WDT_CONTROL_PRESCALE_SHIFT          (3U)
#define WDT_CONTROL_PRESCALE_MASK           (0x7UL << WDT_CONTROL_PRESCALE_SHIFT)
#define WDT_CONTROL_CLRZ                    (1UL << 10U)

/**
 * @brief WDT prescaler field values.
 * @note Use these values with WDT_CONTROL_PRESCALE_SHIFT/MASK in control(0x00C).
 */
#define WDT_PRESCALER_DIV_1                 (0U)
#define WDT_PRESCALER_DIV_4                 (1U)
#define WDT_PRESCALER_DIV_16                (2U)
#define WDT_PRESCALER_DIV_64                (3U)
#define WDT_PRESCALER_DIV_256               (4U)
#define WDT_PRESCALER_DIV_1024              (5U)
#define WDT_PRESCALER_MAX                   WDT_PRESCALER_DIV_1024

/**
 * @brief WDT reset mode field values.
 * @note Use these values with WDT_CONTROL_RST_MODE in control(0x00C).
 */
#define WDT_RESET_DIRECT                    (0U)
#define WDT_RESET_IRQ                       (1U)

/**
 * @brief WDT software reset values.
 * @note WDT_SOFT_RST_TRIGGER_VALUE is written to soft_rst(0x260), and
 *       WDT_SOFT_RST_STATUS_DONE operates soft_rst_st(0x270).
 */
#define WDT_SOFT_RST_TRIGGER_VALUE          (0U)
#define WDT_SOFT_RST_STATUS_DONE            (1UL)

/** @brief Get the address of a WDT register member for MMIO helper calls. */
#define WDT_REG_ADDR(wdtx, member)          ((uintptr_t)&((wdtx)->member))

/** @brief Build a shifted field value bounded by a WDT register field mask. */
#define WDT_FIELD_VALUE(mask, shift, value) (((uint32_t)(value) << (uint32_t)(shift)) & (uint32_t)(mask))

/**
 * @brief Write one WDT register field with a mask and shift.
 * @note member is a wdt_regs_t member expression that can be used with
 *       WDT_REG_ADDR().
 */
#define WDT_WRITE_FIELD(wdtx, member, mask, shift, value) \
    im_mmio_update_bits_32(WDT_REG_ADDR((wdtx), member), \
                           (uint32_t)(mask), \
                           WDT_FIELD_VALUE((mask), (shift), (value)))

#ifdef __cplusplus
}
#endif

#endif /* G32S10_WDT_REGS_H */
