#include "hal_bus_monitor.h"

#include <stdint.h>
#include <string.h>

#include "im_check.h"
#include "im_log.h"
#include "ll_bus_monitor.h"

#if (CONFIG_SDK_ENABLE_DEBUG_HELPERS) && (CONFIG_BUS_MONITOR_ENABLE_DEBUG_HELPERS)
static void monitor_dump_reg(uint32_t offset, const char *name, uint32_t value)
{
    IM_LOGI("BUS_MONITOR[0x%03x] %-20s = 0x%08x", (unsigned int)offset, name, (unsigned int)value);
}
#endif

static hal_bus_monitor_handle_t *s_bus_monitor_handle;

static bool monitor_mode_is_valid(hal_bus_monitor_mode_t mode)
{
    return (mode == HAL_BUS_MONITOR_MODE_AUTO_STOP) || (mode == HAL_BUS_MONITOR_MODE_MANUAL_STOP);
}

static bool monitor_channel_mask_is_valid(uint32_t channel_mask)
{
    return ll_bus_monitor_is_channel_mask_valid(channel_mask);
}

static bool monitor_handle_is_valid(const hal_bus_monitor_handle_t *handle)
{
    return (handle != NULL) && handle->is_initialized && (handle == s_bus_monitor_handle);
}

static uint32_t monitor_auto_stop_mask(const hal_bus_monitor_handle_t *handle,
                                       uint32_t channel_mask)
{
    return handle->auto_mode_mask & channel_mask;
}

static bool monitor_channels_configured(const hal_bus_monitor_handle_t *handle,
                                        uint32_t channel_mask)
{
    return (handle->configured_mask & channel_mask) == channel_mask;
}

static uint64_t monitor_bytes_per_sec(uint32_t hit_num, uint32_t transfer_bytes,
                                      uint32_t channel_clock_hz, uint32_t val_clk_num)
{
    uint64_t transferred_bytes = (uint64_t)hit_num * transfer_bytes;
    uint64_t whole_bytes_per_sec;
    uint64_t fractional_bytes_per_sec;

    /* The remainder multiplication fits: remainder and clock are uint32_t. */
    if ((transferred_bytes / val_clk_num) > (UINT64_MAX / channel_clock_hz)) {
        return UINT64_MAX;
    }

    whole_bytes_per_sec      = (transferred_bytes / val_clk_num) * channel_clock_hz;
    fractional_bytes_per_sec = ((transferred_bytes % val_clk_num) * channel_clock_hz) / val_clk_num;
    if (whole_bytes_per_sec > (UINT64_MAX - fractional_bytes_per_sec)) {
        return UINT64_MAX;
    }

    return whole_bytes_per_sec + fractional_bytes_per_sec;
}

static void monitor_decode_axi_status(uint32_t raw, hal_bus_monitor_axi_debug_status_t *status_out)
{
    status_out->timeout_wr      = (raw & BUS_MONITOR_AXI_DBG_TIMEOUT_WR_MASK) != 0U;
    status_out->mismatch_id     = (uint8_t)((raw & BUS_MONITOR_AXI_DBG_MISMATCH_ID_MASK) >>
                                        BUS_MONITOR_AXI_DBG_MISMATCH_ID_SHIFT);
    status_out->mismatch_wr     = (raw & BUS_MONITOR_AXI_DBG_MISMATCH_WR_MASK) != 0U;
    status_out->exceed_range_rd = (raw & BUS_MONITOR_AXI_DBG_EXCEED_RANGE_RD_MASK) != 0U;
    status_out->exceed_range_wr = (raw & BUS_MONITOR_AXI_DBG_EXCEED_RANGE_WR_MASK) != 0U;
    status_out->exceed_4k_rd    = (raw & BUS_MONITOR_AXI_DBG_EXCEED_4K_RD_MASK) != 0U;
    status_out->exceed_4k_wr    = (raw & BUS_MONITOR_AXI_DBG_EXCEED_4K_WR_MASK) != 0U;
    status_out->busy_wr         = (raw & BUS_MONITOR_AXI_DBG_BUSY_WR_MASK) != 0U;
    status_out->busy_rd         = (raw & BUS_MONITOR_AXI_DBG_BUSY_RD_MASK) != 0U;
    status_out->rready          = (raw & BUS_MONITOR_AXI_DBG_RREADY_MASK) != 0U;
    status_out->rvalid          = (raw & BUS_MONITOR_AXI_DBG_RVALID_MASK) != 0U;
    status_out->wready          = (raw & BUS_MONITOR_AXI_DBG_WREADY_MASK) != 0U;
    status_out->wvalid          = (raw & BUS_MONITOR_AXI_DBG_WVALID_MASK) != 0U;
}

static void monitor_decode_ahb_status(uint32_t raw, hal_bus_monitor_ahb_debug_status_t *status_out)
{
    status_out->timeout_wr    = (raw & BUS_MONITOR_AHB_DBG_TIMEOUT_WR_MASK) != 0U;
    status_out->exceed_range  = (raw & BUS_MONITOR_AHB_DBG_EXCEED_RANGE_MASK) != 0U;
    status_out->exceed_4k     = (raw & BUS_MONITOR_AHB_DBG_EXCEED_4K_MASK) != 0U;
    status_out->mismatch_flag = (raw & BUS_MONITOR_AHB_DBG_MISMATCH_FLAG_MASK) != 0U;
    status_out->trans_busy    = (raw & BUS_MONITOR_AHB_DBG_TRANS_BUSY_MASK) != 0U;
    status_out->hready        = (raw & BUS_MONITOR_AHB_DBG_HREADY_MASK) != 0U;
    status_out->htrans =
        (uint8_t)((raw & BUS_MONITOR_AHB_DBG_HTRANS_MASK) >> BUS_MONITOR_AHB_DBG_HTRANS_SHIFT);
}

error_code_t hal_bus_monitor_init(hal_bus_monitor_handle_t *handle)
{
    IM_HAL_PARAM_CHECK_RETURN(handle != NULL, IM_ERR_INVALID_PARAM);

    if (s_bus_monitor_handle != NULL) {
        return IM_ERR_BUSY;
    }

    (void)memset(handle, 0, sizeof(*handle));
    ll_bus_monitor_disable_channels(BUS_MONITOR_CHANNEL_MASK_ALL);
    ll_bus_monitor_disable_done_irq(BUS_MONITOR_CHANNEL_MASK_ALL);
    ll_bus_monitor_clear_done_irq(BUS_MONITOR_CHANNEL_MASK_ALL);
    ll_bus_monitor_disable_debug();
    handle->is_initialized = true;
    s_bus_monitor_handle   = handle;
    return IM_OK;
}

error_code_t hal_bus_monitor_deinit(hal_bus_monitor_handle_t *handle)
{
    if (!monitor_handle_is_valid(handle)) {
        return IM_ERR_NOT_READY;
    }

    ll_bus_monitor_disable_channels(BUS_MONITOR_CHANNEL_MASK_ALL);
    ll_bus_monitor_disable_done_irq(BUS_MONITOR_CHANNEL_MASK_ALL);
    ll_bus_monitor_clear_done_irq(BUS_MONITOR_CHANNEL_MASK_ALL);
    ll_bus_monitor_disable_debug();
    s_bus_monitor_handle = NULL;
    (void)memset(handle, 0, sizeof(*handle));
    return IM_OK;
}

void hal_bus_monitor_channel_config_struct_init(hal_bus_monitor_channel_config_t *config)
{
    IM_HAL_PARAM_CHECK_RETURN_VOID(config != NULL);

    config->mode                       = HAL_BUS_MONITOR_MODE_MANUAL_STOP;
    config->auto_stop_threshold_cycles = 0U;
}

error_code_t hal_bus_monitor_channel_configure(hal_bus_monitor_handle_t *handle,
                                               hal_bus_monitor_channel_t channel,
                                               const hal_bus_monitor_channel_config_t *config)
{
    uint32_t channel_mask;

    if (!monitor_handle_is_valid(handle)) {
        return IM_ERR_NOT_READY;
    }
    IM_HAL_PARAM_CHECK_RETURN(config != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(ll_bus_monitor_is_channel_valid((uint32_t)channel),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(monitor_mode_is_valid(config->mode), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(((config->mode == HAL_BUS_MONITOR_MODE_AUTO_STOP) &&
                               (config->auto_stop_threshold_cycles != 0U)) ||
                                  ((config->mode == HAL_BUS_MONITOR_MODE_MANUAL_STOP) &&
                                   (config->auto_stop_threshold_cycles == 0U)),
                              IM_ERR_INVALID_PARAM);

    channel_mask = HAL_BUS_MONITOR_CHANNEL_MASK(channel);
    if ((handle->running_mask & channel_mask) != 0U) {
        return IM_ERR_BUSY;
    }

    if (config->mode == HAL_BUS_MONITOR_MODE_AUTO_STOP) {
        ll_bus_monitor_set_auto_mode(channel_mask);
        handle->auto_mode_mask |= channel_mask;
    } else {
        ll_bus_monitor_set_manual_mode(channel_mask);
        ll_bus_monitor_disable_done_irq(channel_mask);
        handle->auto_mode_mask &= ~channel_mask;
        handle->done_irq_mask &= ~channel_mask;
    }
    ll_bus_monitor_set_clk_threshold((uint32_t)channel, config->auto_stop_threshold_cycles);
    handle->configured_mask |= channel_mask;
    return IM_OK;
}

error_code_t hal_bus_monitor_start(hal_bus_monitor_handle_t *handle, uint32_t channel_mask)
{
    uint32_t auto_mask;

    if (!monitor_handle_is_valid(handle)) {
        return IM_ERR_NOT_READY;
    }
    IM_HAL_PARAM_CHECK_RETURN(monitor_channel_mask_is_valid(channel_mask), IM_ERR_INVALID_PARAM);

    if (!monitor_channels_configured(handle, channel_mask)) {
        return IM_ERR_NOT_READY;
    }
    if ((handle->running_mask & channel_mask) != 0U) {
        return IM_ERR_BUSY;
    }

    auto_mask = monitor_auto_stop_mask(handle, channel_mask);
    if ((auto_mask != 0U) && (handle->callback == NULL)) {
        return IM_ERR_NOT_READY;
    }
    ll_bus_monitor_clear_channels(channel_mask);
    if (auto_mask != 0U) {
        ll_bus_monitor_clear_done_irq(auto_mask);
        ll_bus_monitor_enable_done_irq(auto_mask);
        handle->done_irq_mask |= auto_mask;
    }
    ll_bus_monitor_enable_channels(channel_mask);
    handle->running_mask |= channel_mask;
    return IM_OK;
}

error_code_t hal_bus_monitor_stop(hal_bus_monitor_handle_t *handle, uint32_t channel_mask)
{
    if (!monitor_handle_is_valid(handle)) {
        return IM_ERR_NOT_READY;
    }
    IM_HAL_PARAM_CHECK_RETURN(monitor_channel_mask_is_valid(channel_mask), IM_ERR_INVALID_PARAM);

    if (((channel_mask & handle->auto_mode_mask) != 0U) ||
        ((handle->running_mask & channel_mask) != channel_mask)) {
        return IM_ERR_INVALID_PARAM;
    }

    ll_bus_monitor_disable_channels(channel_mask);
    handle->running_mask &= ~channel_mask;
    return IM_OK;
}

error_code_t hal_bus_monitor_abort(hal_bus_monitor_handle_t *handle, uint32_t channel_mask)
{
    uint32_t auto_mask;

    if (!monitor_handle_is_valid(handle)) {
        return IM_ERR_NOT_READY;
    }
    IM_HAL_PARAM_CHECK_RETURN(monitor_channel_mask_is_valid(channel_mask), IM_ERR_INVALID_PARAM);

    if ((handle->running_mask & channel_mask) != channel_mask) {
        return IM_ERR_NOT_READY;
    }

    auto_mask = monitor_auto_stop_mask(handle, channel_mask);
    ll_bus_monitor_disable_channels(channel_mask);
    if (auto_mask != 0U) {
        ll_bus_monitor_disable_done_irq(auto_mask);
        ll_bus_monitor_clear_done_irq(auto_mask);
        handle->done_irq_mask &= ~auto_mask;
    }
    handle->running_mask &= ~channel_mask;
    return IM_OK;
}

error_code_t hal_bus_monitor_counter_read(hal_bus_monitor_handle_t *handle,
                                          hal_bus_monitor_channel_t channel,
                                          hal_bus_monitor_counter_t *counter_out)
{
    if (!monitor_handle_is_valid(handle)) {
        return IM_ERR_NOT_READY;
    }
    IM_HAL_PARAM_CHECK_RETURN(counter_out != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(ll_bus_monitor_is_channel_valid((uint32_t)channel),
                              IM_ERR_INVALID_PARAM);

    counter_out->val_clk_num  = ll_bus_monitor_get_val_clk_num((uint32_t)channel);
    counter_out->wval_hit_num = ll_bus_monitor_get_wval_hit_num((uint32_t)channel);
    counter_out->rval_hit_num = ll_bus_monitor_get_rval_hit_num((uint32_t)channel);
    return IM_OK;
}

error_code_t hal_bus_monitor_irq_callback_register(hal_bus_monitor_handle_t *handle,
                                                   hal_bus_monitor_irq_callback_t callback,
                                                   void *user_ctx)
{
    if (!monitor_handle_is_valid(handle)) {
        return IM_ERR_NOT_READY;
    }

    if (handle->done_irq_mask != 0U) {
        return IM_ERR_BUSY;
    }
    handle->callback          = callback;
    handle->callback_user_ctx = (callback != NULL) ? user_ctx : NULL;
    return IM_OK;
}

void hal_bus_monitor_irq_handler(hal_bus_monitor_handle_t *handle)
{
    hal_bus_monitor_irq_callback_t callback;
    void *user_ctx;
    uint32_t done_mask;
    uint32_t pending_mask;

    if (!monitor_handle_is_valid(handle)) {
        return;
    }

    done_mask    = ll_bus_monitor_get_done_status();
    pending_mask = done_mask & handle->done_irq_mask;
    if (pending_mask != 0U) {
        ll_bus_monitor_disable_done_irq(pending_mask);
        ll_bus_monitor_clear_done_irq(pending_mask);
        handle->done_irq_mask &= ~pending_mask;
        handle->running_mask &= ~pending_mask;
    }
    callback = handle->callback;
    user_ctx = handle->callback_user_ctx;

    if ((pending_mask != 0U) && (callback != NULL)) {
        callback(handle, pending_mask, user_ctx);
    }
}

error_code_t hal_bus_monitor_bandwidth_calculate(hal_bus_monitor_channel_t channel,
                                                 const hal_bus_monitor_counter_t *counter,
                                                 uint32_t channel_clock_hz,
                                                 hal_bus_monitor_bandwidth_t *bandwidth_out)
{
    uint32_t transfer_bytes;

    IM_HAL_PARAM_CHECK_RETURN(counter != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(bandwidth_out != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(ll_bus_monitor_is_channel_valid((uint32_t)channel),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(channel_clock_hz != 0U, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(counter->val_clk_num != 0U, IM_ERR_INVALID_PARAM);

    transfer_bytes                     = ll_bus_monitor_is_axi_channel((uint32_t)channel) ? 8U : 4U;
    bandwidth_out->write_bytes_per_sec = monitor_bytes_per_sec(
        counter->wval_hit_num, transfer_bytes, channel_clock_hz, counter->val_clk_num);
    bandwidth_out->read_bytes_per_sec = monitor_bytes_per_sec(
        counter->rval_hit_num, transfer_bytes, channel_clock_hz, counter->val_clk_num);
    return IM_OK;
}

void hal_bus_monitor_debug_channel_config_struct_init(
    hal_bus_monitor_debug_channel_config_t *config)
{
    IM_HAL_PARAM_CHECK_RETURN_VOID(config != NULL);

    config->timeout_threshold_cycles = 0U;
    config->addr_start               = 0U;
    config->addr_end                 = UINT32_MAX;
}

error_code_t
hal_bus_monitor_debug_channel_configure(hal_bus_monitor_handle_t *handle,
                                        hal_bus_monitor_channel_t channel,
                                        const hal_bus_monitor_debug_channel_config_t *config)
{
    if (!monitor_handle_is_valid(handle)) {
        return IM_ERR_NOT_READY;
    }
    IM_HAL_PARAM_CHECK_RETURN(config != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(ll_bus_monitor_is_channel_valid((uint32_t)channel),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(config->timeout_threshold_cycles != 0U, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(config->addr_start <= config->addr_end, IM_ERR_INVALID_PARAM);

    if (ll_bus_monitor_get_debug_enable()) {
        return IM_ERR_BUSY;
    }

    ll_bus_monitor_set_debug_threshold((uint32_t)channel, config->timeout_threshold_cycles);
    ll_bus_monitor_set_debug_addr_start((uint32_t)channel, config->addr_start);
    ll_bus_monitor_set_debug_addr_end((uint32_t)channel, config->addr_end);
    return IM_OK;
}

error_code_t hal_bus_monitor_debug_enable(hal_bus_monitor_handle_t *handle)
{
    if (!monitor_handle_is_valid(handle)) {
        return IM_ERR_NOT_READY;
    }

    ll_bus_monitor_enable_debug();
    return IM_OK;
}

error_code_t hal_bus_monitor_debug_disable(hal_bus_monitor_handle_t *handle)
{
    if (!monitor_handle_is_valid(handle)) {
        return IM_ERR_NOT_READY;
    }

    ll_bus_monitor_disable_debug();
    return IM_OK;
}

error_code_t hal_bus_monitor_read_debug_snapshot(hal_bus_monitor_handle_t *handle,
                                                 hal_bus_monitor_debug_snapshot_t *snapshot_out)
{
    uint32_t channel;

    if (!monitor_handle_is_valid(handle)) {
        return IM_ERR_NOT_READY;
    }
    IM_HAL_PARAM_CHECK_RETURN(snapshot_out != NULL, IM_ERR_INVALID_PARAM);

    for (channel = 0U; channel < HAL_BUS_MONITOR_CHANNEL_COUNT; channel++) {
        snapshot_out->channel_raw[channel] = ll_bus_monitor_get_debug_channel_raw(channel);
    }
    snapshot_out->sort_raw    = ll_bus_monitor_get_debug_sort_raw();
    snapshot_out->system0_raw = ll_bus_monitor_get_debug_system0_raw();
    snapshot_out->system1_raw = ll_bus_monitor_get_debug_system1_raw();
    return IM_OK;
}

error_code_t hal_bus_monitor_regs_dump(void)
{
#if (CONFIG_SDK_ENABLE_DEBUG_HELPERS) && (CONFIG_BUS_MONITOR_ENABLE_DEBUG_HELPERS)
    const bus_monitor_regs_t *monitor = BUS_MONITOR;
    uint32_t channel;

    IM_LOGI("BUS_MONITOR register dump begin");
    IM_LOGI("BUS_MONITOR addr: 0x%08x", (unsigned int)(uintptr_t)monitor);
    monitor_dump_reg(0x100U, "CH_FUN_CTRL", monitor->ch_fun_ctrl);
    monitor_dump_reg(0x104U, "CH_INT_CTRL", monitor->ch_int_ctrl);
    monitor_dump_reg(0x108U, "CH_INT_STATE", monitor->ch_int_state);
    for (channel = 0U; channel < HAL_BUS_MONITOR_CHANNEL_COUNT; channel++) {
        monitor_dump_reg(0x110U + (channel * 4U), "CH_CLK_THRES", monitor->ch_clk_thres[channel]);
        monitor_dump_reg(0x140U + (channel * 4U), "VAL_CLK_NUM", monitor->val_clk_num[channel]);
        monitor_dump_reg(0x160U + (channel * 4U), "WVAL_HIT_NUM", monitor->wval_hit_num[channel]);
        monitor_dump_reg(0x180U + (channel * 4U), "RVAL_HIT_NUM", monitor->rval_hit_num[channel]);
    }
    monitor_dump_reg(0x1B0U, "DBG_TRANS_EN", monitor->dbg_trans_en);
    for (channel = 0U; channel < HAL_BUS_MONITOR_CHANNEL_COUNT; channel++) {
        monitor_dump_reg(0x1C0U + (channel * 4U), "DBG_DDRC_CH", monitor->dbg_ddrc_ch[channel]);
    }
    monitor_dump_reg(0x1E0U, "DBG_SORT", monitor->dbg_sort);
    monitor_dump_reg(0x1F0U, "DBG_SYSTEM_0", monitor->dbg_system_0);
    monitor_dump_reg(0x1F4U, "DBG_SYSTEM_1", monitor->dbg_system_1);
    for (channel = 0U; channel < HAL_BUS_MONITOR_CHANNEL_COUNT; channel++) {
        monitor_dump_reg(0x200U + (channel * 4U), "DBG_THRES", monitor->dbg_thres[channel]);
        monitor_dump_reg(0x220U + (channel * 4U), "DBG_ADDR_START",
                         monitor->dbg_addr_start[channel]);
        monitor_dump_reg(0x240U + (channel * 4U), "DBG_ADDR_END", monitor->dbg_addr_end[channel]);
    }
    IM_LOGI("BUS_MONITOR register dump end");
    return IM_OK;
#else
    return IM_ERR_UNSUPPORTED;
#endif
}

error_code_t
hal_bus_monitor_decode_debug_channel(hal_bus_monitor_channel_t channel, uint32_t raw,
                                     hal_bus_monitor_debug_channel_status_t *status_out)
{
    IM_HAL_PARAM_CHECK_RETURN(status_out != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(ll_bus_monitor_is_channel_valid((uint32_t)channel),
                              IM_ERR_INVALID_PARAM);

    status_out->type = ll_bus_monitor_is_axi_channel((uint32_t)channel)
                           ? HAL_BUS_MONITOR_CHANNEL_TYPE_AXI
                           : HAL_BUS_MONITOR_CHANNEL_TYPE_AHB;

    if (status_out->type == HAL_BUS_MONITOR_CHANNEL_TYPE_AXI) {
        monitor_decode_axi_status(raw, &status_out->detail.axi);
    } else {
        monitor_decode_ahb_status(raw, &status_out->detail.ahb);
    }
    return IM_OK;
}
