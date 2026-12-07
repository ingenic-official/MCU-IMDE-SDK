#include "hal_wdt.h"

#include "im_check.h"
#include "im_log.h"

/*
 * Map WDT_CONTROL.PRESCALE raw field encodings to the actual clock divider.
 * Index 0..5 matches WDT_PRESCALER_DIV_1..WDT_PRESCALER_DIV_1024.
 */
static const uint32_t wdt_prescaler_divider_table[] = {
    1U,
    4U,
    16U,
    64U,
    256U,
    1024U,
};

static bool hal_wdt_instance_is_valid(const wdt_regs_t *instance)
{
    return IS_WDT_ALL_INSTANCE(instance);
}

static bool hal_wdt_handle_is_valid(const hal_wdt_handle_t *hwdt)
{
    return (hwdt != NULL) && hal_wdt_instance_is_valid(hwdt->instance);
}

static bool hal_wdt_is_hp_instance(const hal_wdt_handle_t *hwdt)
{
    return ll_wdt_is_hp_instance(hwdt->instance);
}

static bool hal_wdt_full_value_is_valid(uint32_t full_value)
{
    return (full_value >= HAL_WDT_FULL_VALUE_MIN) &&
           (full_value <= HAL_WDT_FULL_VALUE_MAX);
}

static bool hal_wdt_prescaler_is_valid(uint8_t prescaler)
{
    return prescaler <= (uint8_t)HAL_WDT_PRESCALER_MAX;
}

static bool hal_wdt_reset_mode_is_valid(uint8_t reset_mode)
{
    return (reset_mode == (uint8_t)HAL_WDT_RESET_DIRECT) ||
           (reset_mode == (uint8_t)HAL_WDT_RESET_IRQ);
}

static bool hal_wdt_config_is_valid(const hal_wdt_config_t *config)
{
    if (config == NULL) {
        return false;
    }

    if (!hal_wdt_reset_mode_is_valid(config->reset_mode)) {
        return false;
    }

    if (config->timeout_ms < HAL_WDT_TIMEOUT_MS_MIN) {
        return false;
    }

    if (config->clock_hz == 0U) {
        return false;
    }

    return config->auto_prescaler ||
           hal_wdt_prescaler_is_valid(config->prescaler);
}

static uint32_t hal_wdt_timeout_ticks_calc(uint32_t timeout_ms,
                                           uint32_t clock_hz,
                                           uint32_t divider)
{
    uint64_t numerator;
    uint64_t denominator;

    numerator = (uint64_t)timeout_ms * (uint64_t)clock_hz;
    denominator = (uint64_t)divider * 1000ULL;

    return (uint32_t)((numerator + denominator - 1ULL) / denominator);
}

static bool hal_wdt_is_ready(const hal_wdt_handle_t *hwdt)
{
    return hwdt->state == HAL_WDT_STATE_READY;
}

static bool hal_wdt_is_busy(const hal_wdt_handle_t *hwdt)
{
    return hwdt->state == HAL_WDT_STATE_BUSY;
}

static error_code_t hal_wdt_start_check(hal_wdt_handle_t *hwdt)
{
    if (hal_wdt_is_busy(hwdt)) {
        return IM_ERR_BUSY;
    }

    if (!hal_wdt_is_ready(hwdt) || !hwdt->configured) {
        return IM_ERR_NOT_READY;
    }

    return IM_OK;
}

static error_code_t hal_wdt_interrupt_support_check(hal_wdt_handle_t *hwdt)
{
    if (!hal_wdt_is_hp_instance(hwdt)) {
        return IM_ERR_UNSUPPORTED;
    }

    return IM_OK;
}

static void hal_wdt_default_callback(hal_wdt_handle_t *hwdt, uint32_t event_mask)
{
    (void)hwdt;
    (void)event_mask;
}

static void hal_wdt_default_callbacks_init(hal_wdt_handle_t *hwdt)
{
    hwdt->timeout_callback = hal_wdt_default_callback;
}

static void hal_wdt_apply_config(wdt_regs_t *wdtx,
                                 uint8_t prescaler,
                                 uint8_t reset_mode,
                                 uint32_t full_value)
{
    ll_wdt_full_set(wdtx, full_value);
    ll_wdt_prescaler_set(wdtx, prescaler);
    ll_wdt_rtc_clock_enable(wdtx);
    ll_wdt_reset_mode_set(wdtx, reset_mode);
}

#if (CONFIG_SDK_ENABLE_DEBUG_HELPERS) && (CONFIG_WDT_ENABLE_DEBUG_HELPERS)
static void hal_wdt_dump_reg(const char *wdt_name,
                             uint32_t offset,
                             const char *reg_name,
                             uint32_t value)
{
    IM_LOGI("%s[0x%03lx] %-14s = 0x%08lx",
            wdt_name,
            (unsigned long)offset,
            reg_name,
            (unsigned long)value);
}
#endif

error_code_t hal_wdt_config_default(hal_wdt_config_t *config)
{
    IM_HAL_PARAM_CHECK_RETURN(config != NULL, IM_ERR_INVALID_PARAM);

    config->timeout_ms = HAL_WDT_DEFAULT_TIMEOUT_MS;
    config->clock_hz = HAL_WDT_DEFAULT_CLOCK_HZ;
    config->prescaler = (uint8_t)HAL_WDT_PRESCALER_1;
    config->auto_prescaler = true;
    config->reset_mode = (uint8_t)HAL_WDT_RESET_DIRECT;

    return IM_OK;
}

error_code_t hal_wdt_handle_init(hal_wdt_handle_t *hwdt,
                                 wdt_regs_t *instance)
{
    hal_wdt_handle_t default_handle = {0};

    IM_HAL_PARAM_CHECK_RETURN(hwdt != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_wdt_instance_is_valid(instance), IM_ERR_INVALID_PARAM);

    *hwdt = default_handle;
    hwdt->instance = instance;
    hwdt->state = HAL_WDT_STATE_RESET;
    hal_wdt_default_callbacks_init(hwdt);

    return IM_OK;
}

error_code_t hal_wdt_init(hal_wdt_handle_t *hwdt)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_wdt_handle_is_valid(hwdt), IM_ERR_INVALID_PARAM);

    ll_wdt_counter_disable(hwdt->instance);
    ll_wdt_interrupt_disable(hwdt->instance);
    ll_wdt_interrupt_status_clear(hwdt->instance);

    hwdt->configured = false;
    hwdt->irq_ack_pending = false;
    hwdt->irq_callback_active = false;
    hal_wdt_default_callbacks_init(hwdt);
    hwdt->state = HAL_WDT_STATE_READY;

    return IM_OK;
}

error_code_t hal_wdt_deinit(hal_wdt_handle_t *hwdt)
{
    hal_wdt_config_t default_config = {0};

    IM_HAL_PARAM_CHECK_RETURN(hal_wdt_handle_is_valid(hwdt), IM_ERR_INVALID_PARAM);

    ll_wdt_counter_disable(hwdt->instance);
    ll_wdt_interrupt_disable(hwdt->instance);

    hwdt->init = default_config;
    hwdt->configured = false;
    hwdt->user_data = NULL;
    hwdt->irq_ack_pending = false;
    hwdt->irq_callback_active = false;
    hal_wdt_default_callbacks_init(hwdt);
    hwdt->state = HAL_WDT_STATE_RESET;

    return IM_OK;
}

error_code_t hal_wdt_timeout_calc(uint32_t timeout_ms,
                                  uint32_t clock_hz,
                                  uint8_t prescaler,
                                  uint32_t *full_value_out)
{
    uint32_t ticks;

    IM_HAL_PARAM_CHECK_RETURN(timeout_ms >= HAL_WDT_TIMEOUT_MS_MIN, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(clock_hz != 0U, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_wdt_prescaler_is_valid(prescaler), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(full_value_out != NULL, IM_ERR_INVALID_PARAM);

    ticks = hal_wdt_timeout_ticks_calc(timeout_ms,
                                       clock_hz,
                                       wdt_prescaler_divider_table[prescaler]);
    if (!hal_wdt_full_value_is_valid(ticks)) {
        return IM_ERR_INVALID_PARAM;
    }

    *full_value_out = ticks;
    return IM_OK;
}

error_code_t hal_wdt_timeout_auto_calc(uint32_t timeout_ms,
                                       uint32_t clock_hz,
                                       uint8_t *prescaler_out,
                                       uint32_t *full_value_out)
{
    uint32_t ticks;
    uint32_t i;

    IM_HAL_PARAM_CHECK_RETURN(timeout_ms >= HAL_WDT_TIMEOUT_MS_MIN, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(clock_hz != 0U, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(prescaler_out != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(full_value_out != NULL, IM_ERR_INVALID_PARAM);

    for (i = 0U; i <= WDT_PRESCALER_MAX; i++) {
        ticks = hal_wdt_timeout_ticks_calc(timeout_ms,
                                           clock_hz,
                                           wdt_prescaler_divider_table[i]);
        if (hal_wdt_full_value_is_valid(ticks)) {
            *prescaler_out = (uint8_t)i;
            *full_value_out = ticks;
            return IM_OK;
        }
    }

    return IM_ERR_INVALID_PARAM;
}

error_code_t hal_wdt_config(hal_wdt_handle_t *hwdt,
                            const hal_wdt_config_t *config)
{
    uint32_t full_value;
    uint8_t prescaler;
    error_code_t status;

    IM_HAL_PARAM_CHECK_RETURN(hal_wdt_handle_is_valid(hwdt), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_wdt_config_is_valid(config), IM_ERR_INVALID_PARAM);

    if (!hal_wdt_is_ready(hwdt)) {
        if (hal_wdt_is_busy(hwdt)) {
            return IM_ERR_BUSY;
        }

        return IM_ERR_NOT_READY;
    }

    prescaler = config->prescaler;

    if (config->auto_prescaler) {
        status = hal_wdt_timeout_auto_calc(config->timeout_ms,
                                           config->clock_hz,
                                           &prescaler,
                                           &full_value);
    } else {
        status = hal_wdt_timeout_calc(config->timeout_ms,
                                      config->clock_hz,
                                      prescaler,
                                      &full_value);
    }
    if (status != IM_OK) {
        return status;
    }

    if (!hal_wdt_is_hp_instance(hwdt) &&
        (config->reset_mode == (uint8_t)HAL_WDT_RESET_IRQ)) {
        return IM_ERR_UNSUPPORTED;
    }

    ll_wdt_counter_disable(hwdt->instance);
    hal_wdt_apply_config(hwdt->instance,
                         prescaler,
                         config->reset_mode,
                         full_value);

    hwdt->init = *config;
    hwdt->init.prescaler = prescaler;
    hwdt->configured = true;

    return IM_OK;
}

error_code_t hal_wdt_full_value_get(const hal_wdt_handle_t *hwdt,
                                    uint32_t *full_value_out)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_wdt_handle_is_valid(hwdt), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(full_value_out != NULL, IM_ERR_INVALID_PARAM);

    if (hwdt->state == HAL_WDT_STATE_RESET) {
        return IM_ERR_NOT_READY;
    }

    *full_value_out = ll_wdt_full_get(hwdt->instance);
    return IM_OK;
}

error_code_t hal_wdt_start(hal_wdt_handle_t *hwdt)
{
    error_code_t status;

    IM_HAL_PARAM_CHECK_RETURN(hal_wdt_handle_is_valid(hwdt), IM_ERR_INVALID_PARAM);

    status = hal_wdt_start_check(hwdt);
    if (status != IM_OK) {
        return status;
    }

    if (hwdt->init.reset_mode != (uint8_t)HAL_WDT_RESET_DIRECT) {
        return IM_ERR_INVALID_PARAM;
    }

    ll_wdt_clock_enable(hwdt->instance);
    ll_wdt_interrupt_disable(hwdt->instance);
    ll_wdt_counter_clear(hwdt->instance);
    ll_wdt_counter_enable(hwdt->instance);

    hwdt->state = HAL_WDT_STATE_BUSY;
    return IM_OK;
}

error_code_t hal_wdt_start_it(hal_wdt_handle_t *hwdt)
{
    error_code_t status;

    IM_HAL_PARAM_CHECK_RETURN(hal_wdt_handle_is_valid(hwdt), IM_ERR_INVALID_PARAM);

    status = hal_wdt_interrupt_support_check(hwdt);
    if (status != IM_OK) {
        return status;
    }

    status = hal_wdt_start_check(hwdt);
    if (status != IM_OK) {
        return status;
    }

    if (hwdt->init.reset_mode != (uint8_t)HAL_WDT_RESET_IRQ) {
        return IM_ERR_INVALID_PARAM;
    }

    ll_wdt_clock_enable(hwdt->instance);
    ll_wdt_interrupt_enable(hwdt->instance);
    ll_wdt_counter_clear(hwdt->instance);
    ll_wdt_counter_enable(hwdt->instance);

    hwdt->state = HAL_WDT_STATE_BUSY;
    return IM_OK;
}

error_code_t hal_wdt_stop(hal_wdt_handle_t *hwdt)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_wdt_handle_is_valid(hwdt), IM_ERR_INVALID_PARAM);

    if (hwdt->state == HAL_WDT_STATE_RESET) {
        return IM_ERR_NOT_READY;
    }

    ll_wdt_counter_disable(hwdt->instance);
    ll_wdt_interrupt_disable(hwdt->instance);
    hwdt->state = HAL_WDT_STATE_READY;

    return IM_OK;
}

error_code_t hal_wdt_feed(hal_wdt_handle_t *hwdt)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_wdt_handle_is_valid(hwdt), IM_ERR_INVALID_PARAM);

    if (!hal_wdt_is_busy(hwdt)) {
        return IM_ERR_NOT_READY;
    }

    ll_wdt_counter_clear(hwdt->instance);
    return IM_OK;
}

error_code_t hal_wdt_count_get(const hal_wdt_handle_t *hwdt,
                               uint32_t *count_out)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_wdt_handle_is_valid(hwdt), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(count_out != NULL, IM_ERR_INVALID_PARAM);

    if (hwdt->state == HAL_WDT_STATE_RESET) {
        return IM_ERR_NOT_READY;
    }

    *count_out = ll_wdt_count_get(hwdt->instance);
    return IM_OK;
}

error_code_t hal_wdt_interrupt_status_get(const hal_wdt_handle_t *hwdt,
                                          uint32_t *status_out)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_wdt_handle_is_valid(hwdt), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(status_out != NULL, IM_ERR_INVALID_PARAM);

    if (!ll_wdt_is_hp_instance(hwdt->instance)) {
        *status_out = 0U;
        return IM_ERR_UNSUPPORTED;
    }

    *status_out = ll_wdt_interrupt_status_get(hwdt->instance) & HAL_WDT_INTERRUPT_MASK;
    return IM_OK;
}

error_code_t hal_wdt_interrupt_status_clear(hal_wdt_handle_t *hwdt)
{
    error_code_t status;

    IM_HAL_PARAM_CHECK_RETURN(hal_wdt_handle_is_valid(hwdt), IM_ERR_INVALID_PARAM);

    status = hal_wdt_interrupt_support_check(hwdt);
    if (status != IM_OK) {
        return status;
    }

    if (!hwdt->irq_ack_pending || hwdt->irq_callback_active) {
        return IM_ERR_NOT_READY;
    }

    ll_wdt_interrupt_status_clear(hwdt->instance);
    hwdt->irq_ack_pending = false;
    return IM_OK;
}

error_code_t hal_wdt_callback_register(hal_wdt_handle_t *hwdt,
                                       hal_wdt_callback_t callback,
                                       void *user_data)
{
    error_code_t status;

    IM_HAL_PARAM_CHECK_RETURN(hal_wdt_handle_is_valid(hwdt), IM_ERR_INVALID_PARAM);

    status = hal_wdt_interrupt_support_check(hwdt);
    if (status != IM_OK) {
        return status;
    }

    hwdt->timeout_callback = (callback != NULL) ?
        callback : hal_wdt_default_callback;
    hwdt->user_data = user_data;

    return IM_OK;
}

void hal_wdt_irq_handler(hal_wdt_handle_t *hwdt)
{
    uint32_t pending;

    IM_HAL_PARAM_CHECK_RETURN_VOID(hal_wdt_handle_is_valid(hwdt));

    pending = ll_wdt_pending_get(hwdt->instance) & HAL_WDT_INTERRUPT_MASK;
    if (pending == 0U) {
        return;
    }

    /* A FULL IRQ is acknowledged only after its callback returns. */
    if (hwdt->irq_ack_pending || hwdt->irq_callback_active) {
        return;
    }

    hwdt->irq_ack_pending = true;
    hwdt->irq_callback_active = true;
    hwdt->timeout_callback(hwdt, pending);
    hwdt->irq_callback_active = false;
    /*
     * Clearing FULL in interrupt-then-reset mode lets hardware enter the reset
     * flow. User code that must run before reset should be placed in the
     * timeout callback above.
     */
    (void)hal_wdt_interrupt_status_clear(hwdt);
}

error_code_t hal_wdt_soft_reset(hal_wdt_handle_t *hwdt)
{
    hal_wdt_config_t default_config = {0};

    IM_HAL_PARAM_CHECK_RETURN(hal_wdt_handle_is_valid(hwdt), IM_ERR_INVALID_PARAM);

    ll_wdt_soft_reset(hwdt->instance);
    hwdt->init = default_config;
    hwdt->configured = false;
    hwdt->user_data = NULL;
    hwdt->irq_ack_pending = false;
    hwdt->irq_callback_active = false;
    hal_wdt_default_callbacks_init(hwdt);
    hwdt->state = HAL_WDT_STATE_RESET;

    return IM_OK;
}

error_code_t hal_wdt_soft_reset_status_get(const hal_wdt_handle_t *hwdt,
                                           uint32_t *status_out)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_wdt_handle_is_valid(hwdt), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(status_out != NULL, IM_ERR_INVALID_PARAM);

    *status_out = ll_wdt_soft_reset_status_get(hwdt->instance) &
                  WDT_SOFT_RST_STATUS_DONE;
    return IM_OK;
}

error_code_t hal_wdt_soft_reset_status_clear(hal_wdt_handle_t *hwdt)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_wdt_handle_is_valid(hwdt), IM_ERR_INVALID_PARAM);

    ll_wdt_soft_reset_status_clear(hwdt->instance);
    return IM_OK;
}

error_code_t hal_wdt_regs_dump(const hal_wdt_handle_t *hwdt)
{
#if (CONFIG_SDK_ENABLE_DEBUG_HELPERS) && (CONFIG_WDT_ENABLE_DEBUG_HELPERS)
    const char *name;
    wdt_regs_t *wdtx;

    IM_HAL_PARAM_CHECK_RETURN(hal_wdt_handle_is_valid(hwdt), IM_ERR_INVALID_PARAM);

    wdtx = hwdt->instance;
    name = (wdtx == HP_WDT) ? "HP_WDT" : "LP_WDT";

    IM_LOGI("%s register dump begin", name);
    IM_LOGI("%s addr:   0x%08x", name, (unsigned int)(uintptr_t)wdtx);
    hal_wdt_dump_reg(name, 0x000U, "FULL", wdtx->full);
    hal_wdt_dump_reg(name, 0x004U, "CNT_ENABLE", wdtx->cnt_enable);
    hal_wdt_dump_reg(name, 0x008U, "COUNT", wdtx->count);
    hal_wdt_dump_reg(name, 0x00CU, "CONTROL", wdtx->control);
    hal_wdt_dump_reg(name, 0x01CU, "CLOCK_STATUS", wdtx->clock_status);
    hal_wdt_dump_reg(name, 0x020U, "IR", wdtx->ir);
    hal_wdt_dump_reg(name, 0x030U, "IE", wdtx->ie);
    hal_wdt_dump_reg(name, 0x260U, "SOFT_RST", wdtx->soft_rst);
    hal_wdt_dump_reg(name, 0x270U, "SOFT_RST_ST", wdtx->soft_rst_st);
    IM_LOGI("%s register dump end", name);
    return IM_OK;
#else
    (void)hwdt;
    return IM_ERR_UNSUPPORTED;
#endif
}

error_code_t hal_wdt_state_get(const hal_wdt_handle_t *hwdt,
                               hal_wdt_state_t *state_out)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_wdt_handle_is_valid(hwdt), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(state_out != NULL, IM_ERR_INVALID_PARAM);

    *state_out = hwdt->state;
    return IM_OK;
}
