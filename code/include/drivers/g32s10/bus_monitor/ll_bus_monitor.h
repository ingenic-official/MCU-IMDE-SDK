/**
 * @file ll_bus_monitor.h
 * @brief Inline low-level helpers for the G32S10 Bus Monitor register block.
 */
#ifndef LL_BUS_MONITOR_H
#define LL_BUS_MONITOR_H

#include "bus_monitor_regs.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Check whether a channel index is supported.
 * @param channel Zero-based Bus Monitor channel index.
 * @return true when @p channel is in range, otherwise false.
 */
static inline bool ll_bus_monitor_is_channel_valid(uint32_t channel)
{
    return channel < BUS_MONITOR_CHANNEL_COUNT;
}

/**
 * @brief Check whether a channel mask is non-empty and contains only valid bits.
 * @param channel_mask Bus Monitor channel bitmask.
 * @return true when @p channel_mask selects at least one valid channel.
 */
static inline bool ll_bus_monitor_is_channel_mask_valid(uint32_t channel_mask)
{
    return (channel_mask != 0U) &&
           ((channel_mask & ~BUS_MONITOR_CHANNEL_MASK_ALL) == 0U);
}

/**
 * @brief Convert a channel index to a channel bitmask.
 * @param channel Zero-based Bus Monitor channel index.
 * @return Channel mask for @p channel, or 0 when the index is out of range.
 */
static inline uint32_t ll_bus_monitor_channel_mask_from_index(uint32_t channel)
{
    return ll_bus_monitor_is_channel_valid(channel) ? ((uint32_t)1U << channel) : 0U;
}

/**
 * @brief Check whether a channel is an AXI monitor channel.
 * @param channel Zero-based Bus Monitor channel index.
 * @return true for CH0-CH4 and CH7, otherwise false.
 */
static inline bool ll_bus_monitor_is_axi_channel(uint32_t channel)
{
    return (channel < 5U) || (channel == 7U);
}

/**
 * @brief Check whether a channel is an AHB monitor channel.
 * @param channel Zero-based Bus Monitor channel index.
 * @return true for CH5 and CH6, otherwise false.
 */
static inline bool ll_bus_monitor_is_ahb_channel(uint32_t channel)
{
    return (channel == 5U) || (channel == 6U);
}

/**
 * @brief Configure selected channels for automatic stop mode.
 * @param channel_mask Valid channel bitmask.
 */
static inline void ll_bus_monitor_set_auto_mode(uint32_t channel_mask)
{
    uint32_t value;

    value = BUS_MONITOR->ch_fun_ctrl;
    value &= ~BUS_MONITOR_CH_FUN_CLR_MASK;
    value &= ~(channel_mask << BUS_MONITOR_CH_FUN_MODE_SHIFT);
    BUS_MONITOR->ch_fun_ctrl = value;
}

/**
 * @brief Configure selected channels for manual stop mode.
 * @param channel_mask Valid channel bitmask.
 */
static inline void ll_bus_monitor_set_manual_mode(uint32_t channel_mask)
{
    uint32_t value;

    value = BUS_MONITOR->ch_fun_ctrl;
    value &= ~BUS_MONITOR_CH_FUN_CLR_MASK;
    value |= channel_mask << BUS_MONITOR_CH_FUN_MODE_SHIFT;
    BUS_MONITOR->ch_fun_ctrl = value;
}

/**
 * @brief Enable bandwidth monitoring on selected channels.
 * @param channel_mask Valid channel bitmask.
 */
static inline void ll_bus_monitor_enable_channels(uint32_t channel_mask)
{
    uint32_t value;

    value = BUS_MONITOR->ch_fun_ctrl;
    value &= ~BUS_MONITOR_CH_FUN_CLR_MASK;
    value |= channel_mask << BUS_MONITOR_CH_FUN_EN_SHIFT;
    BUS_MONITOR->ch_fun_ctrl = value;
}

/**
 * @brief Disable bandwidth monitoring on selected channels.
 * @param channel_mask Valid channel bitmask.
 */
static inline void ll_bus_monitor_disable_channels(uint32_t channel_mask)
{
    uint32_t value;

    value = BUS_MONITOR->ch_fun_ctrl;
    value &= ~BUS_MONITOR_CH_FUN_CLR_MASK;
    value &= ~(channel_mask << BUS_MONITOR_CH_FUN_EN_SHIFT);
    BUS_MONITOR->ch_fun_ctrl = value;
}

/**
 * @brief Clear bandwidth counters on selected channels.
 * @param channel_mask Valid channel bitmask.
 */
static inline void ll_bus_monitor_clear_channels(uint32_t channel_mask)
{
    uint32_t value;

    value = BUS_MONITOR->ch_fun_ctrl;
    value &= ~BUS_MONITOR_CH_FUN_CLR_MASK;
    BUS_MONITOR->ch_fun_ctrl = value;
    BUS_MONITOR->ch_fun_ctrl = value | (channel_mask << BUS_MONITOR_CH_FUN_CLR_SHIFT);
    BUS_MONITOR->ch_fun_ctrl = value;
}

/**
 * @brief Set one channel auto-stop clock threshold.
 * @param channel Zero-based Bus Monitor channel index.
 * @param threshold Clock threshold value.
 */
static inline void ll_bus_monitor_set_clk_threshold(uint32_t channel,
                                                    uint32_t threshold)
{
    BUS_MONITOR->ch_clk_thres[channel] = threshold;
}

/**
 * @brief Enable done interrupt for selected channels.
 * @param channel_mask Valid channel bitmask.
 */
static inline void ll_bus_monitor_enable_done_irq(uint32_t channel_mask)
{
    uint32_t value;

    value = BUS_MONITOR->ch_int_ctrl;
    value &= ~BUS_MONITOR_CH_INT_CLR_MASK;
    value |= channel_mask << BUS_MONITOR_CH_INT_EN_SHIFT;
    BUS_MONITOR->ch_int_ctrl = value;
}

/**
 * @brief Disable done interrupt for selected channels.
 * @param channel_mask Valid channel bitmask.
 */
static inline void ll_bus_monitor_disable_done_irq(uint32_t channel_mask)
{
    uint32_t value;

    value = BUS_MONITOR->ch_int_ctrl;
    value &= ~BUS_MONITOR_CH_INT_CLR_MASK;
    value &= ~(channel_mask << BUS_MONITOR_CH_INT_EN_SHIFT);
    BUS_MONITOR->ch_int_ctrl = value;
}

/**
 * @brief Clear done interrupt state for selected channels.
 * @param channel_mask Valid channel bitmask.
 */
static inline void ll_bus_monitor_clear_done_irq(uint32_t channel_mask)
{
    uint32_t value;

    value = BUS_MONITOR->ch_int_ctrl;
    value &= ~BUS_MONITOR_CH_INT_CLR_MASK;
    BUS_MONITOR->ch_int_ctrl = value;
    BUS_MONITOR->ch_int_ctrl = value | (channel_mask << BUS_MONITOR_CH_INT_CLR_SHIFT);
    BUS_MONITOR->ch_int_ctrl = value;
}

/**
 * @brief Read all channel done status bits.
 * @return Done status bitmask for CH0-CH7.
 */
static inline uint32_t ll_bus_monitor_get_done_status(void)
{
    return BUS_MONITOR->ch_int_state & BUS_MONITOR_CHANNEL_MASK_ALL;
}

/**
 * @brief Read one channel clock counter.
 * @param channel Zero-based Bus Monitor channel index.
 * @return Channel clock counter value.
 */
static inline uint32_t ll_bus_monitor_get_val_clk_num(uint32_t channel)
{
    return BUS_MONITOR->val_clk_num[channel];
}

/**
 * @brief Read one channel write-hit counter.
 * @param channel Zero-based Bus Monitor channel index.
 * @return Channel write-hit counter value.
 */
static inline uint32_t ll_bus_monitor_get_wval_hit_num(uint32_t channel)
{
    return BUS_MONITOR->wval_hit_num[channel];
}

/**
 * @brief Read one channel read-hit counter.
 * @param channel Zero-based Bus Monitor channel index.
 * @return Channel read-hit counter value.
 */
static inline uint32_t ll_bus_monitor_get_rval_hit_num(uint32_t channel)
{
    return BUS_MONITOR->rval_hit_num[channel];
}

/** @brief Enable Bus Monitor debug mode. */
static inline void ll_bus_monitor_enable_debug(void)
{
    BUS_MONITOR->dbg_trans_en |= BUS_MONITOR_DBG_TRANS_EN_DEBUG_EN_MASK;
}

/** @brief Disable Bus Monitor debug mode. */
static inline void ll_bus_monitor_disable_debug(void)
{
    BUS_MONITOR->dbg_trans_en &= ~BUS_MONITOR_DBG_TRANS_EN_DEBUG_EN_MASK;
}

/**
 * @brief Read Bus Monitor debug enable state.
 * @return true when debug mode is enabled, otherwise false.
 */
static inline bool ll_bus_monitor_get_debug_enable(void)
{
    return (BUS_MONITOR->dbg_trans_en &
            BUS_MONITOR_DBG_TRANS_EN_DEBUG_EN_MASK) != 0U;
}

/**
 * @brief Set one channel debug timeout threshold.
 * @param channel Zero-based Bus Monitor channel index.
 * @param threshold Debug timeout threshold.
 */
static inline void ll_bus_monitor_set_debug_threshold(uint32_t channel,
                                                      uint32_t threshold)
{
    BUS_MONITOR->dbg_thres[channel] = threshold;
}

/**
 * @brief Set one channel debug address range start.
 * @param channel Zero-based Bus Monitor channel index.
 * @param addr_start Inclusive start address.
 */
static inline void ll_bus_monitor_set_debug_addr_start(uint32_t channel,
                                                       uint32_t addr_start)
{
    BUS_MONITOR->dbg_addr_start[channel] = addr_start;
}

/**
 * @brief Set one channel debug address range end.
 * @param channel Zero-based Bus Monitor channel index.
 * @param addr_end Inclusive end address.
 */
static inline void ll_bus_monitor_set_debug_addr_end(uint32_t channel,
                                                     uint32_t addr_end)
{
    BUS_MONITOR->dbg_addr_end[channel] = addr_end;
}

/**
 * @brief Read one channel raw debug status register.
 * @param channel Zero-based Bus Monitor channel index.
 * @return Raw debug status value.
 */
static inline uint32_t ll_bus_monitor_get_debug_channel_raw(uint32_t channel)
{
    return BUS_MONITOR->dbg_ddrc_ch[channel];
}

/** @brief Read raw hang-order debug status. */
static inline uint32_t ll_bus_monitor_get_debug_sort_raw(void)
{
    return BUS_MONITOR->dbg_sort;
}

/** @brief Read raw system debug status 0. */
static inline uint32_t ll_bus_monitor_get_debug_system0_raw(void)
{
    return BUS_MONITOR->dbg_system_0;
}

/** @brief Read raw system debug status 1. */
static inline uint32_t ll_bus_monitor_get_debug_system1_raw(void)
{
    return BUS_MONITOR->dbg_system_1;
}

#ifdef __cplusplus
}
#endif

#endif /* LL_BUS_MONITOR_H */
