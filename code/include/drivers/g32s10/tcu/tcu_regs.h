/**
 * @file tcu_regs.h
 * @brief G32S10 TCU base address, register layout, and helpers.
 */
#ifndef G32S10_TCU_REGS_H
#define G32S10_TCU_REGS_H

#include "base.h"
#include "im_reg.h"
#include "im_mmio.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief G32S10 TCU common channel register layout.
 */
struct tcu_channel_regs {
    __IO uint32_t full;                          /**< 0x040 + n * 0x10 Channel full compare register. */
    __IO uint32_t half;                          /**< 0x044 + n * 0x10 Channel half compare register. */
    __IO uint32_t count;                         /**< 0x048 + n * 0x10 Channel counter register. */
    __IO uint32_t control;                       /**< 0x04C + n * 0x10 Channel control register. */
};

/** @brief TCU channel register block type. */
typedef struct tcu_channel_regs tcu_channel_regs_t;

/**
 * @brief G32S10 TCU register layout.
 */
struct tcu_regs {
    uint32_t reserved_0[4];                      /**< 0x000-0x00C Reserved. */
    __I  uint32_t cnt_status;                    /**< 0x010 Counter status register. */
    __O  uint32_t cnt_enable;                    /**< 0x014 Counter enable register. */
    __O  uint32_t cnt_disable;                   /**< 0x018 Counter disable register. */
    __I  uint32_t clock_status;                  /**< 0x01C Channel clock status register. */
    __I  uint32_t ir;                            /**< 0x020 Interrupt status register. */
    __O  uint32_t ir_set;                        /**< 0x024 Interrupt status set register. */
    __O  uint32_t ir_clr;                        /**< 0x028 Interrupt status clear register. */
    __O  uint32_t clock_disable;                 /**< 0x02C Channel clock disable register. */
    __I  uint32_t ie;                            /**< 0x030 Interrupt enable status register. */
    __O  uint32_t ie_set;                        /**< 0x034 Interrupt enable set register. */
    __O  uint32_t ie_clr;                        /**< 0x038 Interrupt enable clear register. */
    __O  uint32_t clock_enable;                  /**< 0x03C Channel clock enable register. */
    tcu_channel_regs_t channel[8];               /**< 0x040-0x0BC Channel register blocks. */
    __IO uint32_t capture[8];                    /**< 0x0C0-0x0DC Capture control registers. */
    __I  uint32_t cap_value[8];                  /**< 0x0E0-0x0FC Capture value registers. */
    uint32_t reserved_1[8];                      /**< 0x100-0x11C Reserved. */
    __IO uint32_t prescaler[8];                  /**< 0x120-0x13C Channel prescaler registers. */
    __I  uint32_t hall_state;                    /**< 0x140 Hall state register. */
    uint32_t reserved_2[3];                      /**< 0x144-0x14C Reserved. */
    __I  uint32_t status_rd;                     /**< 0x150 Channel status read register. */
    __O  uint32_t status_set;                    /**< 0x154 Channel status set register. */
    __O  uint32_t status_clr;                    /**< 0x158 Channel status clear register. */
    uint32_t reserved_3[17];                     /**< 0x15C-0x19C Reserved. */
    __IO uint32_t filter_value[8];               /**< 0x1A0-0x1BC Input filter value registers. */
    uint32_t reserved_4[16];                     /**< 0x1C0-0x1FC Reserved. */
    uint32_t reserved_5[8];                      /**< 0x200-0x21C Reserved. */
    __I  uint32_t store_value[8];                /**< 0x220-0x23C Store value registers. */
    uint32_t reserved_6[8];                      /**< 0x240-0x25C Reserved. */
    __IO uint32_t soft_rst;                      /**< 0x260 Software reset control register. */
    uint32_t reserved_7[3];                      /**< 0x264-0x26C Reserved. */
    __IO uint32_t soft_rst_st;                   /**< 0x270 Software reset status register. */
};

/** @brief TCU register block type. */
typedef struct tcu_regs tcu_regs_t;

/** @name TCU instances
 *  @{
 */
#define TCU                                 ((tcu_regs_t *)(uintptr_t)TCU_IOBASE)
/** @} */

/**
 * @brief TCU full-bit mask used when an LL API needs to operate all bits in a register.
 */
#define TCU_MASK_ALL                        (0xFFFFFFFFUL)

/**
 * @brief TCU channel index, counter value, and channel-bit helpers.
 * @note TCU_CHANNEL_FLAG() builds bit masks for cnt_enable(0x14),
 *       cnt_disable(0x18), clock_enable(0x3C), clock_disable(0x2C),
 *       status_set(0x154), status_clr(0x158), and related LL APIs. Valid
 *       channel indices are 0 through 7.
 */
#define TCU_CHANNEL_COUNT                   (8U)
#define TCU_CHANNEL_MAX                     (7U)
#define TCU_CHANNEL_FLAG(channel)           (1UL << (uint32_t)(channel))
#define TCU_CHANNEL_FLAG_ALL                (0xFFUL)
#define TCU_CHANNEL_VALUE_MASK              (0xFFFFUL)
#define TCU_COUNTER_MAX                     (0xFFFFUL)

/**
 * @brief TCU interrupt status and enable bit definitions.
 * @note These macros operate ir(0x20), ir_set(0x24), ir_clr(0x28), ie(0x30),
 *       ie_set(0x34), and ie_clr(0x38). Bits 0-7 are FULL events, bits 8-15
 *       are CAPTURE events, and bits 16-23 are HALF events.
 */
#define TCU_FLAG_FULL(channel)              (1UL << (uint32_t)(channel))
#define TCU_FLAG_CAPTURE(channel)           (1UL << (8U + (uint32_t)(channel)))
#define TCU_FLAG_HALF(channel)              (1UL << (16U + (uint32_t)(channel)))
#define TCU_FLAG_FULL_MASK_ALL              (0x000000FFUL)
#define TCU_FLAG_CAPTURE_MASK_ALL           (0x0000FF00UL)
#define TCU_FLAG_HALF_MASK_ALL              (0x00FF0000UL)
#define TCU_FLAG_CHANNEL_EVENT_MASK         (0x00FFFFFFUL)

/**
 * @brief TCU channel control edge field values.
 * @note These values are written to channel[n].control(0x4C + n * 0x10)
 *       CLK_EDGE, GPIO0_EDGE, GPIO1_EDGE, and STORE_EDGE fields.
 */
#define TCU_EDGE_NONE                       (0U)
#define TCU_EDGE_POSITIVE                   (1U)
#define TCU_EDGE_NEGATIVE                   (2U)
#define TCU_EDGE_BOTH                       (3U)

/**
 * @brief TCU channel control register field definitions.
 * @note These macros operate channel[n].control(0x4C + n * 0x10) fields:
 *       EXT_EN, GPIO0_EN, GPIO1_EN, DIRECTION_SEL, GATE_SEL, polarity bits,
 *       CLK_EDGE, GPIO0_EDGE, GPIO1_EDGE, COUNT_MODE, STORE_EN, and STORE_EDGE.
 */
#define TCU_CONTROL_EXT_EN                   (1UL << 2U)
#define TCU_CONTROL_GPIO0_EN                 (1UL << 6U)
#define TCU_CONTROL_GPIO1_EN                 (1UL << 7U)
#define TCU_CONTROL_DIRECTION_SEL_SHIFT      (8U)
#define TCU_CONTROL_DIRECTION_SEL_MASK       (0x7UL << TCU_CONTROL_DIRECTION_SEL_SHIFT)
#define TCU_CONTROL_GATE_SEL_SHIFT           (11U)
#define TCU_CONTROL_GATE_SEL_MASK            (0x3UL << TCU_CONTROL_GATE_SEL_SHIFT)
#define TCU_CONTROL_DIRECTION_POLARITY_SHIFT (13U)
#define TCU_CONTROL_DIRECTION_POLARITY       (1UL << TCU_CONTROL_DIRECTION_POLARITY_SHIFT)
#define TCU_CONTROL_GATE_POLARITY_SHIFT      (14U)
#define TCU_CONTROL_GATE_POLARITY            (1UL << TCU_CONTROL_GATE_POLARITY_SHIFT)
#define TCU_CONTROL_CLK_EDGE_SHIFT           (16U)
#define TCU_CONTROL_CLK_POS_EN               (1UL << 16U)
#define TCU_CONTROL_CLK_NEG_EN               (1UL << 17U)
#define TCU_CONTROL_CLK_EDGE_MASK            (0x3UL << TCU_CONTROL_CLK_EDGE_SHIFT)
#define TCU_CONTROL_GPIO0_EDGE_SHIFT         (18U)
#define TCU_CONTROL_GPIO0_POS_EN             (1UL << 18U)
#define TCU_CONTROL_GPIO0_NEG_EN             (1UL << 19U)
#define TCU_CONTROL_GPIO0_EDGE_MASK          (0x3UL << TCU_CONTROL_GPIO0_EDGE_SHIFT)
#define TCU_CONTROL_GPIO1_EDGE_SHIFT         (20U)
#define TCU_CONTROL_GPIO1_POS_EN             (1UL << 20U)
#define TCU_CONTROL_GPIO1_NEG_EN             (1UL << 21U)
#define TCU_CONTROL_GPIO1_EDGE_MASK          (0x3UL << TCU_CONTROL_GPIO1_EDGE_SHIFT)
#define TCU_CONTROL_COUNT_MODE_SHIFT         (22U)
#define TCU_CONTROL_COUNT_MODE_MASK          (0x3UL << TCU_CONTROL_COUNT_MODE_SHIFT)
#define TCU_CONTROL_STORE_SHIFT              (24U)
#define TCU_CONTROL_STORE_EN                 (1UL << TCU_CONTROL_STORE_SHIFT)
#define TCU_CONTROL_STORE_EDGE_SHIFT         (25U)
#define TCU_CONTROL_STORE_POS_EN             (1UL << 25U)
#define TCU_CONTROL_STORE_NEG_EN             (1UL << 26U)
#define TCU_CONTROL_STORE_EDGE_MASK          (0x3UL << TCU_CONTROL_STORE_EDGE_SHIFT)

/**
 * @brief TCU channel control COUNT_MODE field values.
 * @note Use these values with TCU_CONTROL_COUNT_MODE_SHIFT/MASK in
 *       channel[n].control(0x4C + n * 0x10).
 */
#define TCU_COUNT_MODE_FULL                 (0U)
#define TCU_COUNT_MODE_OVERFLOW             (1U)
#define TCU_COUNT_MODE_HALF                 (2U)
#define TCU_COUNT_MODE_HALF_OR_Z            (3U)

/**
 * @brief TCU channel control GATE_SEL field values.
 * @note Use these values with TCU_CONTROL_GATE_SEL_SHIFT/MASK in
 *       channel[n].control(0x4C + n * 0x10).
 */
#define TCU_GATE_SEL_LOW                    (0U)
#define TCU_GATE_SEL_CLOCK                  (1U)
#define TCU_GATE_SEL_GPIO0                  (2U)
#define TCU_GATE_SEL_GPIO1                  (3U)

/**
 * @brief TCU channel control DIRECTION_SEL field values.
 * @note Use these values with TCU_CONTROL_DIRECTION_SEL_SHIFT/MASK in
 *       channel[n].control(0x4C + n * 0x10).
 */
#define TCU_DIRECTION_SEL_HIGH              (0U)
#define TCU_DIRECTION_SEL_CLOCK             (1U)
#define TCU_DIRECTION_SEL_GPIO0             (2U)
#define TCU_DIRECTION_SEL_GPIO1             (3U)
#define TCU_DIRECTION_SEL_QUADRATURE        (4U)

/**
 * @brief TCU channel prescaler register field definitions.
 * @note TPRE value 0 means no division. Other TPRE values n divide by (n + 1) * 2.
 *       A divide-by-2 setting is not supported by hardware. These macros operate
 *       prescaler[n](0x120 + n * 0x4).
 */
#define TCU_PRESCALER_TPRE_MASK             (0xFFFFUL)
#define TCU_PRESCALER_DIV_NONE              (1U)

/**
 * @brief TCU capture control register field definitions.
 * @note These macros operate capture[n](0xC0 + n * 0x4). NUM selects capture
 *       count, and SEL selects the capture input source.
 */
#define TCU_CAPTURE_NUM_SHIFT               (0U)
#define TCU_CAPTURE_NUM_MASK                (0xFFUL)
#define TCU_CAPTURE_SEL_SHIFT               (16U)
#define TCU_CAPTURE_SEL_MASK                (0x7UL << TCU_CAPTURE_SEL_SHIFT)
#define TCU_CAPTURE_SEL_CLOCK               (0U)
#define TCU_CAPTURE_SEL_GPIO0               (1U)
#define TCU_CAPTURE_SEL_GPIO1               (2U)

/**
 * @brief TCU capture value register field definitions.
 * @note These macros operate cap_value[n](0xE0 + n * 0x4). Bits 15:0 store the
 *       high level capture value and bits 31:16 store the period capture value.
 */
#define TCU_CAP_VALUE_HIGH_MASK             (0xFFFFUL)
#define TCU_CAP_VALUE_PERIOD_SHIFT          (16U)
#define TCU_CAP_VALUE_PERIOD_MASK           (0xFFFFUL << TCU_CAP_VALUE_PERIOD_SHIFT)
#define TCU_CAP_VALUE_HIGH(data)            ((uint32_t)(data) & TCU_CAP_VALUE_HIGH_MASK)
#define TCU_CAP_VALUE_PERIOD(data)          (((uint32_t)(data) & TCU_CAP_VALUE_PERIOD_MASK) >> TCU_CAP_VALUE_PERIOD_SHIFT)

/**
 * @brief TCU input filter value register field definitions.
 * @note These macros operate filter_value[n](0x1A0 + n * 0x4). GPIO0 filter
 *       uses bits 9:0 and GPIO1 filter uses bits 25:16.
 */
#define TCU_FILTER_GPIO0_SHIFT              (0U)
#define TCU_FILTER_GPIO0_MASK               (0x03FFUL)
#define TCU_FILTER_GPIO1_SHIFT              (16U)
#define TCU_FILTER_GPIO1_MASK               (0x03FFUL << TCU_FILTER_GPIO1_SHIFT)

/**
 * @brief TCU store value register field definitions.
 * @note These macros operate store_value[n](0x220 + n * 0x4). Bits 15:0 store
 *       the current value and bits 31:16 store the previous value.
 */
#define TCU_STORE_VALUE_CURRENT_MASK        (0xFFFFUL)
#define TCU_STORE_VALUE_PREVIOUS_SHIFT      (16U)
#define TCU_STORE_VALUE_PREVIOUS_MASK       (0xFFFFUL << TCU_STORE_VALUE_PREVIOUS_SHIFT)
#define TCU_STORE_VALUE_CURRENT(data)       ((uint32_t)(data) & TCU_STORE_VALUE_CURRENT_MASK)
#define TCU_STORE_VALUE_PREVIOUS(data)      (((uint32_t)(data) & TCU_STORE_VALUE_PREVIOUS_MASK) >> TCU_STORE_VALUE_PREVIOUS_SHIFT)

/**
 * @brief TCU Hall state register bit helpers.
 * @note These macros operate hall_state(0x140) bits for channels 0 through 7.
 */
#define TCU_HALL_CHANNEL_MIN                (0U)
#define TCU_HALL_CHANNEL_MAX                (7U)
#define TCU_HALL_STATE_MASK                 (0xFFUL)
#define TCU_HALL_STATE_CHANNEL(channel)     (1UL << (uint32_t)(channel))

/**
 * @brief TCU software reset control register values.
 * @note Write 0 to soft_rst(0x260) to trigger software reset per SPEC.
 */
#define TCU_SOFT_RST_TRIGGER                (0U)

/**
 * @brief TCU software reset status values.
 * @note Write 1 to soft_rst_st(0x270) to clear the done flag.
 */
#define TCU_SOFT_RST_STATUS                 (1UL)

/** @brief Get the address of a TCU register member for MMIO helper calls. */
#define TCU_REG_ADDR(tcux, member)          ((uintptr_t)&((tcux)->member))

/** @brief Build a shifted field value bounded by a TCU register field mask. */
#define TCU_FIELD_VALUE(mask, shift, value) (((uint32_t)(value) << (uint32_t)(shift)) & (uint32_t)(mask))

/**
 * @brief Write one TCU register field with a mask and shift.
 * @note member is a tcu_regs_t member expression that can be used with
 *       TCU_REG_ADDR().
 */
#define TCU_WRITE_FIELD(tcux, member, mask, shift, value) \
    im_mmio_update_bits_32(TCU_REG_ADDR((tcux), member), \
                           (uint32_t)(mask), \
                           TCU_FIELD_VALUE((mask), (shift), (value)))

#ifdef __cplusplus
}
#endif

#endif /* G32S10_TCU_REGS_H */
