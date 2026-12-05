/**
 * @file ll_tcu.h
 * @brief Inline low-level helpers for the G32S10 TCU register block.
 * @note LL APIs do not validate parameters. The caller must pass a valid
 *       tcu_regs_t instance and values within the documented hardware ranges.
 */
#ifndef LL_TCU_H
#define LL_TCU_H

#include "tcu_regs.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Check whether a pointer refers to a supported TCU instance.
 * @param tcux TCU register block pointer.
 * @return true when @p tcux is a known TCU instance, otherwise false.
 */
static inline bool ll_tcu_is_instance(const tcu_regs_t *tcux)
{
    return (tcux == TCU);
}

/**
 * @brief Write one TCU register by byte offset from a TCU instance base.
 * @param tcux Valid TCU register block pointer; must not be NULL.
 * @param offset 32-bit aligned register byte offset within tcu_regs_t.
 * @param value Raw 32-bit value to write.
 */
static inline void ll_tcu_reg_write(tcu_regs_t *tcux, uint32_t offset, uint32_t value)
{
    *((__IO uint32_t *)((uint8_t *)tcux + offset)) = value;
}

/**
 * @brief Read one TCU register by byte offset from a TCU instance base.
 * @param tcux Valid TCU register block pointer; must not be NULL.
 * @param offset 32-bit aligned register byte offset within tcu_regs_t.
 * @return Current register value.
 */
static inline uint32_t ll_tcu_reg_read(tcu_regs_t *tcux, uint32_t offset)
{
    return *((__IO uint32_t *)((uint8_t *)tcux + offset));
}

/**
 * @brief Trigger TCU software reset.
 * @param tcux Valid TCU register block pointer; must not be NULL.
 */
static inline void ll_tcu_soft_reset(tcu_regs_t *tcux)
{
    tcux->soft_rst = TCU_SOFT_RST_TRIGGER;
}

/**
 * @brief Read the TCU software reset status register.
 * @param tcux Valid TCU register block pointer; must not be NULL.
 * @return SOFT_RST_ST value.
 */
static inline uint32_t ll_tcu_soft_reset_status_get(tcu_regs_t *tcux)
{
    return tcux->soft_rst_st;
}

/**
 * @brief Clear TCU software reset status flags.
 * @param tcux Valid TCU register block pointer; must not be NULL.
 */
static inline void ll_tcu_soft_reset_status_clear(tcu_regs_t *tcux)
{
    tcux->soft_rst_st = TCU_SOFT_RST_STATUS;
}

/**
 * @brief Read TCU counter enable status.
 * @param tcux Valid TCU register block pointer; must not be NULL.
 * @return Counter status value.
 */
static inline uint32_t ll_tcu_cnt_status_get(tcu_regs_t *tcux)
{
    return tcux->cnt_status;
}

/**
 * @brief Enable counting for one or more TCU counters.
 * @param tcux Valid TCU register block pointer; must not be NULL.
 * @param channel_mask Channel bitmask for channels 0 through 7;
 *                     combine TCU_CHANNEL_FLAG(channel) bits and keep the value
 *                     within TCU_CHANNEL_FLAG_ALL.
 */
static inline void ll_tcu_cnt_enable(tcu_regs_t *tcux, uint32_t channel_mask)
{
    tcux->cnt_enable = channel_mask;
}

/**
 * @brief Disable counting for one or more TCU counters.
 * @param tcux Valid TCU register block pointer; must not be NULL.
 * @param channel_mask Channel bitmask for channels 0 through 7;
 *                     combine TCU_CHANNEL_FLAG(channel) bits and keep the value
 *                     within TCU_CHANNEL_FLAG_ALL.
 */
static inline void ll_tcu_cnt_disable(tcu_regs_t *tcux, uint32_t channel_mask)
{
    tcux->cnt_disable = channel_mask;
}

/**
 * @brief Read TCU channel clock status.
 * @param tcux Valid TCU register block pointer; must not be NULL.
 * @return Channel clock status value.
 */
static inline uint32_t ll_tcu_clock_status_get(tcu_regs_t *tcux)
{
    return tcux->clock_status;
}

/**
 * @brief Enable clocks for one or more TCU channels.
 * @param tcux Valid TCU register block pointer; must not be NULL.
 * @param channel_mask Channel bitmask for channels 0 through 7;
 *                     combine TCU_CHANNEL_FLAG(channel) bits and keep the value
 *                     within TCU_CHANNEL_FLAG_ALL.
 */
static inline void ll_tcu_clock_enable(tcu_regs_t *tcux, uint32_t channel_mask)
{
    tcux->clock_enable = channel_mask;
}

/**
 * @brief Disable clocks for one or more TCU channels.
 * @param tcux Valid TCU register block pointer; must not be NULL.
 * @param channel_mask Channel bitmask for channels 0 through 7;
 *                     combine TCU_CHANNEL_FLAG(channel) bits and keep the value
 *                     within TCU_CHANNEL_FLAG_ALL.
 */
static inline void ll_tcu_clock_disable(tcu_regs_t *tcux, uint32_t channel_mask)
{
    tcux->clock_disable = channel_mask;
}

/**
 * @brief Read TCU interrupt status flags.
 * @param tcux Valid TCU register block pointer; must not be NULL.
 * @return Interrupt status value.
 */
static inline uint32_t ll_tcu_interrupt_status_get(tcu_regs_t *tcux)
{
    return tcux->ir;
}

/**
 * @brief Set TCU interrupt status flags by software.
 * @param tcux Valid TCU register block pointer; must not be NULL.
 * @param interrupt_mask Interrupt flag bitmask; use TCU_FLAG_* helpers.
 */
static inline void ll_tcu_interrupt_status_set(tcu_regs_t *tcux, uint32_t interrupt_mask)
{
    tcux->ir_set = interrupt_mask;
}

/**
 * @brief Clear TCU interrupt status flags.
 * @param tcux Valid TCU register block pointer; must not be NULL.
 * @param interrupt_mask Interrupt flag bitmask; use TCU_FLAG_* helpers.
 */
static inline void ll_tcu_interrupt_status_clear(tcu_regs_t *tcux, uint32_t interrupt_mask)
{
    tcux->ir_clr = interrupt_mask;
}

/**
 * @brief Read TCU interrupt mask register.
 * @param tcux Valid TCU register block pointer; must not be NULL.
 * @return MASK_RD value.
 */
static inline uint32_t ll_tcu_interrupt_mask_get(tcu_regs_t *tcux)
{
    return tcux->ie;
}

/**
 * @brief Enable TCU interrupt sources.
 * @param tcux Valid TCU register block pointer; must not be NULL.
 * @param interrupt_mask Interrupt bitmask; use TCU_FLAG_* helpers.
 */
static inline void ll_tcu_interrupt_enable(tcu_regs_t *tcux, uint32_t interrupt_mask)
{
    tcux->ie_clr = interrupt_mask;
}

/**
 * @brief Disable TCU interrupt sources.
 * @param tcux Valid TCU register block pointer; must not be NULL.
 * @param interrupt_mask Interrupt bitmask; use TCU_FLAG_* helpers.
 */
static inline void ll_tcu_interrupt_disable(tcu_regs_t *tcux, uint32_t interrupt_mask)
{
    tcux->ie_set = interrupt_mask;
}

/**
 * @brief Read unmasked pending TCU interrupt sources.
 * @param tcux Valid TCU register block pointer; must not be NULL.
 * @return Pending interrupt mask.
 */
static inline uint32_t ll_tcu_interrupt_pending_get(tcu_regs_t *tcux)
{
    return tcux->ir & ~tcux->ie;
}

/**
 * @brief Read TCU channel status.
 * @param tcux Valid TCU register block pointer; must not be NULL.
 * @return STATUS_RD value.
 */
static inline uint32_t ll_tcu_status_get(tcu_regs_t *tcux)
{
    return tcux->status_rd;
}

/**
 * @brief Set TCU channel status bits by software.
 * @param tcux Valid TCU register block pointer; must not be NULL.
 * @param channel_mask Channel bitmask for channels 0 through 7;
 *                     combine TCU_CHANNEL_FLAG(channel) bits and keep the value
 *                     within TCU_CHANNEL_FLAG_ALL.
 */
static inline void ll_tcu_status_set(tcu_regs_t *tcux, uint32_t channel_mask)
{
    tcux->status_set = channel_mask;
}

/**
 * @brief Clear TCU channel status bits.
 * @param tcux Valid TCU register block pointer; must not be NULL.
 * @param channel_mask Channel bitmask for channels 0 through 7;
 *                     combine TCU_CHANNEL_FLAG(channel) bits and keep the value
 *                     within TCU_CHANNEL_FLAG_ALL.
 */
static inline void ll_tcu_status_clear(tcu_regs_t *tcux, uint32_t channel_mask)
{
    tcux->status_clr = channel_mask;
}

/**
 * @brief Program a TCU channel full compare value.
 * @param tcux Valid TCU register block pointer; must not be NULL.
 * @param channel_id Channel index, 0 through 7.
 * @param full_value FULL field value, 0 through 0xFFFF.
 */
static inline void ll_tcu_full_set(tcu_regs_t *tcux, uint8_t channel_id, uint32_t full_value)
{
    tcux->channel[channel_id].full = full_value;
}

/**
 * @brief Read a TCU channel full compare value.
 * @param tcux Valid TCU register block pointer; must not be NULL.
 * @param channel_id Channel index, 0 through 7.
 * @return FULL register value.
 */
static inline uint32_t ll_tcu_full_get(tcu_regs_t *tcux, uint8_t channel_id)
{
    return tcux->channel[channel_id].full;
}

/**
 * @brief Program a TCU channel half compare value.
 * @param tcux Valid TCU register block pointer; must not be NULL.
 * @param channel_id Channel index, 0 through 7.
 * @param half_value HALF field value, 0 through 0xFFFF.
 */
static inline void ll_tcu_half_set(tcu_regs_t *tcux, uint8_t channel_id, uint32_t half_value)
{
    tcux->channel[channel_id].half = half_value;
}

/**
 * @brief Read a TCU channel half compare value.
 * @param tcux Valid TCU register block pointer; must not be NULL.
 * @param channel_id Channel index, 0 through 7.
 * @return HALF register value.
 */
static inline uint32_t ll_tcu_half_get(tcu_regs_t *tcux, uint8_t channel_id)
{
    return tcux->channel[channel_id].half;
}

/**
 * @brief Program a TCU channel counter value.
 * @param tcux Valid TCU register block pointer; must not be NULL.
 * @param channel_id Channel index, 0 through 7.
 * @param count_value COUNT field value, 0 through 0xFFFF.
 */
static inline void ll_tcu_count_set(tcu_regs_t *tcux, uint8_t channel_id, uint32_t count_value)
{
    tcux->channel[channel_id].count = count_value;
}

/**
 * @brief Read a TCU channel counter value.
 * @param tcux Valid TCU register block pointer; must not be NULL.
 * @param channel_id Channel index, 0 through 7.
 * @return COUNT register value.
 */
static inline uint32_t ll_tcu_count_get(tcu_regs_t *tcux, uint8_t channel_id)
{
    return tcux->channel[channel_id].count;
}

/**
 * @brief Write a TCU channel control register.
 * @param tcux Valid TCU register block pointer; must not be NULL.
 * @param channel_id Channel index, 0 through 7.
 * @param control_value Raw CONTROL value.
 */
static inline void ll_tcu_control_set(tcu_regs_t *tcux, uint8_t channel_id, uint32_t control_value)
{
    tcux->channel[channel_id].control = control_value;
}

/**
 * @brief Read a TCU channel control register.
 * @param tcux Valid TCU register block pointer; must not be NULL.
 * @param channel_id Channel index, 0 through 7.
 * @return CONTROL value.
 */
static inline uint32_t ll_tcu_control_get(tcu_regs_t *tcux, uint8_t channel_id)
{
    return tcux->channel[channel_id].control;
}

/**
 * @brief Convert an actual TCU divider to the raw TPRE register value.
 * @param div Actual divider. Values 0 and 1 both select no division.
 * @return Raw TPRE register value.
 */
static inline uint32_t ll_tcu_prescaler_div_to_tpre(uint32_t div)
{
    return (div <= TCU_PRESCALER_DIV_NONE) ? 0U : ((div / 2U) - 1U);
}

/**
 * @brief Convert a raw TPRE register value to the actual TCU divider.
 * @param tpre Raw TPRE register value.
 * @return Actual divider. TPRE 0 means no division.
 */
static inline uint32_t ll_tcu_prescaler_tpre_to_div(uint32_t tpre)
{
    return (tpre == 0U) ? TCU_PRESCALER_DIV_NONE : ((tpre + 1U) * 2U);
}

/**
 * @brief Program a TCU channel prescaler value.
 * @param tcux Valid TCU register block pointer; must not be NULL.
 * @param channel_id Channel index, 0 through 7.
 * @param prescaler Prescaler register value. Use ll_tcu_prescaler_div_to_tpre(divider)
 *        when programming the TPRE field from an actual divider. TPRE 0 means
 *        no division, and TPRE n > 0 divides by (n + 1) * 2.
 */
static inline void ll_tcu_prescaler_set(tcu_regs_t *tcux, uint8_t channel_id, uint32_t prescaler)
{
    tcux->prescaler[channel_id] = prescaler;
}

/**
 * @brief Read a TCU channel prescaler value.
 * @param tcux Valid TCU register block pointer; must not be NULL.
 * @param channel_id Channel index, 0 through 7.
 * @return Prescaler register value. Use ll_tcu_prescaler_tpre_to_div() to convert
 *         the TPRE field to the actual divider.
 */
static inline uint32_t ll_tcu_prescaler_get(tcu_regs_t *tcux, uint8_t channel_id)
{
    return tcux->prescaler[channel_id];
}

/**
 * @brief Program a TCU channel count mode.
 * @param tcux Valid TCU register block pointer; must not be NULL.
 * @param channel_id Channel index, 0 through 7.
 * @param count_mode Count mode value; use TCU_COUNT_MODE_*.
 */
static inline void ll_tcu_count_mode_set(tcu_regs_t *tcux, uint8_t channel_id, uint8_t count_mode)
{
    TCU_WRITE_FIELD(tcux,
                    channel[channel_id].control,
                    TCU_CONTROL_COUNT_MODE_MASK,
                    TCU_CONTROL_COUNT_MODE_SHIFT,
                    count_mode);
}

/**
 * @brief Enable EXTAL as a TCU channel clock input.
 * @param tcux Valid TCU register block pointer; must not be NULL.
 * @param channel_id Channel index, 0 through 7.
 */
static inline void ll_tcu_extal_enable(tcu_regs_t *tcux, uint8_t channel_id)
{
    tcux->channel[channel_id].control |= TCU_CONTROL_EXT_EN;
}

/**
 * @brief Disable EXTAL as a TCU channel clock input.
 * @param tcux Valid TCU register block pointer; must not be NULL.
 * @param channel_id Channel index, 0 through 7.
 */
static inline void ll_tcu_extal_disable(tcu_regs_t *tcux, uint8_t channel_id)
{
    tcux->channel[channel_id].control &= ~((uint32_t)TCU_CONTROL_EXT_EN);
}

/**
 * @brief Program TCU channel clock edge counting.
 * @param tcux Valid TCU register block pointer; must not be NULL.
 * @param channel_id Channel index, 0 through 7.
 * @param edge Clock edge field value; use TCU_EDGE_*.
 */
static inline void ll_tcu_clock_edge_set(tcu_regs_t *tcux, uint8_t channel_id, uint8_t edge)
{
    TCU_WRITE_FIELD(tcux,
                    channel[channel_id].control,
                    TCU_CONTROL_CLK_EDGE_MASK,
                    TCU_CONTROL_CLK_EDGE_SHIFT,
                    edge);
}

/**
 * @brief Enable TCU channel GPIO0 input.
 * @param tcux Valid TCU register block pointer; must not be NULL.
 * @param channel_id Channel index, 0 through 7.
 */
static inline void ll_tcu_gpio0_enable(tcu_regs_t *tcux, uint8_t channel_id)
{
    tcux->channel[channel_id].control |= TCU_CONTROL_GPIO0_EN;
}

/**
 * @brief Disable TCU channel GPIO0 input.
 * @param tcux Valid TCU register block pointer; must not be NULL.
 * @param channel_id Channel index, 0 through 7.
 */
static inline void ll_tcu_gpio0_disable(tcu_regs_t *tcux, uint8_t channel_id)
{
    tcux->channel[channel_id].control &= ~((uint32_t)TCU_CONTROL_GPIO0_EN);
}

/**
 * @brief Program TCU channel GPIO0 edge counting.
 * @param tcux Valid TCU register block pointer; must not be NULL.
 * @param channel_id Channel index, 0 through 7.
 * @param edge GPIO0 edge field value; use TCU_EDGE_*.
 */
static inline void ll_tcu_gpio0_edge_set(tcu_regs_t *tcux, uint8_t channel_id, uint8_t edge)
{
    TCU_WRITE_FIELD(tcux,
                    channel[channel_id].control,
                    TCU_CONTROL_GPIO0_EDGE_MASK,
                    TCU_CONTROL_GPIO0_EDGE_SHIFT,
                    edge);
}

/**
 * @brief Enable TCU channel GPIO1 input.
 * @param tcux Valid TCU register block pointer; must not be NULL.
 * @param channel_id Channel index, 0 through 7.
 */
static inline void ll_tcu_gpio1_enable(tcu_regs_t *tcux, uint8_t channel_id)
{
    tcux->channel[channel_id].control |= TCU_CONTROL_GPIO1_EN;
}

/**
 * @brief Disable TCU channel GPIO1 input.
 * @param tcux Valid TCU register block pointer; must not be NULL.
 * @param channel_id Channel index, 0 through 7.
 */
static inline void ll_tcu_gpio1_disable(tcu_regs_t *tcux, uint8_t channel_id)
{
    tcux->channel[channel_id].control &= ~((uint32_t)TCU_CONTROL_GPIO1_EN);
}

/**
 * @brief Program TCU channel GPIO1 edge counting.
 * @param tcux Valid TCU register block pointer; must not be NULL.
 * @param channel_id Channel index, 0 through 7.
 * @param edge GPIO1 edge field value; use TCU_EDGE_*.
 */
static inline void ll_tcu_gpio1_edge_set(tcu_regs_t *tcux, uint8_t channel_id, uint8_t edge)
{
    TCU_WRITE_FIELD(tcux,
                    channel[channel_id].control,
                    TCU_CONTROL_GPIO1_EDGE_MASK,
                    TCU_CONTROL_GPIO1_EDGE_SHIFT,
                    edge);
}

/**
 * @brief Program TCU channel gate source.
 * @param tcux Valid TCU register block pointer; must not be NULL.
 * @param channel_id Channel index, 0 through 7.
 * @param gate_select Gate source value; use TCU_GATE_SEL_*.
 */
static inline void ll_tcu_gate_select_set(tcu_regs_t *tcux, uint8_t channel_id, uint8_t gate_select)
{
    TCU_WRITE_FIELD(tcux,
                    channel[channel_id].control,
                    TCU_CONTROL_GATE_SEL_MASK,
                    TCU_CONTROL_GATE_SEL_SHIFT,
                    gate_select);
}

/**
 * @brief Program TCU channel gate polarity.
 * @param tcux Valid TCU register block pointer; must not be NULL.
 * @param channel_id Channel index, 0 through 7.
 * @param polarity Gate polarity field value, 0 or 1.
 */
static inline void ll_tcu_gate_polarity_set(tcu_regs_t *tcux, uint8_t channel_id, uint8_t polarity)
{
    TCU_WRITE_FIELD(tcux,
                    channel[channel_id].control,
                    TCU_CONTROL_GATE_POLARITY,
                    TCU_CONTROL_GATE_POLARITY_SHIFT,
                    polarity);
}

/**
 * @brief Program TCU channel direction source.
 * @param tcux Valid TCU register block pointer; must not be NULL.
 * @param channel_id Channel index, 0 through 7.
 * @param direction_select Direction source value; use TCU_DIRECTION_SEL_*.
 */
static inline void ll_tcu_direction_select_set(tcu_regs_t *tcux,
                                               uint8_t channel_id,
                                               uint8_t direction_select)
{
    TCU_WRITE_FIELD(tcux,
                    channel[channel_id].control,
                    TCU_CONTROL_DIRECTION_SEL_MASK,
                    TCU_CONTROL_DIRECTION_SEL_SHIFT,
                    direction_select);
}

/**
 * @brief Program TCU channel direction polarity.
 * @param tcux Valid TCU register block pointer; must not be NULL.
 * @param channel_id Channel index, 0 through 7.
 * @param polarity Direction polarity field value, 0 or 1.
 */
static inline void ll_tcu_direction_polarity_set(tcu_regs_t *tcux, uint8_t channel_id, uint8_t polarity)
{
    TCU_WRITE_FIELD(tcux,
                    channel[channel_id].control,
                    TCU_CONTROL_DIRECTION_POLARITY,
                    TCU_CONTROL_DIRECTION_POLARITY_SHIFT,
                    polarity);
}

/**
 * @brief Enable TCU channel store input.
 * @param tcux Valid TCU register block pointer; must not be NULL.
 * @param channel_id Channel index, 0 through 7.
 */
static inline void ll_tcu_store_enable(tcu_regs_t *tcux, uint8_t channel_id)
{
    tcux->channel[channel_id].control |= TCU_CONTROL_STORE_EN;
}

/**
 * @brief Disable TCU channel store input.
 * @param tcux Valid TCU register block pointer; must not be NULL.
 * @param channel_id Channel index, 0 through 7.
 */
static inline void ll_tcu_store_disable(tcu_regs_t *tcux, uint8_t channel_id)
{
    tcux->channel[channel_id].control &= ~((uint32_t)TCU_CONTROL_STORE_EN);
}

/**
 * @brief Program TCU channel store edge.
 * @param tcux Valid TCU register block pointer; must not be NULL.
 * @param channel_id Channel index, 0 through 7.
 * @param edge Store edge field value; use TCU_EDGE_*.
 */
static inline void ll_tcu_store_edge_set(tcu_regs_t *tcux, uint8_t channel_id, uint8_t edge)
{
    TCU_WRITE_FIELD(tcux,
                    channel[channel_id].control,
                    TCU_CONTROL_STORE_EDGE_MASK,
                    TCU_CONTROL_STORE_EDGE_SHIFT,
                    edge);
}

/**
 * @brief Program TCU capture count.
 * @param tcux Valid TCU register block pointer; must not be NULL.
 * @param channel_id Capture channel index, 0 through 7.
 * @param capture_num Capture count field value, 0 through 0xFF.
 */
static inline void ll_tcu_capture_num_set(tcu_regs_t *tcux, uint8_t channel_id, uint8_t capture_num)
{
    TCU_WRITE_FIELD(tcux,
                    capture[channel_id],
                    TCU_CAPTURE_NUM_MASK,
                    TCU_CAPTURE_NUM_SHIFT,
                    capture_num);
}

/**
 * @brief Read TCU capture count.
 * @param tcux Valid TCU register block pointer; must not be NULL.
 * @param channel_id Capture channel index, 0 through 7.
 * @return Capture count field value.
 */
static inline uint32_t ll_tcu_capture_num_get(tcu_regs_t *tcux, uint8_t channel_id)
{
    return tcux->capture[channel_id] & TCU_CAPTURE_NUM_MASK;
}

/**
 * @brief Program TCU capture source.
 * @param tcux Valid TCU register block pointer; must not be NULL.
 * @param channel_id Capture channel index, 0 through 7.
 * @param source Capture source value; use TCU_CAPTURE_SEL_*.
 */
static inline void ll_tcu_capture_source_set(tcu_regs_t *tcux, uint8_t channel_id, uint8_t source)
{
    TCU_WRITE_FIELD(tcux,
                    capture[channel_id],
                    TCU_CAPTURE_SEL_MASK,
                    TCU_CAPTURE_SEL_SHIFT,
                    source);
}

/**
 * @brief Read TCU capture source.
 * @param tcux Valid TCU register block pointer; must not be NULL.
 * @param channel_id Capture channel index, 0 through 7.
 * @return Capture source field value.
 */
static inline uint32_t ll_tcu_capture_source_get(tcu_regs_t *tcux, uint8_t channel_id)
{
    return (tcux->capture[channel_id] & TCU_CAPTURE_SEL_MASK) >> TCU_CAPTURE_SEL_SHIFT;
}

/**
 * @brief Read TCU capture high-level duration.
 * @param tcux Valid TCU register block pointer; must not be NULL.
 * @param channel_id Capture channel index, 0 through 7.
 * @return Capture high-level duration field value.
 */
static inline uint32_t ll_tcu_capture_high_get(tcu_regs_t *tcux, uint8_t channel_id)
{
    return TCU_CAP_VALUE_HIGH(tcux->cap_value[channel_id]);
}

/**
 * @brief Read TCU capture period.
 * @param tcux Valid TCU register block pointer; must not be NULL.
 * @param channel_id Capture channel index, 0 through 7.
 * @return Capture period field value.
 */
static inline uint32_t ll_tcu_capture_period_get(tcu_regs_t *tcux, uint8_t channel_id)
{
    return TCU_CAP_VALUE_PERIOD(tcux->cap_value[channel_id]);
}

/**
 * @brief Program TCU channel GPIO0 filter value.
 * @param tcux Valid TCU register block pointer; must not be NULL.
 * @param channel_id Channel index, 0 through 7.
 * @param filter GPIO0 filter field value, 0 through 0x3FF.
 */
static inline void ll_tcu_filter_gpio0_set(tcu_regs_t *tcux, uint8_t channel_id, uint16_t filter)
{
    TCU_WRITE_FIELD(tcux,
                    filter_value[channel_id],
                    TCU_FILTER_GPIO0_MASK,
                    TCU_FILTER_GPIO0_SHIFT,
                    filter);
}

/**
 * @brief Read TCU channel GPIO0 filter value.
 * @param tcux Valid TCU register block pointer; must not be NULL.
 * @param channel_id Channel index, 0 through 7.
 * @return GPIO0 filter field value.
 */
static inline uint32_t ll_tcu_filter_gpio0_get(tcu_regs_t *tcux, uint8_t channel_id)
{
    return tcux->filter_value[channel_id] & TCU_FILTER_GPIO0_MASK;
}

/**
 * @brief Program TCU channel GPIO1 filter value.
 * @param tcux Valid TCU register block pointer; must not be NULL.
 * @param channel_id Channel index, 0 through 7.
 * @param filter GPIO1 filter field value, 0 through 0x3FF.
 */
static inline void ll_tcu_filter_gpio1_set(tcu_regs_t *tcux, uint8_t channel_id, uint16_t filter)
{
    TCU_WRITE_FIELD(tcux,
                    filter_value[channel_id],
                    TCU_FILTER_GPIO1_MASK,
                    TCU_FILTER_GPIO1_SHIFT,
                    filter);
}

/**
 * @brief Read TCU channel GPIO1 filter value.
 * @param tcux Valid TCU register block pointer; must not be NULL.
 * @param channel_id Channel index, 0 through 7.
 * @return GPIO1 filter field value.
 */
static inline uint32_t ll_tcu_filter_gpio1_get(tcu_regs_t *tcux, uint8_t channel_id)
{
    return (tcux->filter_value[channel_id] & TCU_FILTER_GPIO1_MASK) >> TCU_FILTER_GPIO1_SHIFT;
}

/**
 * @brief Read TCU store current value.
 * @param tcux Valid TCU register block pointer; must not be NULL.
 * @param channel_id Channel index, 0 through 7.
 * @return Store current value field.
 */
static inline uint32_t ll_tcu_store_current_get(tcu_regs_t *tcux, uint8_t channel_id)
{
    return TCU_STORE_VALUE_CURRENT(tcux->store_value[channel_id]);
}

/**
 * @brief Read TCU store previous value.
 * @param tcux Valid TCU register block pointer; must not be NULL.
 * @param channel_id Channel index, 0 through 7.
 * @return Store previous value field.
 */
static inline uint32_t ll_tcu_store_previous_get(tcu_regs_t *tcux, uint8_t channel_id)
{
    return TCU_STORE_VALUE_PREVIOUS(tcux->store_value[channel_id]);
}

/**
 * @brief Read TCU Hall state.
 * @param tcux Valid TCU register block pointer; must not be NULL.
 * @return HALL_STATE value.
 */
static inline uint32_t ll_tcu_hall_state_get(tcu_regs_t *tcux)
{
    return tcux->hall_state;
}

/**
 * @brief Read one TCU Hall state channel.
 * @param tcux Valid TCU register block pointer; must not be NULL.
 * @param channel_id Hall channel index, 0 through 7.
 * @return 0 if the channel state is low, 1 if it is high.
 */
static inline uint32_t ll_tcu_hall_state_channel_get(tcu_regs_t *tcux, uint8_t channel_id)
{
    return (tcux->hall_state >> channel_id) & 1U;
}

#ifdef __cplusplus
}
#endif

#endif /* LL_TCU_H */
