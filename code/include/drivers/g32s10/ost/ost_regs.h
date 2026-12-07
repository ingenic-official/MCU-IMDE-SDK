/**
 * @file ost_regs.h
 * @brief G32S10 OST base address, register layout, and helpers.
 */
#ifndef G32S10_OST_REGS_H
#define G32S10_OST_REGS_H

#include "base.h"
#include "im_mmio.h"
#include "im_reg.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief G32S10 OST register layout.
 * @note OST shares the TCU register window. Registers not owned by OST are
 *       intentionally hidden as reserved members.
 */
struct ost_regs {
    uint32_t reserved_0[4];           /**< 0x000-0x00C Reserved. */
    __I  uint32_t cnt_status;         /**< 0x010 OST counter status register, bit15. */
    __O  uint32_t cnt_enable;         /**< 0x014 OST counter enable register, bit15. */
    __O  uint32_t cnt_disable;        /**< 0x018 OST counter disable register, bit15. */
    __I  uint32_t clock_status;       /**< 0x01C OST clock status register, bit15. */
    __I  uint32_t ir;                 /**< 0x020 OST interrupt status register, bit26. */
    __O  uint32_t ir_set;             /**< 0x024 OST interrupt status set register, bit26. */
    __O  uint32_t ir_clr;             /**< 0x028 OST interrupt status clear register, bit26. */
    __O  uint32_t clock_disable;      /**< 0x02C OST clock disable register, bit15. */
    __I  uint32_t ie;                 /**< 0x030 OST interrupt mask status register, bit26. */
    __O  uint32_t ie_set;             /**< 0x034 OST interrupt mask set register, bit26. */
    __O  uint32_t ie_clr;             /**< 0x038 OST interrupt mask clear register, bit26. */
    __O  uint32_t clock_enable;       /**< 0x03C OST clock enable register, bit15. */
    uint32_t reserved_1[48];          /**< 0x040-0x0FC Reserved. */
    __IO uint32_t full;               /**< 0x100 OST full compare register. */
    __IO uint32_t count;              /**< 0x104 OST counter register. */
    uint32_t reserved_2[2];           /**< 0x108-0x10C Reserved. */
    __IO uint32_t control;            /**< 0x110 OST control register. */
    uint32_t reserved_3[3];           /**< 0x114-0x11C Reserved. */
    uint32_t reserved_4[80];          /**< 0x120-0x25C Reserved. */
    __IO uint32_t soft_rst;           /**< 0x260 Shared software reset control register. */
    uint32_t reserved_5[3];           /**< 0x264-0x26C Reserved. */
    __IO uint32_t soft_rst_st;        /**< 0x270 Shared software reset status register. */
};

/** @brief OST register block type. */
typedef struct ost_regs ost_regs_t;

/** @name OST instances
 *  @{
 */
#define OST                                  ((ost_regs_t *)(uintptr_t)TCU_IOBASE)
/** @} */

/** @brief OST full-bit mask used when an LL API needs to operate all bits. */
#define OST_MASK_ALL                         (0xFFFFFFFFUL)

/**
 * @brief OST counter enable bit shared by counter status/set/clear registers.
 * @note This bit operates cnt_status(0x010), cnt_enable(0x014), and
 *       cnt_disable(0x018).
 */
#define OST_COUNTER_ENABLE_MASK              (1UL << 15U)

/**
 * @brief OST clock gate bit shared by clock status/disable/enable registers.
 * @note This bit operates clock_status(0x01C), clock_disable(0x02C), and
 *       clock_enable(0x03C).
 */
#define OST_CLOCK_MASK                       (1UL << 15U)

/**
 * @brief OST full compare interrupt flag and mask bit.
 * @note This flag operates ir(0x020), ir_set(0x024), ir_clr(0x028), ie(0x030),
 *       ie_set(0x034), and ie_clr(0x038).
 */
#define OST_FLAG_FULL                        (1UL << 26U)

/**
 * @brief OST 32-bit FULL compare and counter value limits.
 * @note These limits apply to full(0x100) and count(0x104).
 */
#define OST_FULL_VALUE_MAX                   (0xFFFFFFFFUL)
#define OST_COUNTER_MAX                      (0xFFFFFFFFUL)

/**
 * @brief OST control register clock source bits.
 * @note This field operates control(0x110).
 */
#define OST_CONTROL_CLOCK_MASK               (0x7UL)
#define OST_CONTROL_HCLK_EN                  (1UL << 0U)
#define OST_CONTROL_RTC_EN                   (1UL << 1U)
#define OST_CONTROL_EXT_EN                   (1UL << 2U)

/**
 * @brief OST control register prescaler field.
 * @note This field operates control(0x110).
 */
#define OST_CONTROL_PRESCALE_SHIFT           (3U)
#define OST_CONTROL_PRESCALE_MASK            (0x7UL << OST_CONTROL_PRESCALE_SHIFT)

/**
 * @brief OST control register shutdown mode field.
 * @note This field operates control(0x110).
 */
#define OST_CONTROL_SD_SHIFT                 (15U)
#define OST_CONTROL_SD                       (1UL << OST_CONTROL_SD_SHIFT)

/**
 * @brief OST control register count mode field.
 * @note This field operates control(0x110).
 */
#define OST_CONTROL_CNT_MODE_SHIFT           (22U)
#define OST_CONTROL_CNT_MODE                 (1UL << OST_CONTROL_CNT_MODE_SHIFT)

/**
 * @brief OST prescaler field values.
 * @note Use these values with OST_CONTROL_PRESCALE_SHIFT/MASK in control(0x110).
 */
#define OST_PRESCALER_DIV_1                  (0U)
#define OST_PRESCALER_DIV_4                  (1U)
#define OST_PRESCALER_DIV_16                 (2U)
#define OST_PRESCALER_DIV_64                 (3U)
#define OST_PRESCALER_DIV_256                (4U)
#define OST_PRESCALER_DIV_1024               (5U)
#define OST_PRESCALER_MAX                    OST_PRESCALER_DIV_1024

/**
 * @brief OST shutdown mode field values.
 * @note Use these values with OST_CONTROL_SD in control(0x110).
 */
#define OST_SHUTDOWN_SLOW_DOWN               (0U)
#define OST_SHUTDOWN_FAST_DOWN               (1U)

/**
 * @brief OST count mode field values.
 * @note Use these values with OST_CONTROL_CNT_MODE in control(0x110).
 */
#define OST_COUNT_MODE_COUNT_TO_PERIOD       (0U)
#define OST_COUNT_MODE_COUNT_TO_MAX          (1U)

/**
 * @brief Shared TCU software reset values.
 * @note Write 0 to soft_rst(0x260) to trigger OST reset. soft_rst_st(0x270)
 *       reports the done status.
 */
#define OST_SOFT_RST_TRIGGER                 (0U)
#define OST_SOFT_RST_STATUS                  (1UL)

/** @brief Get the address of an OST register member for MMIO helper calls. */
#define OST_REG_ADDR(ostx, member)           ((uintptr_t)&((ostx)->member))

/** @brief Build a shifted field value bounded by an OST register field mask. */
#define OST_FIELD_VALUE(mask, shift, value) \
    (((uint32_t)(value) << (uint32_t)(shift)) & (uint32_t)(mask))

/**
 * @brief Write one OST register field with a mask and shift.
 * @note member is an ost_regs_t member expression that can be used with
 *       OST_REG_ADDR().
 */
#define OST_WRITE_FIELD(ostx, member, mask, shift, value) \
    im_mmio_update_bits_32(OST_REG_ADDR((ostx), member), \
                           (uint32_t)(mask), \
                           OST_FIELD_VALUE((mask), (shift), (value)))

#ifdef __cplusplus
}
#endif

#endif /* G32S10_OST_REGS_H */
