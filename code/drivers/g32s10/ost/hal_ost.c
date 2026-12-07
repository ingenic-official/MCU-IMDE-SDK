#include "hal_ost.h"

#include "im_check.h"
#include "im_log.h"

static bool hal_ost_instance_is_valid(const ost_regs_t *instance)
{
    return IS_OST_ALL_INSTANCE(instance);
}

static bool hal_ost_handle_is_valid(const hal_ost_handle_t *host)
{
    return (host != NULL) && hal_ost_instance_is_valid(host->instance);
}

static bool hal_ost_full_value_is_valid(uint32_t full_value,
                                        uint8_t count_mode)
{
    if (count_mode == (uint8_t)HAL_OST_COUNT_MODE_COUNT_TO_MAX) {
        return true;
    }

    return (full_value >= HAL_OST_FULL_VALUE_MIN) &&
           (full_value <= HAL_OST_FULL_VALUE_MAX);
}

static bool hal_ost_count_value_is_valid(uint32_t count_value,
                                         uint32_t full_value,
                                         uint8_t count_mode)
{
    if (count_mode == (uint8_t)HAL_OST_COUNT_MODE_COUNT_TO_MAX) {
        return true;
    }

    return count_value <= full_value;
}

static bool hal_ost_clock_source_is_valid(uint8_t clock_source)
{
    return (clock_source == (uint8_t)HAL_OST_CLOCK_SOURCE_HCLK) ||
           (clock_source == (uint8_t)HAL_OST_CLOCK_SOURCE_RTC) ||
           (clock_source == (uint8_t)HAL_OST_CLOCK_SOURCE_EXT);
}

static bool hal_ost_prescaler_is_valid(uint8_t prescaler)
{
    return prescaler <= (uint8_t)HAL_OST_PRESCALER_MAX;
}

static bool hal_ost_shutdown_mode_is_valid(uint8_t shutdown_mode)
{
    return (shutdown_mode == (uint8_t)HAL_OST_SHUTDOWN_SLOW_DOWN) ||
           (shutdown_mode == (uint8_t)HAL_OST_SHUTDOWN_FAST_DOWN);
}

static bool hal_ost_count_mode_is_valid(uint8_t count_mode)
{
    return (count_mode == (uint8_t)HAL_OST_COUNT_MODE_COUNT_TO_PERIOD) ||
           (count_mode == (uint8_t)HAL_OST_COUNT_MODE_COUNT_TO_MAX);
}

static bool hal_ost_config_is_valid(const hal_ost_config_t *config)
{
    if (config == NULL) {
        return false;
    }

    if (!hal_ost_clock_source_is_valid(config->clock_source)) {
        return false;
    }

    if (!hal_ost_prescaler_is_valid(config->prescaler)) {
        return false;
    }

    if (!hal_ost_shutdown_mode_is_valid(config->shutdown_mode)) {
        return false;
    }

    if (!hal_ost_count_mode_is_valid(config->count_mode)) {
        return false;
    }

    if (!hal_ost_full_value_is_valid(config->full_value, config->count_mode)) {
        return false;
    }

    if (!hal_ost_count_value_is_valid(config->count_value,
                                      config->full_value,
                                      config->count_mode)) {
        return false;
    }

    return true;
}

static bool hal_ost_is_ready(const hal_ost_handle_t *host)
{
    return host->state == HAL_OST_STATE_READY;
}

static bool hal_ost_is_busy(const hal_ost_handle_t *host)
{
    return host->state == HAL_OST_STATE_BUSY;
}

static error_code_t hal_ost_start_check(hal_ost_handle_t *host)
{
    if (hal_ost_is_busy(host)) {
        return IM_ERR_BUSY;
    }

    if (!hal_ost_is_ready(host) || !host->configured) {
        return IM_ERR_NOT_READY;
    }

    return IM_OK;
}

static void hal_ost_default_callback(hal_ost_handle_t *host, uint32_t event_mask)
{
    (void)host;
    (void)event_mask;
}

static void hal_ost_default_callbacks_init(hal_ost_handle_t *host)
{
    host->full_callback = hal_ost_default_callback;
}

/*
 * Caller must disable the OST counter before applying config because this
 * helper rewrites CONTROL from zero and then restores individual fields.
 */
static void hal_ost_apply_config(ost_regs_t *ostx,
                                 const hal_ost_config_t *config)
{
    ll_ost_full_set(ostx, config->full_value);
    ll_ost_count_set(ostx, config->count_value);

    ll_ost_control_set(ostx, 0U);
    ll_ost_clock_source_set(ostx, config->clock_source);
    ll_ost_prescaler_set(ostx, config->prescaler);
    ll_ost_shutdown_mode_set(ostx, config->shutdown_mode);
    ll_ost_count_mode_set(ostx, config->count_mode);
}

#if (CONFIG_SDK_ENABLE_DEBUG_HELPERS) && (CONFIG_OST_ENABLE_DEBUG_HELPERS)
static void hal_ost_dump_reg(uint32_t offset,
                             const char *reg_name,
                             uint32_t value)
{
    IM_LOGI("OST[0x%03lx] %-14s = 0x%08lx",
            (unsigned long)offset,
            reg_name,
            (unsigned long)value);
}
#endif

error_code_t hal_ost_config_default(hal_ost_config_t *config)
{
    IM_HAL_PARAM_CHECK_RETURN(config != NULL, IM_ERR_INVALID_PARAM);

    config->full_value = HAL_OST_DEFAULT_FULL_VALUE;
    config->count_value = HAL_OST_DEFAULT_COUNT_VALUE;
    config->clock_source = HAL_OST_DEFAULT_CLOCK_SOURCE;
    config->prescaler = HAL_OST_DEFAULT_PRESCALER;
    config->shutdown_mode = HAL_OST_DEFAULT_SHUTDOWN_MODE;
    config->count_mode = HAL_OST_DEFAULT_COUNT_MODE;

    return IM_OK;
}

error_code_t hal_ost_handle_init(hal_ost_handle_t *host,
                                 ost_regs_t *instance)
{
    hal_ost_handle_t default_handle = {0};

    IM_HAL_PARAM_CHECK_RETURN(host != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_ost_instance_is_valid(instance), IM_ERR_INVALID_PARAM);

    *host = default_handle;
    host->instance = instance;
    host->state = HAL_OST_STATE_RESET;
    hal_ost_default_callbacks_init(host);

    return IM_OK;
}

error_code_t hal_ost_init(hal_ost_handle_t *host)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_ost_handle_is_valid(host), IM_ERR_INVALID_PARAM);

    ll_ost_counter_disable(host->instance);
    ll_ost_interrupt_disable(host->instance);
    ll_ost_interrupt_status_clear(host->instance);

    host->configured = false;
    hal_ost_default_callbacks_init(host);
    host->state = HAL_OST_STATE_READY;

    return IM_OK;
}

error_code_t hal_ost_deinit(hal_ost_handle_t *host)
{
    hal_ost_config_t default_config = {0};

    IM_HAL_PARAM_CHECK_RETURN(hal_ost_handle_is_valid(host), IM_ERR_INVALID_PARAM);

    ll_ost_counter_disable(host->instance);
    ll_ost_interrupt_disable(host->instance);
    ll_ost_interrupt_status_clear(host->instance);

    host->init = default_config;
    host->configured = false;
    host->user_data = NULL;
    hal_ost_default_callbacks_init(host);
    host->state = HAL_OST_STATE_RESET;

    return IM_OK;
}

error_code_t hal_ost_config(hal_ost_handle_t *host,
                            const hal_ost_config_t *config)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_ost_handle_is_valid(host), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_ost_config_is_valid(config), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(!hal_ost_is_busy(host), IM_ERR_BUSY);
    IM_HAL_PARAM_CHECK_RETURN(hal_ost_is_ready(host), IM_ERR_NOT_READY);

    ll_ost_counter_disable(host->instance);
    hal_ost_apply_config(host->instance, config);

    host->init = *config;
    host->configured = true;

    return IM_OK;
}

error_code_t hal_ost_start(hal_ost_handle_t *host)
{
    error_code_t status;

    IM_HAL_PARAM_CHECK_RETURN(hal_ost_handle_is_valid(host), IM_ERR_INVALID_PARAM);

    status = hal_ost_start_check(host);
    if (status != IM_OK) {
        return status;
    }

    ll_ost_clock_enable(host->instance);
    ll_ost_interrupt_disable(host->instance);
    ll_ost_interrupt_status_clear(host->instance);
    ll_ost_count_set(host->instance, host->init.count_value);
    ll_ost_counter_enable(host->instance);

    host->state = HAL_OST_STATE_BUSY;
    return IM_OK;
}

error_code_t hal_ost_start_it(hal_ost_handle_t *host)
{
    error_code_t status;

    IM_HAL_PARAM_CHECK_RETURN(hal_ost_handle_is_valid(host), IM_ERR_INVALID_PARAM);

    status = hal_ost_start_check(host);
    if (status != IM_OK) {
        return status;
    }

    ll_ost_clock_enable(host->instance);
    ll_ost_interrupt_status_clear(host->instance);
    ll_ost_count_set(host->instance, host->init.count_value);
    ll_ost_counter_enable(host->instance);
    host->state = HAL_OST_STATE_BUSY;
    ll_ost_interrupt_enable(host->instance);
    return IM_OK;
}

error_code_t hal_ost_stop(hal_ost_handle_t *host)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_ost_handle_is_valid(host), IM_ERR_INVALID_PARAM);

    if (host->state == HAL_OST_STATE_RESET) {
        return IM_ERR_NOT_READY;
    }

    ll_ost_counter_disable(host->instance);
    ll_ost_interrupt_disable(host->instance);
    host->state = HAL_OST_STATE_READY;

    return IM_OK;
}

error_code_t hal_ost_full_value_get(const hal_ost_handle_t *host,
                                    uint32_t *full_value_out)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_ost_handle_is_valid(host), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(full_value_out != NULL, IM_ERR_INVALID_PARAM);

    if (host->state == HAL_OST_STATE_RESET) {
        return IM_ERR_NOT_READY;
    }

    *full_value_out = ll_ost_full_get(host->instance);
    return IM_OK;
}

error_code_t hal_ost_count_get(const hal_ost_handle_t *host,
                               uint32_t *count_out)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_ost_handle_is_valid(host), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(count_out != NULL, IM_ERR_INVALID_PARAM);

    if (host->state == HAL_OST_STATE_RESET) {
        return IM_ERR_NOT_READY;
    }

    *count_out = ll_ost_count_get(host->instance);
    return IM_OK;
}

error_code_t hal_ost_counter_status_get(const hal_ost_handle_t *host,
                                        uint32_t *status_out)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_ost_handle_is_valid(host), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(status_out != NULL, IM_ERR_INVALID_PARAM);

    *status_out = ll_ost_counter_status_get(host->instance);
    return IM_OK;
}

error_code_t hal_ost_clock_status_get(const hal_ost_handle_t *host,
                                      uint32_t *status_out)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_ost_handle_is_valid(host), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(status_out != NULL, IM_ERR_INVALID_PARAM);

    *status_out = ll_ost_clock_status_get(host->instance);
    return IM_OK;
}

error_code_t hal_ost_interrupt_status_get(const hal_ost_handle_t *host,
                                          uint32_t *status_out)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_ost_handle_is_valid(host), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(status_out != NULL, IM_ERR_INVALID_PARAM);

    *status_out = ll_ost_interrupt_status_get(host->instance) &
                  HAL_OST_INTERRUPT_MASK;
    return IM_OK;
}

error_code_t hal_ost_interrupt_status_clear(hal_ost_handle_t *host)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_ost_handle_is_valid(host), IM_ERR_INVALID_PARAM);

    ll_ost_interrupt_status_clear(host->instance);
    return IM_OK;
}

error_code_t hal_ost_callback_register(hal_ost_handle_t *host,
                                       hal_ost_callback_t callback,
                                       void *user_data)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_ost_handle_is_valid(host), IM_ERR_INVALID_PARAM);

    host->full_callback = (callback != NULL) ?
        callback : hal_ost_default_callback;
    host->user_data = user_data;

    return IM_OK;
}

void hal_ost_irq_handler(hal_ost_handle_t *host)
{
    uint32_t pending;

    IM_HAL_PARAM_CHECK_RETURN_VOID(hal_ost_handle_is_valid(host));

    pending = ll_ost_pending_get(host->instance) & HAL_OST_INTERRUPT_MASK;
    if (pending == 0U) {
        return;
    }

    host->full_callback(host, pending);
    ll_ost_interrupt_status_clear(host->instance);
}

error_code_t hal_ost_soft_reset(hal_ost_handle_t *host)
{
    hal_ost_config_t default_config = {0};

    IM_HAL_PARAM_CHECK_RETURN(hal_ost_handle_is_valid(host), IM_ERR_INVALID_PARAM);

    ll_ost_soft_reset(host->instance);
    host->init = default_config;
    host->configured = false;
    host->user_data = NULL;
    hal_ost_default_callbacks_init(host);
    host->state = HAL_OST_STATE_RESET;

    return IM_OK;
}

error_code_t hal_ost_soft_reset_status_get(const hal_ost_handle_t *host,
                                           uint32_t *status_out)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_ost_handle_is_valid(host), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(status_out != NULL, IM_ERR_INVALID_PARAM);

    *status_out = ll_ost_soft_reset_status_get(host->instance) &
                  OST_SOFT_RST_STATUS;
    return IM_OK;
}

error_code_t hal_ost_soft_reset_status_clear(hal_ost_handle_t *host)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_ost_handle_is_valid(host), IM_ERR_INVALID_PARAM);

    ll_ost_soft_reset_status_clear(host->instance);
    return IM_OK;
}

error_code_t hal_ost_regs_dump(const hal_ost_handle_t *host)
{
#if (CONFIG_SDK_ENABLE_DEBUG_HELPERS) && (CONFIG_OST_ENABLE_DEBUG_HELPERS)
    ost_regs_t *ostx;

    IM_HAL_PARAM_CHECK_RETURN(hal_ost_handle_is_valid(host), IM_ERR_INVALID_PARAM);

    ostx = host->instance;

    IM_LOGI("OST register dump begin");
    IM_LOGI("OST addr:   0x%08x", (unsigned int)(uintptr_t)ostx);
    hal_ost_dump_reg(0x010U, "CNT_STATUS", ostx->cnt_status);
    hal_ost_dump_reg(0x01CU, "CLOCK_STATUS", ostx->clock_status);
    hal_ost_dump_reg(0x020U, "IR", ostx->ir);
    hal_ost_dump_reg(0x030U, "IE", ostx->ie);
    hal_ost_dump_reg(0x100U, "FULL", ostx->full);
    hal_ost_dump_reg(0x104U, "COUNT", ostx->count);
    hal_ost_dump_reg(0x110U, "CONTROL", ostx->control);
    hal_ost_dump_reg(0x260U, "SOFT_RST", ostx->soft_rst);
    hal_ost_dump_reg(0x270U, "SOFT_RST_ST", ostx->soft_rst_st);
    IM_LOGI("OST register dump end");
    return IM_OK;
#else
    (void)host;
    return IM_ERR_UNSUPPORTED;
#endif
}

error_code_t hal_ost_state_get(const hal_ost_handle_t *host,
                               hal_ost_state_t *state_out)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_ost_handle_is_valid(host), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(state_out != NULL, IM_ERR_INVALID_PARAM);

    *state_out = host->state;
    return IM_OK;
}
