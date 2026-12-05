#include "hal_can.h"

#include <string.h>

#include "hal_cpm.h"
#include "im_check.h"
#include "im_field.h"
#include "im_irq.h"
#include "im_log.h"
#include "im_time.h"

#define HAL_CAN_RESET_STATE_TIMEOUT_US 1000U
#define HAL_CAN_NORMAL_READY_TIMEOUT_US 10000U

/* CANSLEN (self-loop) unlock key: register-level detail, HAL internal only. */
#define HAL_CAN_SELFLOOP_KEY 0x6U

typedef struct {
    can_regs_t *instance;
    uint32_t irq_id;
    hal_cpm_id_t gate;
    hal_cpm_id_t module_clock;
    hal_cpm_id_t module_clock_parent;
} hal_can_resource_t;

static const hal_can_resource_t s_hal_can_resources[] = {
    {
        .instance = CAN0,
        .irq_id = IRQ_CAN0,
        .gate = HAL_CPM_ID_GATE_CAN0,
        .module_clock = HAL_CPM_ID_CLK_CGU_CAN0,
        .module_clock_parent = HAL_CPM_ID_CLK_SCLK_A,
    },
    {
        .instance = CAN1,
        .irq_id = IRQ_CAN1,
        .gate = HAL_CPM_ID_GATE_CAN1,
        .module_clock = HAL_CPM_ID_CLK_CGU_CAN1,
        .module_clock_parent = HAL_CPM_ID_CLK_SCLK_A,
    },
};

static const hal_can_resource_t *hal_can_resource_get(const can_regs_t *instance)
{
    uint32_t index;

    for (index = 0U;
         index < (uint32_t)(sizeof(s_hal_can_resources) /
                            sizeof(s_hal_can_resources[0]));
         index++) {
        if (s_hal_can_resources[index].instance == instance) {
            return &s_hal_can_resources[index];
        }
    }

    return NULL;
}

static error_code_t hal_can_wait_reset_state(const can_regs_t *instance, uint32_t expected)
{
    uint64_t start_us = sys_time_get_us();

    for (;;) {
        if (ll_can_get_reset(instance) == expected) {
            return IM_OK;
        }
        if ((sys_time_get_us() - start_us) >=
            HAL_CAN_RESET_STATE_TIMEOUT_US) {
            return IM_ERR_TIMEOUT;
        }
    }
}

static bool hal_can_status_is_normal_ready(uint32_t status)
{
    return ((status & (CAN_STAT_TX_STATE_MASK |
                       CAN_STAT_RX_STATE_MASK)) == 0U) &&
           ((status & CAN_STAT_TX_BUF_STATUS_MASK) != 0U);
}

static error_code_t hal_can_wait_normal_ready(const hal_can_handle_t *handle)
{
    uint64_t start_us = sys_time_get_us();

    for (;;) {
        uint32_t status = ll_can_get_stat_raw(handle->instance);

        if ((ll_can_get_reset(handle->instance) == 0U) &&
            hal_can_status_is_normal_ready(status)) {
            return IM_OK;
        }
        if ((sys_time_get_us() - start_us) >=
            HAL_CAN_NORMAL_READY_TIMEOUT_US) {
            return IM_ERR_TIMEOUT;
        }
    }
}

static void hal_can_init_reset_state_prepare(hal_can_handle_t *handle)
{
    ll_can_set_all_irq_en(handle->instance, 0U);
    handle->irq_enable_mask = 0U;
    ll_can_disable_dma(handle->instance);
    ll_can_clear_tx_buf(handle->instance);
    ll_can_release_rx_buf(handle->instance);
    ll_can_clear_overrun(handle->instance);
    ll_can_reset_error_state(handle->instance, handle->config.error_warning_limit);
    (void)ll_can_read_and_clear_irq_status(handle->instance);
}

static bool hal_can_handle_is_valid(const hal_can_handle_t *handle)
{
    return (handle != NULL) && handle->is_initialized &&
           (hal_can_resource_get(handle->instance) != NULL);
}

static bool hal_can_field_value_is_valid(uint32_t value, uint32_t mask, uint32_t shift)
{
    return value <= (mask >> shift);
}

static bool hal_can_timing_is_valid(const hal_can_timing_t *timing)
{
    return (timing != NULL) &&
           hal_can_field_value_is_valid(timing->nominal.tseg1,
                                        CAN_BTR_TSEG1_MASK,
                                        CAN_BTR_TSEG1_SHIFT) &&
           hal_can_field_value_is_valid(timing->nominal.tseg2,
                                        CAN_BTR_TSEG2_MASK,
                                        CAN_BTR_TSEG2_SHIFT) &&
           hal_can_field_value_is_valid(timing->nominal.sjw,
                                        CAN_BTR_SJW_MASK,
                                        CAN_BTR_SJW_SHIFT) &&
           hal_can_field_value_is_valid(timing->nominal.divider,
                                        CAN_BTR_CANCS_MASK,
                                        CAN_BTR_CANCS_SHIFT) &&
           hal_can_field_value_is_valid(timing->data.tseg1,
                                        CAN_FDTR_FDTSEG1_MASK,
                                        CAN_FDTR_FDTSEG1_SHIFT) &&
           hal_can_field_value_is_valid(timing->data.tseg2,
                                        CAN_FDTR_FDTSEG2_MASK,
                                        CAN_FDTR_FDTSEG2_SHIFT) &&
           hal_can_field_value_is_valid(timing->data.sjw,
                                        CAN_FDTR_FDSJW_MASK,
                                        CAN_FDTR_FDSJW_SHIFT) &&
           hal_can_field_value_is_valid(timing->data.divider,
                                        CAN_FDTR_CANFDCS_MASK,
                                        CAN_FDTR_CANFDCS_SHIFT);
}

static bool hal_can_filter_is_valid(const hal_can_filter_t *filter)
{
    return (filter != NULL) && (filter->id <= CAN_AF_ID_MASK) && (filter->mask <= CAN_AF_MK_MASK);
}

static bool hal_can_config_is_valid(const hal_can_config_t *config)
{
    return (config != NULL) &&
           (hal_can_resource_get(config->instance) != NULL) &&
           (config->module_clock_hz != 0U) && hal_can_timing_is_valid(&config->timing);
}

static void hal_can_default_callback(hal_can_handle_t *handle, void *user_data)
{
    (void)handle;
    (void)user_data;
}

static void hal_can_default_callbacks_init(hal_can_handle_t *handle)
{
    handle->rx_ready_callback = hal_can_default_callback;
    handle->tx_complete_callback = hal_can_default_callback;
    handle->tx_free_callback = hal_can_default_callback;
    handle->dma_callback = hal_can_default_callback;
    handle->wakeup_callback = hal_can_default_callback;
    handle->error_callback = hal_can_default_callback;
    handle->overload_callback = hal_can_default_callback;
}

static void hal_can_apply_timing(can_regs_t *canx, const hal_can_timing_t *timing)
{
    ll_can_set_saw(canx, timing->triple_sampling ? 1U : 0U);
    ll_can_set_tseg2(canx, timing->nominal.tseg2);
    ll_can_set_tseg1(canx, timing->nominal.tseg1);
    ll_can_set_sjw(canx, timing->nominal.sjw);
    ll_can_set_cancs(canx, timing->nominal.divider);
    ll_can_set_fdtseg2(canx, timing->data.tseg2);
    ll_can_set_fdtseg1(canx, timing->data.tseg1);
    ll_can_set_fdsjw(canx, timing->data.sjw);
    ll_can_set_canfdcs(canx, timing->data.divider);
}

static void hal_can_apply_mode(can_regs_t *canx, const hal_can_config_t *config)
{
    if (config->fd_enable) {
        ll_can_enable_fd(canx);
    } else {
        ll_can_disable_fd(canx);
    }
    ll_can_set_fd_tol(canx, config->fd_tolerant ? 1U : 0U);
    ll_can_set_protocol_exception(canx, config->protocol_exception ? 1U : 0U);

    if (config->auto_recovery) {
        ll_can_enable_auto_recovery(canx);
    } else {
        ll_can_disable_auto_recovery(canx);
    }
    if (config->self_test) {
        ll_can_enable_self_test(canx);
    } else {
        ll_can_disable_self_test(canx);
    }
    if (config->listen_only) {
        ll_can_enable_listen_only(canx);
    } else {
        ll_can_disable_listen_only(canx);
    }
}

/*
 * The CAN clock mux has no glitch-free switch, so the parent is only written
 * when it has to change. HAL_CPM_ID_CLK_NONE keeps the current selection and
 * falls back to the resource default for a caller that left the field unset.
 */
static error_code_t hal_can_module_clock_parent_apply(const hal_can_resource_t *resource,
                                                      hal_cpm_id_t requested_parent,
                                                      hal_cpm_id_t *actual_parent_out)
{
    hal_cpm_id_t target_parent;
    hal_cpm_id_t current_parent;
    error_code_t ret;

    target_parent = (requested_parent != HAL_CPM_ID_CLK_NONE) ?
                    requested_parent : resource->module_clock_parent;

    ret = hal_cpm_clk_get_parent(resource->module_clock, &current_parent);
    if (ret != IM_OK) {
        return ret;
    }

    if (current_parent != target_parent) {
        ret = hal_cpm_clk_set_parent(resource->module_clock, target_parent);
        if (ret != IM_OK) {
            return ret;
        }

        ret = hal_cpm_clk_get_parent(resource->module_clock, &current_parent);
        if (ret != IM_OK) {
            return ret;
        }
    }

    if (actual_parent_out != NULL) {
        *actual_parent_out = current_parent;
    }
    return IM_OK;
}

static void hal_can_module_clock_release(const hal_can_resource_t *resource)
{
    (void)hal_cpm_clk_disable(resource->gate);
    (void)hal_cpm_clk_disable(resource->module_clock);
}

static error_code_t hal_can_module_clock_enable(hal_can_handle_t *handle)
{
    const hal_can_resource_t *resource;
    hal_cpm_id_t actual_parent = HAL_CPM_ID_CLK_NONE;
    uint32_t actual_rate_hz = 0U;
    error_code_t ret;

    resource = hal_can_resource_get(handle->instance);
    if (resource == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    ret = hal_cpm_clk_enable(resource->module_clock);
    if (ret == IM_OK) {
        ret = hal_can_module_clock_parent_apply(resource,
                                                handle->config.module_clock_parent,
                                                &actual_parent);
    }
    if (ret == IM_OK) {
        ret = hal_cpm_clk_set_rate_hz(resource->module_clock,
                                      handle->config.module_clock_hz);
    }
    if (ret == IM_OK) {
        ret = hal_cpm_clk_enable(resource->gate);
    }
    if (ret == IM_OK) {
        ret = hal_cpm_clk_get_rate_hz(resource->module_clock, &actual_rate_hz);
    }
#if defined(CONFIG_CPM_ENABLE_STUB)
    /*
     * The stub build never writes the clock tree, so there is nothing to read
     * back. The FPGA clock is fixed and the caller declares it through
     * module_clock_hz, which keeps the FPGA test flow usable.
     */
    if ((ret == IM_OK) && (actual_rate_hz == 0U)) {
        actual_rate_hz = handle->config.module_clock_hz;
    }
#else
    /* A zero read-back means the clock tree is not readable; accepting it
     * would silently program the wrong bit timing. */
    if ((ret == IM_OK) && (actual_rate_hz == 0U)) {
        ret = IM_ERR_NOT_READY;
    }
#endif
    if ((ret == IM_OK) && handle->config.require_exact_module_clock &&
        (actual_rate_hz != handle->config.module_clock_hz)) {
        ret = IM_ERR_UNSUPPORTED;
    }
    if (ret != IM_OK) {
        IM_LOGE("CAN module clock setup failed instance=%p parent=0x%04x "
                "requested=%lu actual=%lu err=%d",
                (void *)handle->instance,
                (unsigned int)handle->config.module_clock_parent,
                (unsigned long)handle->config.module_clock_hz,
                (unsigned long)actual_rate_hz,
                (int)ret);
        hal_can_module_clock_release(resource);
        handle->module_clock_parent = HAL_CPM_ID_CLK_NONE;
        handle->module_clock_hz = 0U;
        return ret;
    }

    handle->module_clock_parent = actual_parent;
    handle->module_clock_hz = actual_rate_hz;
    return IM_OK;
}

static error_code_t hal_can_module_clock_disable(hal_can_handle_t *handle)
{
    const hal_can_resource_t *resource;
    error_code_t first_ret;
    error_code_t ret;

    resource = hal_can_resource_get(handle->instance);
    if (resource == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    first_ret = hal_cpm_clk_disable(resource->gate);
    ret = hal_cpm_clk_disable(resource->module_clock);
    handle->module_clock_parent = HAL_CPM_ID_CLK_NONE;
    handle->module_clock_hz = 0U;
    return (first_ret != IM_OK) ? first_ret : ret;
}

static void hal_can_record_irq_errors(hal_can_handle_t *handle, uint32_t events)
{
    if ((events & (uint32_t)HAL_CAN_IRQ_ERROR_WARNING) != 0U) {
        handle->error_code |= (uint32_t)HAL_CAN_ERROR_WARNING;
    }
    if ((events & (uint32_t)HAL_CAN_IRQ_OVERRUN) != 0U) {
        handle->error_code |= (uint32_t)HAL_CAN_ERROR_OVERRUN;
    }
    if ((events & (uint32_t)HAL_CAN_IRQ_BUS_OFF) != 0U) {
        handle->error_code |= (uint32_t)HAL_CAN_ERROR_BUS_OFF;
    }
    if ((events & (uint32_t)HAL_CAN_IRQ_ERROR_PASSIVE) != 0U) {
        handle->error_code |= (uint32_t)HAL_CAN_ERROR_PASSIVE;
    }
    if ((events & (uint32_t)HAL_CAN_IRQ_ARB_LOST) != 0U) {
        handle->error_code |= (uint32_t)HAL_CAN_ERROR_ARB_LOST;
    }
    if ((events & (uint32_t)HAL_CAN_IRQ_BUS_ERROR) != 0U) {
        handle->error_code |= (uint32_t)HAL_CAN_ERROR_BUS;
    }
}

void hal_can_filter_struct_init(hal_can_filter_t *filter)
{
    IM_HAL_PARAM_CHECK_RETURN_VOID(filter != NULL);
    filter->id = 0U;
    filter->mask = HAL_CAN_FILTER_ACCEPT_ALL;
}

void hal_can_config_struct_init(hal_can_config_t *config)
{
    IM_HAL_PARAM_CHECK_RETURN_VOID(config != NULL);

    (void)memset(config, 0, sizeof(*config));
    config->instance = CAN0;
    config->module_clock_parent = HAL_CPM_ID_CLK_SCLK_A;
    config->module_clock_hz = HAL_CAN_DEFAULT_MODULE_CLOCK_HZ;
    config->require_exact_module_clock = false;
    config->timing.nominal.tseg1 = 14U;
    config->timing.nominal.tseg2 = 7U;
    config->timing.nominal.sjw = 3U;
    config->timing.data = config->timing.nominal;
    config->fd_enable = true;
    config->error_warning_limit = HAL_CAN_DEFAULT_ERROR_LIMIT;
}

error_code_t hal_can_instance_index_get(const can_regs_t *canx, uint32_t *index_out)
{
    uint32_t index;

    IM_HAL_PARAM_CHECK_RETURN(canx != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(index_out != NULL, IM_ERR_INVALID_PARAM);

    for (index = 0U; index < HAL_CAN_INSTANCE_COUNT; index++) {
        if (s_hal_can_resources[index].instance == canx) {
            *index_out = index;
            return IM_OK;
        }
    }

    return IM_ERR_INVALID_PARAM;
}

error_code_t hal_can_init(hal_can_handle_t *handle, const hal_can_config_t *config)
{
    uint32_t index;
    error_code_t ret;

    IM_HAL_PARAM_CHECK_RETURN(handle != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_can_config_is_valid(config), IM_ERR_INVALID_PARAM);

    (void)memset(handle, 0, sizeof(*handle));
    handle->instance = config->instance;
    handle->config = *config;

    ret = hal_can_module_clock_enable(handle);
    if (ret != IM_OK) {
        (void)memset(handle, 0, sizeof(*handle));
        return ret;
    }

    ll_can_enter_reset(handle->instance);
    ret = hal_can_wait_reset_state(handle->instance, 1U);
    if (ret != IM_OK) {
        IM_LOGE("CAN failed to enter reset for init instance=%p "
                "mode=0x%08lx stat=0x%08lx err=0x%08lx",
                (void *)handle->instance,
                (unsigned long)ll_can_get_mode_raw(handle->instance),
                (unsigned long)ll_can_get_stat_raw(handle->instance),
                (unsigned long)ll_can_get_err_raw(handle->instance));
        (void)hal_can_module_clock_disable(handle);
        (void)memset(handle, 0, sizeof(*handle));
        return ret;
    }

    hal_can_init_reset_state_prepare(handle);

    ll_can_set_rxcnt4(handle->instance, 1U);
    hal_can_apply_mode(handle->instance, config);

    hal_can_apply_timing(handle->instance, &config->timing);

    for (index = 0U; index < HAL_CAN_FILTER_COUNT; index++) {
        ll_can_set_filter_id(handle->instance, index, 0U);
        ll_can_set_filter_mask(handle->instance,
                               index,
                               HAL_CAN_FILTER_ACCEPT_ALL);
    }
    ll_can_set_filter_en(handle->instance, 1U);

    handle->error_code = HAL_CAN_ERROR_NONE;
    hal_can_default_callbacks_init(handle);
    handle->is_initialized = true;
    return IM_OK;
}

error_code_t hal_can_deinit(hal_can_handle_t *handle)
{
    error_code_t ret;

    IM_HAL_PARAM_CHECK_RETURN(hal_can_handle_is_valid(handle),
                              IM_ERR_INVALID_PARAM);

    if (ll_can_get_reset(handle->instance) == 0U) {
        ret = hal_can_disable(handle);
        if (ret != IM_OK) {
            return ret;
        }
    }
    if (handle->irq_registered) {
        ret = hal_can_irq_unregister(handle);
        if (ret != IM_OK) {
            return ret;
        }
    }
    handle->error_code = HAL_CAN_ERROR_NONE;
    handle->is_initialized = false;
    ret = hal_can_module_clock_disable(handle);
    return ret;
}

error_code_t hal_can_enable(hal_can_handle_t *handle)
{
    error_code_t ret;

    IM_HAL_PARAM_CHECK_RETURN(hal_can_handle_is_valid(handle),
                              IM_ERR_INVALID_PARAM);

    if (ll_can_get_reset(handle->instance) == 0U) {
        return IM_ERR_BUSY;
    }

    (void)ll_can_read_and_clear_irq_status(handle->instance);
    ll_can_exit_reset(handle->instance);
    ret = hal_can_wait_reset_state(handle->instance, 0U);
    if (ret == IM_OK) {
        ret = hal_can_wait_normal_ready(handle);
    }
    if (ret != IM_OK) {
        IM_LOGE("CAN failed to enter normal state instance=%p "
                "mode=0x%08lx stat=0x%08lx err=0x%08lx",
                (void *)handle->instance,
                (unsigned long)ll_can_get_mode_raw(handle->instance),
                (unsigned long)ll_can_get_stat_raw(handle->instance),
                (unsigned long)ll_can_get_err_raw(handle->instance));
    }
    return ret;
}

error_code_t hal_can_disable(hal_can_handle_t *handle)
{
    error_code_t ret;

    IM_HAL_PARAM_CHECK_RETURN(hal_can_handle_is_valid(handle),
                              IM_ERR_INVALID_PARAM);

    ll_can_set_all_irq_en(handle->instance, 0U);
    handle->irq_enable_mask = 0U;

    if (ll_can_get_reset(handle->instance) == 0U) {
        ll_can_enter_reset(handle->instance);
        ret = hal_can_wait_reset_state(handle->instance, 1U);
        if (ret != IM_OK) {
            IM_LOGE("CAN failed to enter reset mode instance=%p "
                    "mode=0x%08lx stat=0x%08lx err=0x%08lx",
                    (void *)handle->instance,
                    (unsigned long)ll_can_get_mode_raw(handle->instance),
                    (unsigned long)ll_can_get_stat_raw(handle->instance),
                    (unsigned long)ll_can_get_err_raw(handle->instance));
            return ret;
        }
    }

    /*
     * Stop sequence: mask CAN interrupts, enter RSTM, and clear the
     * error/interrupt state only. Do not issue CTB/RRB here.
     * The SPEC defines RRB as releasing a frame after its RX window has been
     * read; an unconditional shutdown-time RRB can race the RX FIFO state
     * machine.  Also leave DMAEN unchanged until im_can_shutdown() has
     * stopped RX PDMA and calls hal_can_dma_request_config(..., 0).
     */
    ll_can_reset_error_state(handle->instance,
                             handle->config.error_warning_limit);
    (void)ll_can_read_and_clear_irq_status(handle->instance);
    return IM_OK;
}

error_code_t hal_can_set_timing(hal_can_handle_t *handle, const hal_can_timing_t *timing)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_can_handle_is_valid(handle), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_can_timing_is_valid(timing), IM_ERR_INVALID_PARAM);

    if (ll_can_get_reset(handle->instance) == 0U) {
        return IM_ERR_BUSY;
    }

    hal_can_apply_timing(handle->instance, timing);
    handle->config.timing = *timing;
    return IM_OK;
}

error_code_t hal_can_set_selfloop(hal_can_handle_t *handle, bool enable)
{
    bool is_enabled = false;
    error_code_t ret;

    IM_HAL_PARAM_CHECK_RETURN(hal_can_handle_is_valid(handle), IM_ERR_INVALID_PARAM);

    if (ll_can_get_reset(handle->instance) == 0U) {
        return IM_ERR_BUSY;
    }

    /* CANSLEN rejects writes until the security key has been loaded. */
    ll_can_set_sl_key(handle->instance, HAL_CAN_SELFLOOP_KEY);
    if (enable) {
        ll_can_set_tx_off(handle->instance, 1U);
        ll_can_set_sl_key(handle->instance, HAL_CAN_SELFLOOP_KEY);
        ll_can_enable_selfloop(handle->instance);
        /* No other node acknowledges a looped-back frame. */
        ll_can_enable_self_test(handle->instance);
    } else {
        ll_can_set_tx_off(handle->instance, 0U);
        ll_can_set_sl_key(handle->instance, HAL_CAN_SELFLOOP_KEY);
        ll_can_disable_selfloop(handle->instance);
        if (handle->config.self_test) {
            ll_can_enable_self_test(handle->instance);
        } else {
            ll_can_disable_self_test(handle->instance);
        }
    }

    ret = hal_can_is_selfloop_enabled(handle, &is_enabled);
    if (ret != IM_OK) {
        return ret;
    }
    return (is_enabled == enable) ? IM_OK : IM_ERR_IO;
}

error_code_t hal_can_is_selfloop_enabled(const hal_can_handle_t *handle,
                                         bool *enabled_out)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_can_handle_is_valid(handle), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(enabled_out != NULL, IM_ERR_INVALID_PARAM);

    /* Self-looping only works when the TX output is parked high and the
       controller tolerates the missing acknowledgement. */
    *enabled_out =
        (((ll_can_get_sl_raw(handle->instance) & CAN_SL_SELFLOOP_MASK) != 0U) &&
         (ll_can_get_tx_off(handle->instance) != 0U) &&
         ((ll_can_get_mode_raw(handle->instance) & CAN_MODE_SELF_TEST_MASK) != 0U));
    return IM_OK;
}

error_code_t hal_can_self_rx_request(hal_can_handle_t *handle)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_can_handle_is_valid(handle), IM_ERR_INVALID_PARAM);

    if (ll_can_get_reset(handle->instance) != 0U) {
        return IM_ERR_NOT_READY;
    }
    if (ll_can_get_bus_off(handle->instance) != 0U) {
        return IM_ERR_NOT_READY;
    }

    ll_can_self_rx_req(handle->instance);
    return IM_OK;
}

error_code_t hal_can_status_get(const hal_can_handle_t *handle, uint32_t *status_out)
{
    uint32_t raw_status;
    uint32_t status = 0U;

    IM_HAL_PARAM_CHECK_RETURN(hal_can_handle_is_valid(handle), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(status_out != NULL, IM_ERR_INVALID_PARAM);

    raw_status = ll_can_get_stat_raw(handle->instance);
    if ((raw_status & CAN_STAT_RX_BUF_STATUS_MASK) != 0U) {
        status |= (uint32_t)HAL_CAN_STATUS_RX_READY;
    }
    if ((raw_status & CAN_STAT_OVERRUN_MASK) != 0U) {
        status |= (uint32_t)HAL_CAN_STATUS_OVERRUN;
    }
    if ((raw_status & CAN_STAT_TX_BUF_STATUS_MASK) != 0U) {
        status |= (uint32_t)HAL_CAN_STATUS_TX_BUFFER_FREE;
    }
    if ((raw_status & CAN_STAT_TX_COMPLETE_MASK) != 0U) {
        status |= (uint32_t)HAL_CAN_STATUS_TX_COMPLETE;
    }
    if ((raw_status & CAN_STAT_RX_STATE_MASK) != 0U) {
        status |= (uint32_t)HAL_CAN_STATUS_RX_BUSY;
    }
    if ((raw_status & CAN_STAT_TX_STATE_MASK) != 0U) {
        status |= (uint32_t)HAL_CAN_STATUS_TX_BUSY;
    }
    if ((raw_status & CAN_STAT_ERROR_STATE_MASK) != 0U) {
        status |= (uint32_t)HAL_CAN_STATUS_ERROR_WARNING;
    }
    if ((raw_status & CAN_STAT_BUS_OFF_MASK) != 0U) {
        status |= (uint32_t)HAL_CAN_STATUS_BUS_OFF;
    }
    if ((raw_status & CAN_STAT_TX_FREE_MASK) != 0U) {
        status |= (uint32_t)HAL_CAN_STATUS_TX_FREE;
    }
    if (ll_can_get_reset(handle->instance) != 0U) {
        status |= (uint32_t)HAL_CAN_STATUS_RESET;
    }

    *status_out = status;
    return IM_OK;
}

error_code_t hal_can_status_clear(hal_can_handle_t *handle, uint32_t status_mask)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_can_handle_is_valid(handle), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN((status_mask & ~(uint32_t)HAL_CAN_STATUS_OVERRUN) == 0U,
                              IM_ERR_INVALID_PARAM);

    if ((status_mask & (uint32_t)HAL_CAN_STATUS_OVERRUN) != 0U) {
        ll_can_clear_overrun(handle->instance);
    }
    return IM_OK;
}

error_code_t hal_can_error_get(const hal_can_handle_t *handle, uint32_t *error_out)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_can_handle_is_valid(handle), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(error_out != NULL, IM_ERR_INVALID_PARAM);

    *error_out = handle->error_code;
    return IM_OK;
}

error_code_t hal_can_error_clear(hal_can_handle_t *handle)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_can_handle_is_valid(handle), IM_ERR_INVALID_PARAM);
    handle->error_code = HAL_CAN_ERROR_NONE;
    return IM_OK;
}

error_code_t hal_can_error_state_reset(hal_can_handle_t *handle)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_can_handle_is_valid(handle), IM_ERR_INVALID_PARAM);
    if (ll_can_get_reset(handle->instance) == 0U) {
        return IM_ERR_BUSY;
    }

    ll_can_reset_error_state(handle->instance, handle->config.error_warning_limit);
    handle->error_code = HAL_CAN_ERROR_NONE;
    return IM_OK;
}

error_code_t hal_can_error_counters_get(const hal_can_handle_t *handle,
                                        uint32_t *tx_error_count_out,
                                        uint32_t *rx_error_count_out)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_can_handle_is_valid(handle), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(tx_error_count_out != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(rx_error_count_out != NULL, IM_ERR_INVALID_PARAM);

    *tx_error_count_out = ll_can_get_tx_err_cnt(handle->instance);
    *rx_error_count_out = ll_can_get_rx_err_cnt(handle->instance);
    return IM_OK;
}

error_code_t hal_can_error_counters_set(hal_can_handle_t *handle,
                                        uint32_t tx_error_count,
                                        uint32_t rx_error_count)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_can_handle_is_valid(handle), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(tx_error_count <= HAL_CAN_ERROR_COUNTER_MAX,
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(rx_error_count <= HAL_CAN_ERROR_COUNTER_MAX,
                              IM_ERR_INVALID_PARAM);

    if (ll_can_get_reset(handle->instance) == 0U) {
        return IM_ERR_BUSY;
    }

    ll_can_set_tx_err_cnt(handle->instance, tx_error_count);
    ll_can_set_rx_err_cnt(handle->instance, rx_error_count);
    return IM_OK;
}

error_code_t hal_can_filter_config(hal_can_handle_t *handle,
                                   uint32_t index,
                                   const hal_can_filter_t *filter)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_can_handle_is_valid(handle), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN((index < HAL_CAN_FILTER_COUNT) && hal_can_filter_is_valid(filter),
                              IM_ERR_INVALID_PARAM);

    if (ll_can_get_reset(handle->instance) == 0U) {
        return IM_ERR_BUSY;
    }

    ll_can_set_filter_id(handle->instance, index, filter->id);
    ll_can_set_filter_mask(handle->instance, index, filter->mask);
    return IM_OK;
}

error_code_t hal_can_filter_enable(hal_can_handle_t *handle, uint32_t index)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_can_handle_is_valid(handle), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(index < HAL_CAN_FILTER_COUNT, IM_ERR_INVALID_PARAM);
    if (ll_can_get_reset(handle->instance) == 0U) {
        return IM_ERR_BUSY;
    }

    ll_can_enable_filter(handle->instance, index);
    return IM_OK;
}

error_code_t hal_can_filter_disable(hal_can_handle_t *handle, uint32_t index)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_can_handle_is_valid(handle), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(index < HAL_CAN_FILTER_COUNT, IM_ERR_INVALID_PARAM);
    if (ll_can_get_reset(handle->instance) == 0U) {
        return IM_ERR_BUSY;
    }

    ll_can_disable_filter(handle->instance, index);
    return IM_OK;
}

error_code_t hal_can_tx_frame_info_encode(const hal_can_frame_info_t *info,
                                          uint32_t *frame_info_out)
{
    uint32_t frame_info = 0U;

    IM_HAL_PARAM_CHECK_RETURN(info != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(frame_info_out != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(info->dlc <= 15U, IM_ERR_INVALID_PARAM);

    frame_info = im_field_write_32(frame_info,
                                   CAN_TFIR_FRAME_FORMAT_MASK,
                                   CAN_TFIR_FRAME_FORMAT_SHIFT,
                                   info->is_extended ? 1U : 0U);
    frame_info = im_field_write_32(frame_info,
                                   CAN_TFIR_REMOTE_FRAME_MASK,
                                   CAN_TFIR_REMOTE_FRAME_SHIFT,
                                   info->is_remote ? 1U : 0U);
    frame_info = im_field_write_32(frame_info,
                                   CAN_TFIR_DLC_MASK,
                                   CAN_TFIR_DLC_SHIFT,
                                   info->dlc);
    frame_info = im_field_write_32(frame_info,
                                   CAN_TFIR_FD_MASK,
                                   CAN_TFIR_FD_SHIFT,
                                   info->is_fd ? 1U : 0U);
    frame_info = im_field_write_32(frame_info,
                                   CAN_TFIR_BRS_MASK,
                                   CAN_TFIR_BRS_SHIFT,
                                   info->brs ? 1U : 0U);
    *frame_info_out = frame_info;
    return IM_OK;
}

error_code_t hal_can_rx_frame_info_decode(uint32_t frame_info,
                                          hal_can_frame_info_t *info_out)
{
    IM_HAL_PARAM_CHECK_RETURN(info_out != NULL, IM_ERR_INVALID_PARAM);

    (void)memset(info_out, 0, sizeof(*info_out));
    info_out->dlc = im_field_read_32(frame_info,
                                     CAN_RFIR_DLC_MASK,
                                     CAN_RFIR_DLC_SHIFT);
    info_out->filter_match = im_field_read_32(frame_info,
                                              CAN_RFIR_RX_FILTER_MASK,
                                              CAN_RFIR_RX_FILTER_SHIFT);
    info_out->is_extended =
        (frame_info & CAN_RFIR_FRAME_FORMAT_MASK) != 0U;
    info_out->is_remote =
        (frame_info & CAN_RFIR_REMOTE_FRAME_TRANS_REQ_MASK) != 0U;
    info_out->is_fd = (frame_info & CAN_RFIR_FD_FORMAT_MASK) != 0U;
    info_out->brs = (frame_info & CAN_RFIR_BRS_MASK) != 0U;
    info_out->esi = (frame_info & CAN_RFIR_ESI_MASK) != 0U;
    return IM_OK;
}

uint32_t hal_can_rx_id_decode(uint32_t raw_id)
{
    return raw_id & CAN_RXID_MASK;
}

error_code_t hal_can_tx_image_write(hal_can_handle_t *handle, const hal_can_frame_image_t *image)
{
    uint32_t index;

    IM_HAL_PARAM_CHECK_RETURN(hal_can_handle_is_valid(handle), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(image != NULL, IM_ERR_INVALID_PARAM);
    if (ll_can_get_reset(handle->instance) != 0U) {
        return IM_ERR_NOT_READY;
    }
    if ((ll_can_get_tx_buffer_status(handle->instance) == 0U) &&
        (ll_can_get_tx_free(handle->instance) == 0U)) {
        return IM_ERR_BUSY;
    }

    ll_can_set_tx_frame_format(handle->instance,
                               im_field_read_32(image->frame_info,
                                                CAN_TFIR_FRAME_FORMAT_MASK,
                                                CAN_TFIR_FRAME_FORMAT_SHIFT));
    ll_can_set_tx_remote_frame(handle->instance,
                               im_field_read_32(image->frame_info,
                                                CAN_TFIR_REMOTE_FRAME_MASK,
                                                CAN_TFIR_REMOTE_FRAME_SHIFT));
    ll_can_set_tx_dlc(handle->instance,
                      im_field_read_32(image->frame_info,
                                       CAN_TFIR_DLC_MASK,
                                       CAN_TFIR_DLC_SHIFT));
    ll_can_set_tx_fd(handle->instance,
                     im_field_read_32(image->frame_info,
                                      CAN_TFIR_FD_MASK,
                                      CAN_TFIR_FD_SHIFT));
    ll_can_set_tx_brs(handle->instance,
                      im_field_read_32(image->frame_info,
                                       CAN_TFIR_BRS_MASK,
                                       CAN_TFIR_BRS_SHIFT));
    ll_can_set_tx_id(handle->instance, image->id);
    for (index = 0U; index < HAL_CAN_DATA_REG_COUNT; index++) {
        ll_can_set_tx_data(handle->instance, index, image->data[index]);
    }
    return IM_OK;
}

error_code_t hal_can_tx_header_get(const hal_can_handle_t *handle,
                                    uint32_t *frame_info_out,
                                    uint32_t *id_out)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_can_handle_is_valid(handle),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(frame_info_out != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(id_out != NULL, IM_ERR_INVALID_PARAM);

    *frame_info_out = ll_can_get_tx_frame_info(handle->instance);
    *id_out = ll_can_get_tx_id(handle->instance);
    return IM_OK;
}

error_code_t hal_can_tx_request(hal_can_handle_t *handle)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_can_handle_is_valid(handle), IM_ERR_INVALID_PARAM);
    if (ll_can_get_reset(handle->instance) != 0U) {
        return IM_ERR_NOT_READY;
    }
    if (ll_can_get_bus_off(handle->instance) != 0U) {
        return IM_ERR_NOT_READY;
    }

    ll_can_tx_req(handle->instance);
    return IM_OK;
}

error_code_t hal_can_tx_abort(hal_can_handle_t *handle)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_can_handle_is_valid(handle), IM_ERR_INVALID_PARAM);
    ll_can_abort_tx(handle->instance);
    return IM_OK;
}

error_code_t hal_can_overload_frame_request(hal_can_handle_t *handle)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_can_handle_is_valid(handle), IM_ERR_INVALID_PARAM);

    if (ll_can_get_reset(handle->instance) != 0U) {
        return IM_ERR_NOT_READY;
    }
    if (ll_can_get_bus_off(handle->instance) != 0U) {
        return IM_ERR_NOT_READY;
    }

    ll_can_overload_frame_req(handle->instance);
    return IM_OK;
}

error_code_t hal_can_rx_image_read(hal_can_handle_t *handle, hal_can_frame_image_t *image_out)
{
    uint32_t index;

    IM_HAL_PARAM_CHECK_RETURN(hal_can_handle_is_valid(handle), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(image_out != NULL, IM_ERR_INVALID_PARAM);
    if (ll_can_get_reset(handle->instance) != 0U) {
        return IM_ERR_NOT_READY;
    }
    if (ll_can_get_rx_buffer_status(handle->instance) == 0U) {
        return IM_ERR_NOT_READY;
    }

    image_out->frame_info = ll_can_get_rx_frame_info(handle->instance);
    image_out->id = ll_can_get_rx_id(handle->instance);
    for (index = 0U; index < HAL_CAN_DATA_REG_COUNT; index++) {
        image_out->data[index] = ll_can_get_rx_data(handle->instance, index);
    }
    return IM_OK;
}

error_code_t hal_can_rx_release(hal_can_handle_t *handle)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_can_handle_is_valid(handle), IM_ERR_INVALID_PARAM);
    ll_can_release_rx_buf(handle->instance);
    return IM_OK;
}

error_code_t hal_can_irq_config(hal_can_handle_t *handle, uint32_t irq_enable_mask)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_can_handle_is_valid(handle), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN((irq_enable_mask & ~HAL_CAN_IRQ_VALID_MASK) == 0U,
                              IM_ERR_INVALID_PARAM);

    handle->irq_enable_mask = irq_enable_mask;
    ll_can_set_all_irq_en(handle->instance, irq_enable_mask);
    return IM_OK;
}

static void hal_can_irq_entry(uint32_t irq_id, void *user_ctx)
{
    hal_can_handle_t *handle = (hal_can_handle_t *)user_ctx;

    (void)irq_id;
    if (!hal_can_handle_is_valid(handle)) {
        return;
    }
    hal_can_irq_handler(handle);
}

error_code_t hal_can_irq_register(hal_can_handle_t *handle,
                                  const char *irq_name)
{
    const hal_can_resource_t *resource;
    error_code_t ret;

    IM_HAL_PARAM_CHECK_RETURN(hal_can_handle_is_valid(handle),
                              IM_ERR_INVALID_PARAM);
    if (handle->irq_registered) {
        return IM_ERR_ALREADY_REGISTERED;
    }

    resource = hal_can_resource_get(handle->instance);
    ret = sys_irq_request(resource->irq_id, hal_can_irq_entry, irq_name, handle);
    if (ret != IM_OK) {
        return ret;
    }
    handle->irq_registered = true;

    ret = sys_irq_enable(resource->irq_id);
    if (ret != IM_OK) {
        if (sys_irq_release(resource->irq_id) == IM_OK) {
            handle->irq_registered = false;
        }
        return ret;
    }
    handle->irq_enabled = true;
    return IM_OK;
}

error_code_t hal_can_irq_unregister(hal_can_handle_t *handle)
{
    const hal_can_resource_t *resource;
    error_code_t ret;

    IM_HAL_PARAM_CHECK_RETURN(hal_can_handle_is_valid(handle),
                              IM_ERR_INVALID_PARAM);
    if (!handle->irq_registered) {
        return IM_ERR_NOT_READY;
    }

    resource = hal_can_resource_get(handle->instance);
    if (handle->irq_enabled) {
        ret = sys_irq_disable(resource->irq_id);
        if (ret != IM_OK) {
            return ret;
        }
        handle->irq_enabled = false;
    }

    ret = sys_irq_release(resource->irq_id);
    if (ret != IM_OK) {
        return ret;
    }
    handle->irq_registered = false;
    return IM_OK;
}

error_code_t hal_can_irq_events_read_and_clear(hal_can_handle_t *handle,
                                                uint32_t *events_out)
{
    uint32_t raw_irq;

    IM_HAL_PARAM_CHECK_RETURN(hal_can_handle_is_valid(handle),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(events_out != NULL, IM_ERR_INVALID_PARAM);

    raw_irq = ll_can_read_and_clear_irq_status(handle->instance);
    *events_out = ll_can_decode_irq_events(raw_irq);
    return IM_OK;
}

error_code_t hal_can_dma_request_config(hal_can_handle_t *handle, uint32_t request_mask)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_can_handle_is_valid(handle), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN((request_mask & ~HAL_CAN_DMA_REQUEST_VALID_MASK) == 0U,
                              IM_ERR_INVALID_PARAM);

    if (ll_can_get_reset(handle->instance) == 0U) {
        return IM_ERR_BUSY;
    }

    if ((request_mask & (uint32_t)HAL_CAN_DMA_REQUEST_RX) != 0U) {
        ll_can_enable_dma(handle->instance);
    } else {
        ll_can_disable_dma(handle->instance);
    }
    return IM_OK;
}

error_code_t hal_can_callback_register(hal_can_handle_t *handle,
                                       hal_can_callback_id_t callback_id,
                                       hal_can_callback_t callback)
{
    hal_can_callback_t selected = (callback != NULL) ? callback : hal_can_default_callback;

    IM_HAL_PARAM_CHECK_RETURN(hal_can_handle_is_valid(handle), IM_ERR_INVALID_PARAM);

    switch (callback_id) {
    case HAL_CAN_CALLBACK_RX_READY:
        handle->rx_ready_callback = selected;
        break;
    case HAL_CAN_CALLBACK_TX_COMPLETE:
        handle->tx_complete_callback = selected;
        break;
    case HAL_CAN_CALLBACK_TX_FREE:
        handle->tx_free_callback = selected;
        break;
    case HAL_CAN_CALLBACK_DMA:
        handle->dma_callback = selected;
        break;
    case HAL_CAN_CALLBACK_WAKEUP:
        handle->wakeup_callback = selected;
        break;
    case HAL_CAN_CALLBACK_ERROR:
        handle->error_callback = selected;
        break;
    case HAL_CAN_CALLBACK_OVERLOAD:
        handle->overload_callback = selected;
        break;
    default:
        return IM_ERR_INVALID_PARAM;
    }

    return IM_OK;
}

error_code_t hal_can_user_data_set(hal_can_handle_t *handle, void *user_data)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_can_handle_is_valid(handle), IM_ERR_INVALID_PARAM);
    handle->user_data = user_data;
    return IM_OK;
}

error_code_t hal_can_tx_dma_address_get(const hal_can_handle_t *handle, uintptr_t *address_out)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_can_handle_is_valid(handle), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(address_out != NULL, IM_ERR_INVALID_PARAM);

    *address_out = ll_can_get_tx_frame_buffer_addr(handle->instance);
    return IM_OK;
}

error_code_t hal_can_rx_dma_address_get(const hal_can_handle_t *handle, uintptr_t *address_out)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_can_handle_is_valid(handle), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(address_out != NULL, IM_ERR_INVALID_PARAM);

    *address_out = ll_can_get_rx_frame_buffer_addr(handle->instance);
    return IM_OK;
}

error_code_t hal_can_regs_dump(const hal_can_handle_t *handle)
{
#if (CONFIG_SDK_ENABLE_DEBUG_HELPERS) && (CONFIG_CAN_ENABLE_DEBUG_HELPERS)
    const char *name;
    const can_regs_t *canx;

    IM_HAL_PARAM_CHECK_RETURN(hal_can_handle_is_valid(handle),
                              IM_ERR_INVALID_PARAM);

    canx = handle->instance;
    name = (canx == CAN0) ? "CAN0" : "CAN1";
    IM_LOGI("%s register dump begin", name);
    IM_LOGI("CANMODE: 0x%08lx", (unsigned long)ll_can_get_mode_raw(canx));
    IM_LOGI("CANSTAT: 0x%08lx", (unsigned long)ll_can_get_stat_raw(canx));
    IM_LOGI("CANINT skipped because reading clears pending flags");
    IM_LOGI("CANBTR:  0x%08lx", (unsigned long)ll_can_get_btr_raw(canx));
    IM_LOGI("CANFLT:  0x%08lx", (unsigned long)ll_can_get_flt_raw(canx));
    IM_LOGI("CANERR:  0x%08lx", (unsigned long)ll_can_get_err_raw(canx));
    IM_LOGI("CANTFIR: 0x%08lx",
            (unsigned long)ll_can_get_tx_frame_info(canx));
    IM_LOGI("CANSL:   0x%08lx", (unsigned long)ll_can_get_sl_raw(canx));
    IM_LOGI("%s register dump end", name);
    return IM_OK;
#else
    (void)handle;
    return IM_ERR_UNSUPPORTED;
#endif
}

void hal_can_irq_handler(hal_can_handle_t *handle)
{
    uint32_t events;
    uint32_t errors;

    if (!hal_can_handle_is_valid(handle)) {
        return;
    }
    if (hal_can_irq_events_read_and_clear(handle, &events) != IM_OK) {
        return;
    }
    errors = events & HAL_CAN_IRQ_ERROR_MASK;

    if (errors != 0U) {
        hal_can_record_irq_errors(handle, errors);
        if ((errors & (uint32_t)HAL_CAN_IRQ_OVERRUN) != 0U) {
            (void)hal_can_status_clear(handle, (uint32_t)HAL_CAN_STATUS_OVERRUN);
        }
        handle->error_callback(handle, handle->user_data);
    }
    if ((events & (uint32_t)HAL_CAN_IRQ_RX) != 0U) {
        handle->rx_ready_callback(handle, handle->user_data);
    }
    if ((events & (uint32_t)HAL_CAN_IRQ_TX) != 0U) {
        handle->tx_complete_callback(handle, handle->user_data);
    }
    if ((events & (uint32_t)HAL_CAN_IRQ_TX_FREE) != 0U) {
        handle->tx_free_callback(handle, handle->user_data);
    }
    if ((events & (uint32_t)HAL_CAN_IRQ_DMA) != 0U) {
        handle->dma_callback(handle, handle->user_data);
    }
    if ((events & (uint32_t)HAL_CAN_IRQ_WAKEUP) != 0U) {
        handle->wakeup_callback(handle, handle->user_data);
    }
    if ((events & (uint32_t)HAL_CAN_IRQ_OVERLOAD) != 0U) {
        handle->overload_callback(handle, handle->user_data);
    }
}
