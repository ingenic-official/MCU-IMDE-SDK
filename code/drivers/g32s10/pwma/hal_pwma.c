/**
 * @file hal_pwma.c
 * @brief HAL implementation for G32S10 PWMA control.
 */
#include "hal_pwma.h"

#include "hal_cpm.h"
#include "im_check.h"
#include "im_config.h"
#include "im_log.h"

static bool hal_pwma_binary_value_is_valid(uint32_t value)
{
    return value <= 1U;
}

static bool hal_pwma_level_is_valid(hal_pwma_level_t level)
{
    return hal_pwma_binary_value_is_valid((uint32_t)level);
}

static bool hal_pwma_data_type_is_valid(hal_pwma_data_type_t data_type)
{
    return hal_pwma_binary_value_is_valid((uint32_t)data_type);
}

static bool hal_pwma_endian_is_valid(hal_pwma_endian_t endian)
{
    return hal_pwma_binary_value_is_valid((uint32_t)endian);
}

static bool hal_pwma_precision_is_valid(hal_pwma_precision_t precision)
{
    return hal_pwma_binary_value_is_valid((uint32_t)precision);
}

static bool hal_pwma_format_is_valid(hal_pwma_format_t format)
{
    return (uint32_t)format <= (uint32_t)HAL_PWMA_FORMAT_48K;
}

static bool hal_pwma_prescaler_is_valid(uint32_t prescaler)
{
    return (prescaler & ~PWMA_AUDIO_CON_PRESCALE_MASK) == 0U;
}

static bool hal_pwma_period_threshold_is_valid(uint32_t period_threshold)
{
    return (period_threshold >= 2U) &&
           ((period_threshold & ~PWMA_AUDIO_TH_MASK) == 0U);
}

static bool hal_pwma_high_threshold_is_valid(uint32_t high_threshold)
{
    return (high_threshold & ~PWMA_AUDIO_HIGH_MASK) == 0U;
}

static bool hal_pwma_volume_gain_is_valid(uint32_t gain)
{
    return (gain & ~PWMA_AUDIO_VOLUME_GAIN_MASK) == 0U;
}

static bool hal_pwma_handle_is_valid(const hal_pwma_handle_t *handle)
{
    return (handle != NULL) && (handle->instance != NULL) &&
           ll_pwma_is_instance(handle->instance);
}

static error_code_t hal_pwma_clock_enable(hal_pwma_handle_t *handle,
                                          uint32_t module_clock_hz)
{
    error_code_t ret;

    if (handle->clock_enabled &&
        ((module_clock_hz == 0U) || (module_clock_hz == handle->module_clock_hz))) {
        return IM_OK;
    }

    /* Program the module clock before the gate so the first register access
     * runs at the configured rate instead of the reset default. */
    if (module_clock_hz != 0U) {
        ret = hal_cpm_clk_set_rate_hz(HAL_CPM_ID_CLK_CGU_PWMA, module_clock_hz);
        if (ret != IM_OK) {
            return ret;
        }
    }

    if (!handle->clock_enabled) {
        ret = hal_cpm_clk_enable(HAL_CPM_ID_GATE_PWMA);
        if (ret != IM_OK) {
            return ret;
        }
        handle->clock_enabled = true;
    }

    handle->module_clock_hz = module_clock_hz;
#if !defined(CONFIG_CPM_ENABLE_STUB)
    /*
     * The divider search lands on a rate that is not greater than the request,
     * so read back the rate that actually took effect instead of trusting the
     * request. A stub CPM has no hardware to read, so the requested value is
     * kept there; boards use it to declare the fixed clock they run at.
     */
    {
        uint32_t applied_hz;

        if ((hal_cpm_clk_get_rate_hz(HAL_CPM_ID_CLK_CGU_PWMA, &applied_hz) == IM_OK) &&
            (applied_hz != 0U)) {
            handle->module_clock_hz = applied_hz;
        }
    }
#endif
    return IM_OK;
}

static error_code_t hal_pwma_clock_disable(hal_pwma_handle_t *handle)
{
    error_code_t ret;

    if (!handle->clock_enabled) {
        return IM_OK;
    }

    ret = hal_cpm_clk_disable(HAL_CPM_ID_GATE_PWMA);
    if (ret != IM_OK) {
        return ret;
    }

    handle->clock_enabled = false;
    handle->module_clock_hz = 0U;
    return IM_OK;
}

static void hal_pwma_default_callback(hal_pwma_handle_t *handle,
                                      uint32_t event_mask,
                                      void *user_data)
{
    (void)handle;
    (void)event_mask;
    (void)user_data;
}

#if (CONFIG_SDK_ENABLE_DEBUG_HELPERS) && (CONFIG_PWMA_ENABLE_DEBUG_HELPERS)
static void hal_pwma_dump_reg(const char *pwma_name,
                              uint32_t offset,
                              const char *reg_name,
                              uint32_t value)
{
    IM_LOGI("%s[0x%03x] %-18s = 0x%08x",
            pwma_name, (unsigned int)offset, reg_name, (unsigned int)value);
}

#if (HAL_PWMA_DUMP_READ_DMA_DATA == 0U)
static void hal_pwma_dump_skipped_reg(const char *pwma_name,
                                      uint32_t offset,
                                      const char *reg_name)
{
    IM_LOGI("%s[0x%03x] %-18s = <skip>",
            pwma_name, (unsigned int)offset, reg_name);
}
#endif
#endif

static error_code_t hal_pwma_check_input_config(const hal_pwma_input_config_t *input_config)
{
    IM_HAL_PARAM_CHECK_RETURN(input_config != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_pwma_data_type_is_valid(input_config->data_type),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_pwma_endian_is_valid(input_config->endian),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_pwma_precision_is_valid(input_config->precision),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_pwma_format_is_valid(input_config->format),
                              IM_ERR_INVALID_PARAM);

    return IM_OK;
}

static error_code_t hal_pwma_check_timing_config(
    const hal_pwma_timing_config_t *timing_config)
{
    IM_HAL_PARAM_CHECK_RETURN(timing_config != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_pwma_prescaler_is_valid(timing_config->prescaler),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(
        hal_pwma_period_threshold_is_valid(timing_config->period_threshold),
        IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(
        hal_pwma_high_threshold_is_valid(timing_config->high_threshold),
        IM_ERR_INVALID_PARAM);

    return IM_OK;
}

static error_code_t hal_pwma_check_output_level_config(
    const hal_pwma_output_level_config_t *output_level_config)
{
    IM_HAL_PARAM_CHECK_RETURN(output_level_config != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_pwma_level_is_valid(output_level_config->init_level),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_pwma_level_is_valid(output_level_config->idle_level),
                              IM_ERR_INVALID_PARAM);

    return IM_OK;
}

static error_code_t hal_pwma_check_volume_config(const hal_pwma_volume_config_t *volume_config)
{
    IM_HAL_PARAM_CHECK_RETURN(volume_config != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_pwma_volume_gain_is_valid(volume_config->volume_gain),
                              IM_ERR_INVALID_PARAM);

    return IM_OK;
}

static error_code_t hal_pwma_check_interrupt_config(
    const hal_pwma_interrupt_config_t *interrupt_config)
{
    IM_HAL_PARAM_CHECK_RETURN(interrupt_config != NULL, IM_ERR_INVALID_PARAM);

    return IM_OK;
}

static error_code_t hal_pwma_check_dma_config(const hal_pwma_dma_config_t *dma_config)
{
    IM_HAL_PARAM_CHECK_RETURN(dma_config != NULL, IM_ERR_INVALID_PARAM);

    return IM_OK;
}

static error_code_t hal_pwma_check_init_config(const hal_pwma_init_t *pwma_init)
{
    IM_HAL_PARAM_CHECK_RETURN(pwma_init != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_pwma_data_type_is_valid(pwma_init->data_type),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_pwma_endian_is_valid(pwma_init->endian),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_pwma_precision_is_valid(pwma_init->precision),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_pwma_format_is_valid(pwma_init->format),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_pwma_prescaler_is_valid(pwma_init->prescaler),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_pwma_period_threshold_is_valid(pwma_init->period_threshold),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_pwma_high_threshold_is_valid(pwma_init->high_threshold),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_pwma_level_is_valid(pwma_init->init_level),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_pwma_level_is_valid(pwma_init->idle_level),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_pwma_volume_gain_is_valid(pwma_init->volume_gain),
                              IM_ERR_INVALID_PARAM);

    return IM_OK;
}

void hal_pwma_struct_init(hal_pwma_init_t *pwma_init)
{
    IM_HAL_PARAM_CHECK_RETURN_VOID(pwma_init != NULL);

    pwma_init->data_type = HAL_PWMA_DATA_UNSIGNED;
    pwma_init->endian = HAL_PWMA_ENDIAN_LITTLE;
    pwma_init->init_level = HAL_PWMA_LEVEL_LOW;
    pwma_init->idle_level = HAL_PWMA_LEVEL_LOW;
    pwma_init->precision = HAL_PWMA_PRECISION_8BIT;
    pwma_init->format = HAL_PWMA_FORMAT_8K;
    pwma_init->module_clock_hz = 0U;
    pwma_init->prescaler = 0U;
    pwma_init->period_threshold = 0U;
    pwma_init->high_threshold = 0U;
    pwma_init->volume_gain = 0U;
    pwma_init->dma_enable = false;
    pwma_init->volume_down = false;
    pwma_init->first_wave_interrupt_masked = true;
    pwma_init->dma_fifo_empty_interrupt_masked = true;
}

error_code_t hal_pwma_handle_init(hal_pwma_handle_t *handle,
                                  pwma_regs_t *pwmax)
{
    hal_pwma_handle_t default_handle = {0};

    IM_HAL_PARAM_CHECK_RETURN(handle != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(ll_pwma_is_instance(pwmax),
                              IM_ERR_INVALID_PARAM);

    *handle = default_handle;
    handle->instance = pwmax;
    handle->state = HAL_PWMA_STATE_RESET;
    handle->dma_fifo_empty_callback = hal_pwma_default_callback;
    handle->first_wave_callback = hal_pwma_default_callback;

    return IM_OK;
}

error_code_t hal_pwma_configure_input(hal_pwma_handle_t *handle,
                                      const hal_pwma_input_config_t *input_config)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_pwma_handle_is_valid(handle),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_pwma_check_input_config(input_config) == IM_OK,
                              IM_ERR_INVALID_PARAM);

    ll_pwma_set_data_type(handle->instance, (uint8_t)input_config->data_type);
    ll_pwma_set_endian(handle->instance, (uint8_t)input_config->endian);
    ll_pwma_set_precision(handle->instance, (uint8_t)input_config->precision);
    ll_pwma_set_format(handle->instance, (uint8_t)input_config->format);

    return IM_OK;
}

error_code_t hal_pwma_configure_timing(hal_pwma_handle_t *handle,
                                       const hal_pwma_timing_config_t *timing_config)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_pwma_handle_is_valid(handle),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_pwma_check_timing_config(timing_config) == IM_OK,
                              IM_ERR_INVALID_PARAM);

    ll_pwma_set_prescaler(handle->instance, (uint8_t)timing_config->prescaler);
    ll_pwma_set_period_threshold(handle->instance, timing_config->period_threshold);
    ll_pwma_set_high_threshold(handle->instance, timing_config->high_threshold);

    return IM_OK;
}

error_code_t hal_pwma_configure_output_level(
    hal_pwma_handle_t *handle,
    const hal_pwma_output_level_config_t *output_level_config)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_pwma_handle_is_valid(handle),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_pwma_check_output_level_config(output_level_config) == IM_OK,
                              IM_ERR_INVALID_PARAM);

    ll_pwma_set_init_level(handle->instance, (uint8_t)output_level_config->init_level);
    ll_pwma_set_idle_level(handle->instance, (uint8_t)output_level_config->idle_level);

    return IM_OK;
}

error_code_t hal_pwma_configure_volume(hal_pwma_handle_t *handle,
                                       const hal_pwma_volume_config_t *volume_config)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_pwma_handle_is_valid(handle),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_pwma_check_volume_config(volume_config) == IM_OK,
                              IM_ERR_INVALID_PARAM);

    if (volume_config->volume_down) {
        ll_pwma_set_volume_down(handle->instance);
    } else {
        ll_pwma_set_volume_up(handle->instance);
    }
    ll_pwma_set_volume_gain(handle->instance, (uint8_t)volume_config->volume_gain);

    return IM_OK;
}

error_code_t hal_pwma_configure_interrupt(
    hal_pwma_handle_t *handle,
    const hal_pwma_interrupt_config_t *interrupt_config)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_pwma_handle_is_valid(handle),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_pwma_check_interrupt_config(interrupt_config) == IM_OK,
                              IM_ERR_INVALID_PARAM);

    if (interrupt_config->first_wave_interrupt_masked) {
        ll_pwma_mask_first_wave_interrupt(handle->instance);
    } else {
        ll_pwma_unmask_first_wave_interrupt(handle->instance);
    }

    if (interrupt_config->dma_fifo_empty_interrupt_masked) {
        ll_pwma_mask_dma_fifo_empty_interrupt(handle->instance);
    } else {
        ll_pwma_unmask_dma_fifo_empty_interrupt(handle->instance);
    }

    return IM_OK;
}

error_code_t hal_pwma_configure_dma(hal_pwma_handle_t *handle,
                                    const hal_pwma_dma_config_t *dma_config)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_pwma_handle_is_valid(handle),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_pwma_check_dma_config(dma_config) == IM_OK,
                              IM_ERR_INVALID_PARAM);

    if (dma_config->dma_enable) {
        ll_pwma_enable_dma(handle->instance);
    } else {
        ll_pwma_disable_dma(handle->instance);
    }

    return IM_OK;
}

error_code_t hal_pwma_init(hal_pwma_handle_t *handle,
                           const hal_pwma_init_t *pwma_init)
{
    hal_pwma_input_config_t input_config;
    hal_pwma_timing_config_t timing_config = {0};
    hal_pwma_output_level_config_t output_level_config;
    hal_pwma_volume_config_t volume_config;
    hal_pwma_interrupt_config_t interrupt_config;
    hal_pwma_dma_config_t dma_config;
    error_code_t ret;

    IM_HAL_PARAM_CHECK_RETURN(hal_pwma_handle_is_valid(handle),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_pwma_check_init_config(pwma_init) == IM_OK,
                              IM_ERR_INVALID_PARAM);

    /* Acquire the module clock before touching any PWMA register. */
    ret = hal_pwma_clock_enable(handle, pwma_init->module_clock_hz);
    if (ret != IM_OK) {
        return ret;
    }

    input_config.data_type = pwma_init->data_type;
    input_config.endian = pwma_init->endian;
    input_config.precision = pwma_init->precision;
    input_config.format = pwma_init->format;

    timing_config.prescaler = pwma_init->prescaler;
    timing_config.period_threshold = pwma_init->period_threshold;
    timing_config.high_threshold = pwma_init->high_threshold;

    output_level_config.init_level = pwma_init->init_level;
    output_level_config.idle_level = pwma_init->idle_level;

    volume_config.volume_down = pwma_init->volume_down;
    volume_config.volume_gain = pwma_init->volume_gain;

    interrupt_config.first_wave_interrupt_masked =
        pwma_init->first_wave_interrupt_masked;
    interrupt_config.dma_fifo_empty_interrupt_masked =
        pwma_init->dma_fifo_empty_interrupt_masked;

    dma_config.dma_enable = pwma_init->dma_enable;

    ll_pwma_disable_output(handle->instance);

    ret = hal_pwma_configure_input(handle, &input_config);
    if (ret != IM_OK) {
        goto rollback;
    }

    ret = hal_pwma_configure_timing(handle, &timing_config);
    if (ret != IM_OK) {
        goto rollback;
    }

    ret = hal_pwma_configure_output_level(handle, &output_level_config);
    if (ret != IM_OK) {
        goto rollback;
    }

    ret = hal_pwma_configure_volume(handle, &volume_config);
    if (ret != IM_OK) {
        goto rollback;
    }

    ret = hal_pwma_configure_interrupt(handle, &interrupt_config);
    if (ret != IM_OK) {
        goto rollback;
    }

    ret = hal_pwma_configure_dma(handle, &dma_config);
    if (ret != IM_OK) {
        goto rollback;
    }

    ll_pwma_apply_update(handle->instance);
    handle->state = HAL_PWMA_STATE_READY;

    return IM_OK;

rollback:
    /* A failed initialization must not leave the module gate open, and the
     * handle is not usable until hal_pwma_init() succeeds. */
    (void)hal_pwma_clock_disable(handle);
    handle->state = HAL_PWMA_STATE_RESET;
    return ret;
}

error_code_t hal_pwma_deinit(hal_pwma_handle_t *handle)
{
    error_code_t ret;

    IM_HAL_PARAM_CHECK_RETURN(hal_pwma_handle_is_valid(handle),
                              IM_ERR_INVALID_PARAM);

    ll_pwma_mask_first_wave_interrupt(handle->instance);
    ll_pwma_mask_dma_fifo_empty_interrupt(handle->instance);
    ll_pwma_disable_dma(handle->instance);
    ll_pwma_disable_output(handle->instance);
    ll_pwma_clear_first_wave(handle->instance);
    ll_pwma_clear_fifo(handle->instance);

    /* The handle is only uninitialized once the clock is really gone; a failed
     * release keeps the previous state so deinit stays retryable. */
    ret = hal_pwma_clock_disable(handle);
    if (ret == IM_OK) {
        handle->state = HAL_PWMA_STATE_RESET;
    }

    return ret;
}

error_code_t hal_pwma_apply_update(hal_pwma_handle_t *handle)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_pwma_handle_is_valid(handle),
                              IM_ERR_INVALID_PARAM);

    ll_pwma_apply_update(handle->instance);
    return IM_OK;
}

error_code_t hal_pwma_start(hal_pwma_handle_t *handle)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_pwma_handle_is_valid(handle),
                              IM_ERR_INVALID_PARAM);

    ll_pwma_enable_dma(handle->instance);
    ll_pwma_enable_output(handle->instance);
    handle->state = HAL_PWMA_STATE_ACTIVE;
    return IM_OK;
}

error_code_t hal_pwma_stop(hal_pwma_handle_t *handle)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_pwma_handle_is_valid(handle),
                              IM_ERR_INVALID_PARAM);
    ll_pwma_disable_output(handle->instance);
    handle->state = HAL_PWMA_STATE_READY;
    return IM_OK;
}

error_code_t hal_pwma_clear_fifo(hal_pwma_handle_t *handle)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_pwma_handle_is_valid(handle),
                              IM_ERR_INVALID_PARAM);

    ll_pwma_clear_fifo(handle->instance);
    return IM_OK;
}

error_code_t hal_pwma_clear_first_wave_flag(hal_pwma_handle_t *handle)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_pwma_handle_is_valid(handle),
                              IM_ERR_INVALID_PARAM);

    ll_pwma_clear_first_wave(handle->instance);
    return IM_OK;
}

error_code_t hal_pwma_soft_reset(hal_pwma_handle_t *handle)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_pwma_handle_is_valid(handle),
                              IM_ERR_INVALID_PARAM);

    ll_pwma_trigger_soft_reset(handle->instance);
    ll_pwma_release_soft_reset(handle->instance);
    handle->state = HAL_PWMA_STATE_RESET;
    return IM_OK;
}

error_code_t hal_pwma_clear_soft_reset_status(hal_pwma_handle_t *handle)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_pwma_handle_is_valid(handle),
                              IM_ERR_INVALID_PARAM);

    ll_pwma_clear_soft_reset_status(handle->instance);
    return IM_OK;
}

error_code_t hal_pwma_get_status(const hal_pwma_handle_t *handle,
                                 hal_pwma_status_t *status_out)
{
    IM_HAL_PARAM_CHECK_RETURN(status_out != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_pwma_handle_is_valid(handle),
                              IM_ERR_INVALID_PARAM);

    status_out->is_busy = ll_pwma_is_busy(handle->instance);
    status_out->is_working = ll_pwma_is_audio_working(handle->instance);
    status_out->is_dma_fifo_empty = ll_pwma_is_dma_fifo_empty(handle->instance);
    status_out->is_first_wave = ll_pwma_is_first_wave(handle->instance);
    status_out->is_dma_enabled = ll_pwma_is_dma_enabled(handle->instance);
    status_out->is_output_enabled = ll_pwma_is_output_enabled(handle->instance);
    status_out->is_soft_reset_asserted =ll_pwma_is_soft_reset_asserted(handle->instance);

    return IM_OK;
}

error_code_t hal_pwma_get_module_clock_hz(const hal_pwma_handle_t *handle,
                                          uint32_t *rate_hz_out)
{
    IM_HAL_PARAM_CHECK_RETURN(rate_hz_out != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_pwma_handle_is_valid(handle),
                              IM_ERR_INVALID_PARAM);

    *rate_hz_out = handle->module_clock_hz;
    return IM_OK;
}

error_code_t hal_pwma_format_to_sample_rate(hal_pwma_format_t format,
                                            uint32_t *sample_rate_hz_out)
{
    IM_HAL_PARAM_CHECK_RETURN(sample_rate_hz_out != NULL, IM_ERR_INVALID_PARAM);

    switch (format) {
    case HAL_PWMA_FORMAT_8K:
        *sample_rate_hz_out = 8000U;
        return IM_OK;
    case HAL_PWMA_FORMAT_16K:
        *sample_rate_hz_out = 16000U;
        return IM_OK;
    case HAL_PWMA_FORMAT_32K:
        *sample_rate_hz_out = 32000U;
        return IM_OK;
    case HAL_PWMA_FORMAT_44_1K:
        *sample_rate_hz_out = 44100U;
        return IM_OK;
    case HAL_PWMA_FORMAT_48K:
        *sample_rate_hz_out = 48000U;
        return IM_OK;
    default:
        return IM_ERR_INVALID_PARAM;
    }
}

error_code_t hal_pwma_regs_dump(const hal_pwma_handle_t *handle)
{
#if (CONFIG_SDK_ENABLE_DEBUG_HELPERS) && (CONFIG_PWMA_ENABLE_DEBUG_HELPERS)
    const char *name = "PWMA";

    IM_HAL_PARAM_CHECK_RETURN(hal_pwma_handle_is_valid(handle),
                              IM_ERR_INVALID_PARAM);

    IM_LOGI("%s register dump begin", name);
    IM_LOGI("%s addr:   0x%08x", name, (unsigned int)(uintptr_t)handle->instance);

    hal_pwma_dump_reg(name, 0x000U, "AUDIO_CON", handle->instance->audio_con);
    hal_pwma_dump_reg(name, 0x004U, "AUDIO_UPDATE", handle->instance->audio_update);
    hal_pwma_dump_reg(name, 0x008U, "AUDIO_ST", handle->instance->audio_st);
    hal_pwma_dump_reg(name, 0x00CU, "AUDIO_INT_MASK", handle->instance->audio_int_mask);
    hal_pwma_dump_reg(name, 0x010U, "AUDIO_TH", handle->instance->audio_th);
    hal_pwma_dump_reg(name, 0x014U, "AUDIO_HIGH", handle->instance->audio_high);
#if (HAL_PWMA_DUMP_READ_DMA_DATA != 0U)
    hal_pwma_dump_reg(name, 0x018U, "DMA_DATA", handle->instance->dma_data);
#else
    hal_pwma_dump_skipped_reg(name, 0x018U, "DMA_DATA");
#endif
    hal_pwma_dump_reg(name, 0x01CU, "AUDIO_VOLUME", handle->instance->audio_volume);
    hal_pwma_dump_reg(name, 0x020U, "SOFT_RESET", handle->instance->soft_reset);
    hal_pwma_dump_reg(name, 0x024U, "SOFT_RESET_STATUS", handle->instance->soft_reset_status);

    IM_LOGI("%s register dump end", name);
    return IM_OK;
#else
    (void)handle;
    return IM_ERR_UNSUPPORTED;
#endif
}

error_code_t hal_pwma_get_dma_data_addr(const hal_pwma_handle_t *handle,
                                        void **addr_out)
{
    IM_HAL_PARAM_CHECK_RETURN(addr_out != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_pwma_handle_is_valid(handle),
                              IM_ERR_INVALID_PARAM);

    *addr_out = ll_pwma_get_dma_data_addr(handle->instance);
    return IM_OK;
}

error_code_t hal_pwma_callback_register(hal_pwma_handle_t *handle,
                                        hal_pwma_callback_id_t callback_id,
                                        hal_pwma_callback_t callback)
{
    hal_pwma_callback_t registered_callback = (callback != NULL) ?
        callback : hal_pwma_default_callback;

    IM_HAL_PARAM_CHECK_RETURN(hal_pwma_handle_is_valid(handle),
                              IM_ERR_INVALID_PARAM);

    switch (callback_id) {
    case HAL_PWMA_CALLBACK_DMA_FIFO_EMPTY:
        handle->dma_fifo_empty_callback = registered_callback;
        break;
    case HAL_PWMA_CALLBACK_FIRST_WAVE:
        handle->first_wave_callback = registered_callback;
        break;
    default:
        return IM_ERR_INVALID_PARAM;
    }

    return IM_OK;
}

error_code_t hal_pwma_user_data_set(hal_pwma_handle_t *handle,
                                    void *user_data)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_pwma_handle_is_valid(handle),
                              IM_ERR_INVALID_PARAM);

    handle->user_data = user_data;
    return IM_OK;
}

void hal_pwma_irq_handler(hal_pwma_handle_t *handle)
{
    uint32_t dma_fifo_empty_events = 0U;
    uint32_t first_wave_events = 0U;

    IM_HAL_PARAM_CHECK_RETURN_VOID(hal_pwma_handle_is_valid(handle));

    /* Sticky one-shot: consume (W1C) and mask. */
    if (!ll_pwma_is_first_wave_interrupt_masked(handle->instance) &&
        ll_pwma_is_first_wave(handle->instance)) {
        ll_pwma_mask_first_wave_interrupt(handle->instance);
        ll_pwma_clear_first_wave(handle->instance);
        first_wave_events |= HAL_PWMA_EVENT_FIRST_WAVE;
    }

    if (!ll_pwma_is_dma_fifo_empty_interrupt_masked(handle->instance) &&
        ll_pwma_is_dma_fifo_empty(handle->instance)) {
        ll_pwma_mask_dma_fifo_empty_interrupt(handle->instance);
        dma_fifo_empty_events |= HAL_PWMA_EVENT_DMA_FIFO_EMPTY;
    }

    if (dma_fifo_empty_events != 0U) {
        handle->dma_fifo_empty_callback(handle,
                                        dma_fifo_empty_events,
                                        handle->user_data);
    }
    if (first_wave_events != 0U) {
        handle->first_wave_callback(handle,
                                    first_wave_events,
                                    handle->user_data);
    }
}
