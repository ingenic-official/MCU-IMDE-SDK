#include "hal_tcu.h"

#include "im_check.h"
#include "im_log.h"

static bool hal_tcu_instance_is_valid(const tcu_regs_t *instance)
{
    return IS_TCU_ALL_INSTANCE(instance);
}

static bool hal_tcu_handle_is_valid(const hal_tcu_handle_t *htcu)
{
    return (htcu != NULL) && hal_tcu_instance_is_valid(htcu->instance);
}

static void hal_tcu_error_set(hal_tcu_handle_t *htcu, uint32_t error_code)
{
    if (htcu != NULL) {
        htcu->error_code |= error_code;
    }
}

static bool hal_tcu_u8_bool_is_valid(uint8_t value)
{
    return (value == 0U) || (value == 1U);
}

static bool hal_tcu_channel_is_valid(uint8_t channel)
{
    return channel <= HAL_TCU_CHANNEL_MAX;
}

static bool hal_tcu_capture_channel_is_valid(uint8_t channel)
{
    return channel <= HAL_TCU_CAPTURE_CHANNEL_MAX;
}

static bool hal_tcu_quadrature_group_is_valid(uint8_t group)
{
    return group <= HAL_TCU_QUADRATURE_GROUP_MAX;
}

static bool hal_tcu_counter_value_is_valid(uint32_t value)
{
    return value <= HAL_TCU_COUNTER_MAX;
}

static bool hal_tcu_prescaler_is_valid(uint32_t prescaler)
{
    return prescaler <= HAL_TCU_PRESCALER_MAX;
}

static bool hal_tcu_count_mode_is_valid(uint8_t count_mode)
{
    return count_mode <= (uint8_t)HAL_TCU_COUNT_MODE_HALF_OR_Z;
}

static bool hal_tcu_edge_is_valid(uint8_t edge)
{
    return edge <= (uint8_t)HAL_TCU_EDGE_BOTH;
}

static bool hal_tcu_filter_value_is_valid(uint16_t filter_value)
{
    return filter_value <= HAL_TCU_FILTER_VALUE_MAX;
}

static bool hal_tcu_capture_num_is_valid(uint8_t capture_num)
{
    return capture_num >= HAL_TCU_CAPTURE_NUM_MIN;
}

static bool hal_tcu_interrupt_mask_is_valid(uint32_t interrupt_mask)
{
    return (interrupt_mask != 0U) &&
           ((interrupt_mask & ~HAL_TCU_INTERRUPT_MASK_ALL) == 0U);
}

static uint32_t hal_tcu_channel_event_mask(uint8_t channel)
{
    return TCU_FLAG_FULL(channel) | TCU_FLAG_CAPTURE(channel) | TCU_FLAG_HALF(channel);
}

static uint32_t hal_tcu_quadrature_channel_mask(uint8_t group)
{
    return (group == (uint8_t)HAL_TCU_QUADRATURE_GROUP_0) ?
           HAL_TCU_QUADRATURE_GROUP0_CHANNEL_MASK : HAL_TCU_QUADRATURE_GROUP1_CHANNEL_MASK;
}

static uint32_t hal_tcu_quadrature_group_flag_from_channel(uint8_t channel)
{
    if ((TCU_CHANNEL_FLAG(channel) & HAL_TCU_QUADRATURE_GROUP0_CHANNEL_MASK) != 0U) {
        return HAL_TCU_QUADRATURE_GROUP_FLAG(HAL_TCU_QUADRATURE_GROUP_0);
    }
    if ((TCU_CHANNEL_FLAG(channel) & HAL_TCU_QUADRATURE_GROUP1_CHANNEL_MASK) != 0U) {
        return HAL_TCU_QUADRATURE_GROUP_FLAG(HAL_TCU_QUADRATURE_GROUP_1);
    }

    return 0U;
}

static uint8_t hal_tcu_quadrature_a_channel(uint8_t group)
{
    return (group == (uint8_t)HAL_TCU_QUADRATURE_GROUP_0) ?
           HAL_TCU_QUADRATURE_GROUP0_A_CHANNEL : HAL_TCU_QUADRATURE_GROUP1_A_CHANNEL;
}

static uint8_t hal_tcu_quadrature_b_channel(uint8_t group)
{
    return (group == (uint8_t)HAL_TCU_QUADRATURE_GROUP_0) ?
           HAL_TCU_QUADRATURE_GROUP0_B_CHANNEL : HAL_TCU_QUADRATURE_GROUP1_B_CHANNEL;
}

static uint8_t hal_tcu_quadrature_z_channel(uint8_t group)
{
    return (group == (uint8_t)HAL_TCU_QUADRATURE_GROUP_0) ?
           HAL_TCU_QUADRATURE_GROUP0_Z_CHANNEL : HAL_TCU_QUADRATURE_GROUP1_Z_CHANNEL;
}

static uint32_t hal_tcu_quadrature_event_mask(uint8_t group)
{
    uint8_t a_channel = hal_tcu_quadrature_a_channel(group);
    uint8_t b_channel = hal_tcu_quadrature_b_channel(group);
    uint8_t z_channel = hal_tcu_quadrature_z_channel(group);

    return hal_tcu_channel_event_mask(a_channel) |
           hal_tcu_channel_event_mask(b_channel) |
           hal_tcu_channel_event_mask(z_channel);
}

static bool hal_tcu_timer_config_is_valid(const hal_tcu_timer_config_t *config)
{
    if ((config == NULL) || !hal_tcu_channel_is_valid(config->channel)) {
        return false;
    }

    return hal_tcu_counter_value_is_valid(config->full_value) &&
           hal_tcu_counter_value_is_valid(config->half_value) &&
           hal_tcu_counter_value_is_valid(config->count_value) &&
           hal_tcu_prescaler_is_valid(config->prescaler) &&
           hal_tcu_count_mode_is_valid(config->count_mode) &&
           hal_tcu_u8_bool_is_valid(config->extal_enable) &&
           hal_tcu_edge_is_valid(config->clock_edge) &&
           ((config->interrupt_mask & ~hal_tcu_channel_event_mask(config->channel)) == 0U);
}

static bool hal_tcu_capture_config_is_valid(const hal_tcu_capture_config_t *config)
{
    if ((config == NULL) || !hal_tcu_capture_channel_is_valid(config->channel)) {
        return false;
    }

    return hal_tcu_counter_value_is_valid(config->full_value) &&
           hal_tcu_counter_value_is_valid(config->half_value) &&
           hal_tcu_counter_value_is_valid(config->count_value) &&
           hal_tcu_prescaler_is_valid(config->prescaler) &&
           hal_tcu_count_mode_is_valid(config->count_mode) &&
           hal_tcu_u8_bool_is_valid(config->extal_enable) &&
           hal_tcu_edge_is_valid(config->clock_edge) &&
           hal_tcu_capture_num_is_valid(config->capture_num) &&
           hal_tcu_filter_value_is_valid(config->gpio0_filter_value) &&
           ((config->interrupt_mask & ~hal_tcu_channel_event_mask(config->channel)) == 0U);
}

static bool hal_tcu_quadrature_config_is_valid(const hal_tcu_quadrature_config_t *config)
{
    if ((config == NULL) || !hal_tcu_quadrature_group_is_valid(config->group)) {
        return false;
    }

    return hal_tcu_counter_value_is_valid(config->position_count_value) &&
           hal_tcu_counter_value_is_valid(config->position_full_value) &&
           hal_tcu_counter_value_is_valid(config->position_half_value) &&
           hal_tcu_counter_value_is_valid(config->phase_half_value) &&
           hal_tcu_counter_value_is_valid(config->index_half_value) &&
           hal_tcu_prescaler_is_valid(config->phase_prescaler) &&
           hal_tcu_filter_value_is_valid(config->gpio0_filter_value) &&
           hal_tcu_filter_value_is_valid(config->gpio1_filter_value) &&
           ((config->interrupt_mask & ~hal_tcu_quadrature_event_mask(config->group)) == 0U);
}

static bool hal_tcu_adc_trigger_value_is_valid(uint32_t value, uint8_t enable)
{
    if (enable == 0U) {
        return true;
    }

    return (value >= HAL_TCU_ADC_TRIGGER_VALUE_MIN) &&
           (value <= HAL_TCU_ADC_TRIGGER_VALUE_MAX);
}

static bool hal_tcu_adc_trigger_config_is_valid(const hal_tcu_adc_trigger_config_t *config)
{
    if (config == NULL) {
        return false;
    }

    return hal_tcu_u8_bool_is_valid(config->adc0_trigger_enable) &&
           hal_tcu_u8_bool_is_valid(config->adc1_trigger_enable) &&
           ((config->adc0_trigger_enable != 0U) ||
            (config->adc1_trigger_enable != 0U)) &&
           hal_tcu_adc_trigger_value_is_valid(config->half_value,
                                              config->adc0_trigger_enable) &&
           hal_tcu_adc_trigger_value_is_valid(config->full_value,
                                              config->adc1_trigger_enable) &&
           hal_tcu_counter_value_is_valid(config->count_value) &&
           hal_tcu_prescaler_is_valid(config->prescaler) &&
           hal_tcu_u8_bool_is_valid(config->extal_enable) &&
           hal_tcu_edge_is_valid(config->clock_edge);
}

static uint8_t hal_tcu_adc_trigger_count_mode_get(const hal_tcu_adc_trigger_config_t *config)
{
    if (config->adc0_trigger_enable == 0U) {
        return (uint8_t)HAL_TCU_COUNT_MODE_FULL;
    }

    if (config->adc1_trigger_enable == 0U) {
        return (uint8_t)HAL_TCU_COUNT_MODE_HALF;
    }

    if (config->half_value > config->full_value) {
        return (uint8_t)HAL_TCU_COUNT_MODE_HALF;
    }

    return (uint8_t)HAL_TCU_COUNT_MODE_FULL;
}

static bool hal_tcu_channel_is_configured(const hal_tcu_handle_t *htcu, uint8_t channel)
{
    return (htcu->configured_channel_mask & TCU_CHANNEL_FLAG(channel)) != 0U;
}

static bool hal_tcu_timer_channel_is_configured(const hal_tcu_handle_t *htcu, uint8_t channel)
{
    return (htcu->timer_channel_mask & TCU_CHANNEL_FLAG(channel)) != 0U;
}

static bool hal_tcu_capture_channel_is_configured(const hal_tcu_handle_t *htcu, uint8_t channel)
{
    return (htcu->capture_channel_mask & TCU_CHANNEL_FLAG(channel)) != 0U;
}

static bool hal_tcu_quadrature_group_is_configured(const hal_tcu_handle_t *htcu, uint8_t group)
{
    return (htcu->quadrature_group_mask & HAL_TCU_QUADRATURE_GROUP_FLAG(group)) != 0U;
}

static bool hal_tcu_adc_trigger_is_configured(const hal_tcu_handle_t *htcu)
{
    return htcu->adc_trigger_configured;
}

static bool hal_tcu_channel_is_active(const hal_tcu_handle_t *htcu, uint8_t channel)
{
    return (htcu->active_channel_mask & TCU_CHANNEL_FLAG(channel)) != 0U;
}

static void hal_tcu_active_mask_set(hal_tcu_handle_t *htcu, uint32_t channel_mask)
{
    htcu->active_channel_mask |= channel_mask & HAL_TCU_CHANNEL_MASK_ALL;
    htcu->state = HAL_TCU_STATE_BUSY;
}

static void hal_tcu_active_mask_clear(hal_tcu_handle_t *htcu, uint32_t channel_mask)
{
    htcu->active_channel_mask &= ~(channel_mask & HAL_TCU_CHANNEL_MASK_ALL);
    if (htcu->active_channel_mask == 0U) {
        htcu->state = HAL_TCU_STATE_READY;
    }
}

static void hal_tcu_default_callback(hal_tcu_handle_t *htcu, uint32_t event_mask)
{
    (void)htcu;
    (void)event_mask;
}

static void hal_tcu_default_callbacks_init(hal_tcu_handle_t *htcu)
{
    htcu->full_callback = hal_tcu_default_callback;
    htcu->half_callback = hal_tcu_default_callback;
    htcu->capture_callback = hal_tcu_default_callback;
}

#if (CONFIG_SDK_ENABLE_DEBUG_HELPERS) && (CONFIG_TCU_ENABLE_DEBUG_HELPERS)
static void hal_tcu_dump_reg(const char *tcu_name,
                             uint32_t offset,
                             const char *reg_name,
                             uint32_t value)
{
    IM_LOGI("%s[0x%03x] %-18s = 0x%08x",
            tcu_name,
            (unsigned int)offset,
            reg_name,
            (unsigned int)value);
}

static void hal_tcu_dump_indexed_reg(const char *tcu_name,
                                     uint32_t offset,
                                     const char *reg_name,
                                     uint32_t index,
                                     uint32_t value)
{
    IM_LOGI("%s[0x%03x] %s%-10u = 0x%08x",
            tcu_name,
            (unsigned int)offset,
            reg_name,
            (unsigned int)index,
            (unsigned int)value);
}
#endif

static void hal_tcu_common_counter_config(tcu_regs_t *tcux,
                                          uint8_t channel,
                                          uint32_t full_value,
                                          uint32_t half_value,
                                          uint32_t count_value,
                                          uint32_t prescaler,
                                          uint8_t count_mode,
                                          uint8_t extal_enable,
                                          uint8_t clock_edge)
{
    ll_tcu_full_set(tcux, channel, full_value);
    ll_tcu_half_set(tcux, channel, half_value);
    ll_tcu_count_set(tcux, channel, count_value);
    ll_tcu_prescaler_set(tcux, channel, prescaler);
    ll_tcu_control_set(tcux, channel, 0U);

    if (extal_enable != 0U) {
        ll_tcu_extal_enable(tcux, channel);
    }

    ll_tcu_clock_edge_set(tcux, channel, clock_edge);
    ll_tcu_count_mode_set(tcux, channel, count_mode);
}

static error_code_t hal_tcu_ready_check(hal_tcu_handle_t *htcu)
{
    if (htcu->state == HAL_TCU_STATE_RESET) {
        hal_tcu_error_set(htcu, HAL_TCU_ERROR_NOT_READY);
        return IM_ERR_NOT_READY;
    }

    return IM_OK;
}

static error_code_t hal_tcu_channel_idle_check(hal_tcu_handle_t *htcu, uint8_t channel)
{
    if (hal_tcu_channel_is_active(htcu, channel)) {
        hal_tcu_error_set(htcu, HAL_TCU_ERROR_BUSY);
        return IM_ERR_BUSY;
    }

    return IM_OK;
}

static error_code_t hal_tcu_channel_mask_idle_check(hal_tcu_handle_t *htcu, uint32_t channel_mask)
{
    if ((htcu->active_channel_mask & channel_mask) != 0U) {
        hal_tcu_error_set(htcu, HAL_TCU_ERROR_BUSY);
        return IM_ERR_BUSY;
    }

    return IM_OK;
}

static error_code_t hal_tcu_channel_start_common(hal_tcu_handle_t *htcu,
                                                 uint8_t channel,
                                                 uint32_t interrupt_mask)
{
    error_code_t status;
    uint32_t channel_mask;

    IM_HAL_PARAM_CHECK_RETURN((interrupt_mask & ~hal_tcu_channel_event_mask(channel)) == 0U,
                              IM_ERR_INVALID_PARAM);

    status = hal_tcu_ready_check(htcu);
    if (status != IM_OK) {
        return status;
    }
    if (!hal_tcu_channel_is_configured(htcu, channel)) {
        hal_tcu_error_set(htcu, HAL_TCU_ERROR_NOT_READY);
        return IM_ERR_NOT_READY;
    }
    status = hal_tcu_channel_idle_check(htcu, channel);
    if (status != IM_OK) {
        return status;
    }

    channel_mask = TCU_CHANNEL_FLAG(channel);
    if (interrupt_mask != 0U) {
        ll_tcu_interrupt_status_clear(htcu->instance, interrupt_mask);
        ll_tcu_interrupt_enable(htcu->instance, interrupt_mask);
    }

    ll_tcu_clock_enable(htcu->instance, channel_mask);
    ll_tcu_cnt_enable(htcu->instance, channel_mask);
    hal_tcu_active_mask_set(htcu, channel_mask);
    return IM_OK;
}

static error_code_t hal_tcu_channel_stop_common(hal_tcu_handle_t *htcu,
                                                uint8_t channel,
                                                uint32_t interrupt_mask)
{
    uint32_t channel_mask;

    IM_HAL_PARAM_CHECK_RETURN((interrupt_mask & ~hal_tcu_channel_event_mask(channel)) == 0U,
                              IM_ERR_INVALID_PARAM);

    channel_mask = TCU_CHANNEL_FLAG(channel);
    ll_tcu_cnt_disable(htcu->instance, channel_mask);
    ll_tcu_clock_disable(htcu->instance, channel_mask);
    if (interrupt_mask != 0U) {
        ll_tcu_interrupt_disable(htcu->instance, interrupt_mask);
    }

    hal_tcu_active_mask_clear(htcu, channel_mask);
    return IM_OK;
}

static error_code_t hal_tcu_channel_mask_start_common(hal_tcu_handle_t *htcu,
                                                      uint32_t channel_mask,
                                                      uint32_t interrupt_mask)
{
    error_code_t status;

    status = hal_tcu_ready_check(htcu);
    if (status != IM_OK) {
        return status;
    }
    if ((htcu->configured_channel_mask & channel_mask) != channel_mask) {
        hal_tcu_error_set(htcu, HAL_TCU_ERROR_NOT_READY);
        return IM_ERR_NOT_READY;
    }
    status = hal_tcu_channel_mask_idle_check(htcu, channel_mask);
    if (status != IM_OK) {
        return status;
    }

    if (interrupt_mask != 0U) {
        ll_tcu_interrupt_status_clear(htcu->instance, interrupt_mask);
        ll_tcu_interrupt_enable(htcu->instance, interrupt_mask);
    }

    ll_tcu_clock_enable(htcu->instance, channel_mask);
    ll_tcu_cnt_enable(htcu->instance, channel_mask);
    hal_tcu_active_mask_set(htcu, channel_mask);
    return IM_OK;
}

static error_code_t hal_tcu_channel_mask_stop_common(hal_tcu_handle_t *htcu,
                                                     uint32_t channel_mask,
                                                     uint32_t interrupt_mask)
{
    ll_tcu_cnt_disable(htcu->instance, channel_mask);
    ll_tcu_clock_disable(htcu->instance, channel_mask);
    if (interrupt_mask != 0U) {
        ll_tcu_interrupt_disable(htcu->instance, interrupt_mask);
    }

    hal_tcu_active_mask_clear(htcu, channel_mask);
    return IM_OK;
}

error_code_t hal_tcu_timer_config_default(hal_tcu_timer_config_t *config)
{
    IM_HAL_PARAM_CHECK_RETURN(config != NULL, IM_ERR_INVALID_PARAM);

    config->channel = 0U;
    config->full_value = HAL_TCU_COUNTER_MAX;
    config->half_value = HAL_TCU_COUNTER_MAX;
    config->count_value = 0U;
    config->prescaler = 0U;
    config->count_mode = (uint8_t)HAL_TCU_COUNT_MODE_FULL;
    config->extal_enable = 1U;
    config->clock_edge = (uint8_t)HAL_TCU_EDGE_POSITIVE;
    config->interrupt_mask = 0U;
    return IM_OK;
}

error_code_t hal_tcu_capture_config_default(hal_tcu_capture_config_t *config)
{
    IM_HAL_PARAM_CHECK_RETURN(config != NULL, IM_ERR_INVALID_PARAM);

    config->channel = 0U;
    config->full_value = HAL_TCU_COUNTER_MAX;
    config->half_value = HAL_TCU_COUNTER_MAX;
    config->count_value = 0U;
    config->prescaler = 0U;
    config->count_mode = (uint8_t)HAL_TCU_COUNT_MODE_FULL;
    config->extal_enable = 1U;
    config->clock_edge = (uint8_t)HAL_TCU_EDGE_POSITIVE;
    config->capture_num = HAL_TCU_CAPTURE_NUM_DEFAULT;
    config->gpio0_filter_value = 0U;
    config->interrupt_mask = 0U;
    return IM_OK;
}

error_code_t hal_tcu_quadrature_config_default(hal_tcu_quadrature_config_t *config)
{
    IM_HAL_PARAM_CHECK_RETURN(config != NULL, IM_ERR_INVALID_PARAM);

    config->group = (uint8_t)HAL_TCU_QUADRATURE_GROUP_0;
    config->position_count_value = HAL_TCU_QUADRATURE_POSITION_INIT;
    config->position_full_value = HAL_TCU_COUNTER_MAX;
    config->position_half_value = HAL_TCU_COUNTER_MAX;
    config->phase_half_value = HAL_TCU_COUNTER_MAX;
    config->index_half_value = HAL_TCU_COUNTER_MAX;
    config->phase_prescaler = 0U;
    config->gpio0_filter_value = 0U;
    config->gpio1_filter_value = 0U;
    config->interrupt_mask = 0U;
    return IM_OK;
}

error_code_t hal_tcu_adc_trigger_config_default(hal_tcu_adc_trigger_config_t *config)
{
    IM_HAL_PARAM_CHECK_RETURN(config != NULL, IM_ERR_INVALID_PARAM);

    config->full_value = HAL_TCU_ADC_TRIGGER_VALUE_MAX;
    config->half_value = HAL_TCU_ADC_TRIGGER_VALUE_MAX;
    config->count_value = 0U;
    config->prescaler = 0U;
    config->adc0_trigger_enable = 1U;
    config->adc1_trigger_enable = 1U;
    config->extal_enable = 1U;
    config->clock_edge = (uint8_t)HAL_TCU_EDGE_POSITIVE;
    return IM_OK;
}

error_code_t hal_tcu_handle_init(hal_tcu_handle_t *htcu, tcu_regs_t *instance)
{
    hal_tcu_handle_t default_handle = {0};

    IM_HAL_PARAM_CHECK_RETURN(htcu != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_tcu_instance_is_valid(instance), IM_ERR_INVALID_PARAM);

    *htcu = default_handle;
    htcu->instance = instance;
    htcu->state = HAL_TCU_STATE_RESET;
    htcu->error_code = HAL_TCU_ERROR_NONE;
    hal_tcu_default_callbacks_init(htcu);
    return IM_OK;
}

error_code_t hal_tcu_init(hal_tcu_handle_t *htcu)
{
    tcu_regs_t *tcux;
    uint8_t channel;

    IM_HAL_PARAM_CHECK_RETURN(hal_tcu_handle_is_valid(htcu), IM_ERR_INVALID_PARAM);

    tcux = htcu->instance;
    ll_tcu_cnt_disable(tcux, HAL_TCU_CHANNEL_MASK_ALL);
    ll_tcu_clock_disable(tcux, HAL_TCU_CHANNEL_MASK_ALL);
    ll_tcu_interrupt_disable(tcux, HAL_TCU_INTERRUPT_MASK_ALL);
    ll_tcu_interrupt_status_clear(tcux, HAL_TCU_INTERRUPT_MASK_ALL);

    for (channel = 0U; channel < HAL_TCU_CHANNEL_COUNT; channel++) {
        ll_tcu_full_set(tcux, channel, 0U);
        ll_tcu_half_set(tcux, channel, 0U);
        ll_tcu_count_set(tcux, channel, 0U);
        ll_tcu_control_set(tcux, channel, 0U);
        ll_tcu_capture_num_set(tcux, channel, 0U);
        ll_tcu_capture_source_set(tcux, channel, TCU_CAPTURE_SEL_CLOCK);
        ll_tcu_filter_gpio0_set(tcux, channel, 0U);
        ll_tcu_filter_gpio1_set(tcux, channel, 0U);
        ll_tcu_prescaler_set(tcux, channel, 0U);
    }

    htcu->configured_channel_mask = 0U;
    htcu->active_channel_mask = 0U;
    htcu->timer_channel_mask = 0U;
    htcu->capture_channel_mask = 0U;
    htcu->quadrature_group_mask = 0U;
    htcu->adc_trigger_configured = false;
    htcu->configured_interrupt_mask = 0U;
    htcu->error_code = HAL_TCU_ERROR_NONE;
    hal_tcu_default_callbacks_init(htcu);
    htcu->state = HAL_TCU_STATE_READY;
    return IM_OK;
}

error_code_t hal_tcu_deinit(hal_tcu_handle_t *htcu)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_tcu_handle_is_valid(htcu), IM_ERR_INVALID_PARAM);

    ll_tcu_cnt_disable(htcu->instance, HAL_TCU_CHANNEL_MASK_ALL);
    ll_tcu_clock_disable(htcu->instance, HAL_TCU_CHANNEL_MASK_ALL);
    ll_tcu_interrupt_disable(htcu->instance, HAL_TCU_INTERRUPT_MASK_ALL);
    ll_tcu_interrupt_status_clear(htcu->instance, HAL_TCU_INTERRUPT_MASK_ALL);

    htcu->configured_channel_mask = 0U;
    htcu->active_channel_mask = 0U;
    htcu->timer_channel_mask = 0U;
    htcu->capture_channel_mask = 0U;
    htcu->quadrature_group_mask = 0U;
    htcu->adc_trigger_configured = false;
    htcu->configured_interrupt_mask = 0U;
    htcu->error_code = HAL_TCU_ERROR_NONE;
    htcu->state = HAL_TCU_STATE_RESET;
    return IM_OK;
}

error_code_t hal_tcu_timer_config(hal_tcu_handle_t *htcu,
                                  const hal_tcu_timer_config_t *config)
{
    error_code_t status;
    uint8_t channel;
    uint32_t channel_mask;

    IM_HAL_PARAM_CHECK_RETURN(hal_tcu_handle_is_valid(htcu), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_tcu_timer_config_is_valid(config),
                              IM_ERR_INVALID_PARAM);

    status = hal_tcu_ready_check(htcu);
    if (status != IM_OK) {
        return status;
    }

    channel = config->channel;
    status = hal_tcu_channel_idle_check(htcu, channel);
    if (status != IM_OK) {
        return status;
    }

    hal_tcu_common_counter_config(htcu->instance,
                                  channel,
                                  config->full_value,
                                  config->half_value,
                                  config->count_value,
                                  config->prescaler,
                                  config->count_mode,
                                  config->extal_enable,
                                  config->clock_edge);

    channel_mask = TCU_CHANNEL_FLAG(channel);
    htcu->configured_channel_mask |= channel_mask;
    htcu->timer_channel_mask |= channel_mask;
    htcu->capture_channel_mask &= ~channel_mask;
    htcu->quadrature_group_mask &= ~hal_tcu_quadrature_group_flag_from_channel(channel);
    if (channel == HAL_TCU_ADC_TRIGGER_CHANNEL) {
        htcu->adc_trigger_configured = false;
    }
    htcu->configured_interrupt_mask &= ~hal_tcu_channel_event_mask(channel);
    htcu->configured_interrupt_mask |= config->interrupt_mask;
    return IM_OK;
}

error_code_t hal_tcu_capture_config(hal_tcu_handle_t *htcu,
                                    const hal_tcu_capture_config_t *config)
{
    error_code_t status;
    uint8_t channel;
    uint32_t channel_mask;

    IM_HAL_PARAM_CHECK_RETURN(hal_tcu_handle_is_valid(htcu), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_tcu_capture_config_is_valid(config),
                              IM_ERR_INVALID_PARAM);

    status = hal_tcu_ready_check(htcu);
    if (status != IM_OK) {
        return status;
    }

    channel = config->channel;
    status = hal_tcu_channel_idle_check(htcu, channel);
    if (status != IM_OK) {
        return status;
    }

    hal_tcu_common_counter_config(htcu->instance,
                                  channel,
                                  config->full_value,
                                  config->half_value,
                                  config->count_value,
                                  config->prescaler,
                                  config->count_mode,
                                  config->extal_enable,
                                  config->clock_edge);

    ll_tcu_clock_enable(htcu->instance, TCU_CHANNEL_FLAG(channel));
    ll_tcu_gpio0_enable(htcu->instance, channel);
    ll_tcu_capture_source_set(htcu->instance, channel, TCU_CAPTURE_SEL_GPIO0);
    ll_tcu_capture_num_set(htcu->instance, channel, config->capture_num);
    ll_tcu_filter_gpio0_set(htcu->instance, channel, config->gpio0_filter_value);

    channel_mask = TCU_CHANNEL_FLAG(channel);
    htcu->configured_channel_mask |= channel_mask;
    htcu->timer_channel_mask &= ~channel_mask;
    htcu->capture_channel_mask |= channel_mask;
    htcu->quadrature_group_mask &= ~hal_tcu_quadrature_group_flag_from_channel(channel);
    if (channel == HAL_TCU_ADC_TRIGGER_CHANNEL) {
        htcu->adc_trigger_configured = false;
    }
    htcu->configured_interrupt_mask &= ~hal_tcu_channel_event_mask(channel);
    htcu->configured_interrupt_mask |= config->interrupt_mask;
    return IM_OK;
}

error_code_t hal_tcu_quadrature_config(hal_tcu_handle_t *htcu,
                                       const hal_tcu_quadrature_config_t *config)
{
    error_code_t status;
    uint8_t group;
    uint8_t a_channel;
    uint8_t b_channel;
    uint8_t z_channel;
    uint32_t channel_mask;
    uint32_t event_mask;

    IM_HAL_PARAM_CHECK_RETURN(hal_tcu_handle_is_valid(htcu), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_tcu_quadrature_config_is_valid(config),
                              IM_ERR_INVALID_PARAM);

    status = hal_tcu_ready_check(htcu);
    if (status != IM_OK) {
        return status;
    }

    group = config->group;
    channel_mask = hal_tcu_quadrature_channel_mask(group);
    status = hal_tcu_channel_mask_idle_check(htcu, channel_mask);
    if (status != IM_OK) {
        return status;
    }

    ll_tcu_clock_enable(htcu->instance, channel_mask);

    a_channel = hal_tcu_quadrature_a_channel(group);
    b_channel = hal_tcu_quadrature_b_channel(group);
    z_channel = hal_tcu_quadrature_z_channel(group);

    hal_tcu_common_counter_config(htcu->instance,
                                  a_channel,
                                  config->position_full_value,
                                  config->position_half_value,
                                  config->position_count_value,
                                  0U,
                                  (uint8_t)HAL_TCU_COUNT_MODE_HALF_OR_Z,
                                  1U,
                                  (uint8_t)HAL_TCU_EDGE_NONE);
    ll_tcu_gpio0_enable(htcu->instance, a_channel);
    ll_tcu_gpio1_enable(htcu->instance, a_channel);
    ll_tcu_gpio0_edge_set(htcu->instance, a_channel, (uint8_t)HAL_TCU_EDGE_BOTH);
    ll_tcu_gpio1_edge_set(htcu->instance, a_channel, (uint8_t)HAL_TCU_EDGE_BOTH);
    ll_tcu_direction_select_set(htcu->instance, a_channel, TCU_DIRECTION_SEL_QUADRATURE);
    ll_tcu_store_enable(htcu->instance, a_channel);
    ll_tcu_store_edge_set(htcu->instance, a_channel, (uint8_t)HAL_TCU_EDGE_POSITIVE);

    hal_tcu_common_counter_config(htcu->instance,
                                  b_channel,
                                  HAL_TCU_COUNTER_MAX,
                                  config->phase_half_value,
                                  0U,
                                  config->phase_prescaler,
                                  (uint8_t)HAL_TCU_COUNT_MODE_HALF,
                                  1U,
                                  (uint8_t)HAL_TCU_EDGE_POSITIVE);

    hal_tcu_common_counter_config(htcu->instance,
                                  z_channel,
                                  HAL_TCU_COUNTER_MAX,
                                  config->index_half_value,
                                  0U,
                                  0U,
                                  (uint8_t)HAL_TCU_COUNT_MODE_HALF,
                                  1U,
                                  (uint8_t)HAL_TCU_EDGE_NONE);
    ll_tcu_gpio0_enable(htcu->instance, z_channel);
    ll_tcu_gpio0_edge_set(htcu->instance, z_channel, (uint8_t)HAL_TCU_EDGE_POSITIVE);
    ll_tcu_store_enable(htcu->instance, z_channel);
    ll_tcu_store_edge_set(htcu->instance, z_channel, (uint8_t)HAL_TCU_EDGE_POSITIVE);

    ll_tcu_filter_gpio0_set(htcu->instance, a_channel, config->gpio0_filter_value);
    ll_tcu_filter_gpio1_set(htcu->instance, a_channel, config->gpio1_filter_value);
    ll_tcu_filter_gpio0_set(htcu->instance, z_channel, config->gpio0_filter_value);

    event_mask = hal_tcu_quadrature_event_mask(group);
    htcu->configured_channel_mask |= channel_mask;
    htcu->timer_channel_mask &= ~channel_mask;
    htcu->capture_channel_mask &= ~channel_mask;
    htcu->quadrature_group_mask |= HAL_TCU_QUADRATURE_GROUP_FLAG(group);
    if ((channel_mask & TCU_CHANNEL_FLAG(HAL_TCU_ADC_TRIGGER_CHANNEL)) != 0U) {
        htcu->adc_trigger_configured = false;
    }
    htcu->configured_interrupt_mask &= ~event_mask;
    htcu->configured_interrupt_mask |= config->interrupt_mask;
    return IM_OK;
}

error_code_t hal_tcu_adc_trigger_config(hal_tcu_handle_t *htcu,
                                        const hal_tcu_adc_trigger_config_t *config)
{
    error_code_t status;
    uint32_t channel_mask;
    uint32_t full_value;
    uint32_t half_value;

    IM_HAL_PARAM_CHECK_RETURN(hal_tcu_handle_is_valid(htcu), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_tcu_adc_trigger_config_is_valid(config),
                              IM_ERR_INVALID_PARAM);

    status = hal_tcu_ready_check(htcu);
    if (status != IM_OK) {
        return status;
    }
    status = hal_tcu_channel_idle_check(htcu, HAL_TCU_ADC_TRIGGER_CHANNEL);
    if (status != IM_OK) {
        return status;
    }

    full_value = (config->adc1_trigger_enable != 0U) ?
                 config->full_value : HAL_TCU_ADC_TRIGGER_DISABLE_VALUE;
    half_value = (config->adc0_trigger_enable != 0U) ?
                 config->half_value : HAL_TCU_ADC_TRIGGER_DISABLE_VALUE;

    hal_tcu_common_counter_config(htcu->instance,
                                  HAL_TCU_ADC_TRIGGER_CHANNEL,
                                  full_value,
                                  half_value,
                                  config->count_value,
                                  config->prescaler,
                                  hal_tcu_adc_trigger_count_mode_get(config),
                                  config->extal_enable,
                                  config->clock_edge);

    channel_mask = TCU_CHANNEL_FLAG(HAL_TCU_ADC_TRIGGER_CHANNEL);
    htcu->configured_channel_mask |= channel_mask;
    htcu->timer_channel_mask &= ~channel_mask;
    htcu->capture_channel_mask &= ~channel_mask;
    htcu->quadrature_group_mask &= ~hal_tcu_quadrature_group_flag_from_channel(HAL_TCU_ADC_TRIGGER_CHANNEL);
    htcu->configured_interrupt_mask &= ~hal_tcu_channel_event_mask(HAL_TCU_ADC_TRIGGER_CHANNEL);
    htcu->adc_trigger_configured = true;
    return IM_OK;
}

error_code_t hal_tcu_period_set(hal_tcu_handle_t *htcu,
                                uint8_t channel,
                                uint32_t full_value,
                                uint32_t half_value)
{
    error_code_t status;

    IM_HAL_PARAM_CHECK_RETURN(hal_tcu_handle_is_valid(htcu), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_tcu_channel_is_valid(channel), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_tcu_counter_value_is_valid(full_value),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_tcu_counter_value_is_valid(half_value),
                              IM_ERR_INVALID_PARAM);

    status = hal_tcu_ready_check(htcu);
    if (status != IM_OK) {
        return status;
    }

    ll_tcu_full_set(htcu->instance, channel, full_value);
    ll_tcu_half_set(htcu->instance, channel, half_value);
    return IM_OK;
}

error_code_t hal_tcu_count_set(hal_tcu_handle_t *htcu,
                               uint8_t channel,
                               uint32_t count_value)
{
    error_code_t status;

    IM_HAL_PARAM_CHECK_RETURN(hal_tcu_handle_is_valid(htcu), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_tcu_channel_is_valid(channel), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_tcu_counter_value_is_valid(count_value),
                              IM_ERR_INVALID_PARAM);

    status = hal_tcu_ready_check(htcu);
    if (status != IM_OK) {
        return status;
    }

    ll_tcu_count_set(htcu->instance, channel, count_value);
    return IM_OK;
}

error_code_t hal_tcu_count_get(const hal_tcu_handle_t *htcu,
                               uint8_t channel,
                               uint32_t *count_out)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_tcu_handle_is_valid(htcu), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_tcu_channel_is_valid(channel), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(count_out != NULL, IM_ERR_INVALID_PARAM);

    *count_out = ll_tcu_count_get(htcu->instance, channel) & TCU_CHANNEL_VALUE_MASK;
    return IM_OK;
}

error_code_t hal_tcu_prescaler_set(hal_tcu_handle_t *htcu,
                                   uint8_t channel,
                                   uint32_t prescaler)
{
    error_code_t status;

    IM_HAL_PARAM_CHECK_RETURN(hal_tcu_handle_is_valid(htcu), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_tcu_channel_is_valid(channel), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_tcu_prescaler_is_valid(prescaler),
                              IM_ERR_INVALID_PARAM);

    status = hal_tcu_ready_check(htcu);
    if (status != IM_OK) {
        return status;
    }
    status = hal_tcu_channel_idle_check(htcu, channel);
    if (status != IM_OK) {
        return status;
    }

    ll_tcu_prescaler_set(htcu->instance, channel, prescaler);
    return IM_OK;
}

error_code_t hal_tcu_prescaler_get(const hal_tcu_handle_t *htcu,
                                   uint8_t channel,
                                   uint32_t *prescaler_out)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_tcu_handle_is_valid(htcu), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_tcu_channel_is_valid(channel), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(prescaler_out != NULL, IM_ERR_INVALID_PARAM);

    *prescaler_out = ll_tcu_prescaler_get(htcu->instance, channel) & TCU_PRESCALER_TPRE_MASK;
    return IM_OK;
}

error_code_t hal_tcu_timer_start(hal_tcu_handle_t *htcu, uint8_t channel)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_tcu_handle_is_valid(htcu), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_tcu_channel_is_valid(channel), IM_ERR_INVALID_PARAM);

    if (!hal_tcu_timer_channel_is_configured(htcu, channel)) {
        hal_tcu_error_set(htcu, HAL_TCU_ERROR_NOT_READY);
        return IM_ERR_NOT_READY;
    }

    return hal_tcu_channel_start_common(htcu, channel, 0U);
}

error_code_t hal_tcu_timer_start_it(hal_tcu_handle_t *htcu, uint8_t channel)
{
    uint32_t interrupt_mask;

    IM_HAL_PARAM_CHECK_RETURN(hal_tcu_handle_is_valid(htcu), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_tcu_channel_is_valid(channel), IM_ERR_INVALID_PARAM);

    if (!hal_tcu_timer_channel_is_configured(htcu, channel)) {
        hal_tcu_error_set(htcu, HAL_TCU_ERROR_NOT_READY);
        return IM_ERR_NOT_READY;
    }

    interrupt_mask = htcu->configured_interrupt_mask & hal_tcu_channel_event_mask(channel);
    if (interrupt_mask == 0U) {
        hal_tcu_error_set(htcu, HAL_TCU_ERROR_NOT_READY);
        return IM_ERR_NOT_READY;
    }

    return hal_tcu_channel_start_common(htcu, channel, interrupt_mask);
}

error_code_t hal_tcu_timer_stop(hal_tcu_handle_t *htcu, uint8_t channel)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_tcu_handle_is_valid(htcu), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_tcu_channel_is_valid(channel), IM_ERR_INVALID_PARAM);

    if (!hal_tcu_timer_channel_is_configured(htcu, channel)) {
        hal_tcu_error_set(htcu, HAL_TCU_ERROR_NOT_READY);
        return IM_ERR_NOT_READY;
    }

    return hal_tcu_channel_stop_common(htcu, channel, 0U);
}

error_code_t hal_tcu_timer_stop_it(hal_tcu_handle_t *htcu, uint8_t channel)
{
    uint32_t interrupt_mask;

    IM_HAL_PARAM_CHECK_RETURN(hal_tcu_handle_is_valid(htcu), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_tcu_channel_is_valid(channel), IM_ERR_INVALID_PARAM);

    if (!hal_tcu_timer_channel_is_configured(htcu, channel)) {
        hal_tcu_error_set(htcu, HAL_TCU_ERROR_NOT_READY);
        return IM_ERR_NOT_READY;
    }

    interrupt_mask = htcu->configured_interrupt_mask & hal_tcu_channel_event_mask(channel);
    return hal_tcu_channel_stop_common(htcu, channel, interrupt_mask);
}

error_code_t hal_tcu_capture_start(hal_tcu_handle_t *htcu, uint8_t channel)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_tcu_handle_is_valid(htcu), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_tcu_capture_channel_is_valid(channel),
                              IM_ERR_INVALID_PARAM);

    if (!hal_tcu_capture_channel_is_configured(htcu, channel)) {
        hal_tcu_error_set(htcu, HAL_TCU_ERROR_NOT_READY);
        return IM_ERR_NOT_READY;
    }

    return hal_tcu_channel_start_common(htcu, channel, 0U);
}

error_code_t hal_tcu_capture_start_it(hal_tcu_handle_t *htcu, uint8_t channel)
{
    uint32_t interrupt_mask;

    IM_HAL_PARAM_CHECK_RETURN(hal_tcu_handle_is_valid(htcu), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_tcu_capture_channel_is_valid(channel),
                              IM_ERR_INVALID_PARAM);

    if (!hal_tcu_capture_channel_is_configured(htcu, channel)) {
        hal_tcu_error_set(htcu, HAL_TCU_ERROR_NOT_READY);
        return IM_ERR_NOT_READY;
    }

    interrupt_mask = htcu->configured_interrupt_mask & hal_tcu_channel_event_mask(channel);
    if (interrupt_mask == 0U) {
        interrupt_mask = TCU_FLAG_CAPTURE(channel);
    }

    return hal_tcu_channel_start_common(htcu, channel, interrupt_mask);
}

error_code_t hal_tcu_capture_stop(hal_tcu_handle_t *htcu, uint8_t channel)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_tcu_handle_is_valid(htcu), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_tcu_capture_channel_is_valid(channel),
                              IM_ERR_INVALID_PARAM);

    if (!hal_tcu_capture_channel_is_configured(htcu, channel)) {
        hal_tcu_error_set(htcu, HAL_TCU_ERROR_NOT_READY);
        return IM_ERR_NOT_READY;
    }

    return hal_tcu_channel_stop_common(htcu, channel, 0U);
}

error_code_t hal_tcu_capture_stop_it(hal_tcu_handle_t *htcu, uint8_t channel)
{
    uint32_t interrupt_mask;

    IM_HAL_PARAM_CHECK_RETURN(hal_tcu_handle_is_valid(htcu), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_tcu_capture_channel_is_valid(channel),
                              IM_ERR_INVALID_PARAM);

    if (!hal_tcu_capture_channel_is_configured(htcu, channel)) {
        hal_tcu_error_set(htcu, HAL_TCU_ERROR_NOT_READY);
        return IM_ERR_NOT_READY;
    }

    interrupt_mask = htcu->configured_interrupt_mask & hal_tcu_channel_event_mask(channel);
    if (interrupt_mask == 0U) {
        interrupt_mask = TCU_FLAG_CAPTURE(channel);
    }

    return hal_tcu_channel_stop_common(htcu, channel, interrupt_mask);
}

error_code_t hal_tcu_capture_value_get(const hal_tcu_handle_t *htcu,
                                       uint8_t channel,
                                       hal_tcu_capture_value_t *value_out)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_tcu_handle_is_valid(htcu), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_tcu_capture_channel_is_valid(channel),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(value_out != NULL, IM_ERR_INVALID_PARAM);

    value_out->high = (uint16_t)ll_tcu_capture_high_get(htcu->instance, channel);
    value_out->period = (uint16_t)ll_tcu_capture_period_get(htcu->instance, channel);
    return IM_OK;
}

error_code_t hal_tcu_capture_level_get(const hal_tcu_handle_t *htcu,
                                       uint8_t *level_out)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_tcu_handle_is_valid(htcu), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(level_out != NULL, IM_ERR_INVALID_PARAM);

    *level_out = (uint8_t)(ll_tcu_hall_state_get(htcu->instance) & TCU_HALL_STATE_MASK);
    return IM_OK;
}

error_code_t hal_tcu_capture_channel_level_get(const hal_tcu_handle_t *htcu,
                                               uint8_t channel,
                                               uint8_t *level_out)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_tcu_handle_is_valid(htcu), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_tcu_capture_channel_is_valid(channel),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(level_out != NULL, IM_ERR_INVALID_PARAM);

    *level_out = (uint8_t)ll_tcu_hall_state_channel_get(htcu->instance, channel);
    return IM_OK;
}

error_code_t hal_tcu_quadrature_start(hal_tcu_handle_t *htcu, uint8_t group)
{
    uint32_t channel_mask;

    IM_HAL_PARAM_CHECK_RETURN(hal_tcu_handle_is_valid(htcu), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_tcu_quadrature_group_is_valid(group),
                              IM_ERR_INVALID_PARAM);

    if (!hal_tcu_quadrature_group_is_configured(htcu, group)) {
        hal_tcu_error_set(htcu, HAL_TCU_ERROR_NOT_READY);
        return IM_ERR_NOT_READY;
    }

    channel_mask = hal_tcu_quadrature_channel_mask(group);
    return hal_tcu_channel_mask_start_common(htcu, channel_mask, 0U);
}

error_code_t hal_tcu_quadrature_start_it(hal_tcu_handle_t *htcu, uint8_t group)
{
    uint32_t channel_mask;
    uint32_t interrupt_mask;

    IM_HAL_PARAM_CHECK_RETURN(hal_tcu_handle_is_valid(htcu), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_tcu_quadrature_group_is_valid(group),
                              IM_ERR_INVALID_PARAM);

    if (!hal_tcu_quadrature_group_is_configured(htcu, group)) {
        hal_tcu_error_set(htcu, HAL_TCU_ERROR_NOT_READY);
        return IM_ERR_NOT_READY;
    }

    channel_mask = hal_tcu_quadrature_channel_mask(group);
    interrupt_mask = htcu->configured_interrupt_mask & hal_tcu_quadrature_event_mask(group);
    if (interrupt_mask == 0U) {
        interrupt_mask = TCU_FLAG_HALF(hal_tcu_quadrature_b_channel(group)) |
                         TCU_FLAG_HALF(hal_tcu_quadrature_z_channel(group));
    }

    return hal_tcu_channel_mask_start_common(htcu, channel_mask, interrupt_mask);
}

error_code_t hal_tcu_quadrature_stop(hal_tcu_handle_t *htcu, uint8_t group)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_tcu_handle_is_valid(htcu), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_tcu_quadrature_group_is_valid(group),
                              IM_ERR_INVALID_PARAM);

    if (!hal_tcu_quadrature_group_is_configured(htcu, group)) {
        hal_tcu_error_set(htcu, HAL_TCU_ERROR_NOT_READY);
        return IM_ERR_NOT_READY;
    }

    return hal_tcu_channel_mask_stop_common(htcu,
                                            hal_tcu_quadrature_channel_mask(group),
                                            0U);
}

error_code_t hal_tcu_quadrature_stop_it(hal_tcu_handle_t *htcu, uint8_t group)
{
    uint32_t interrupt_mask;

    IM_HAL_PARAM_CHECK_RETURN(hal_tcu_handle_is_valid(htcu), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_tcu_quadrature_group_is_valid(group),
                              IM_ERR_INVALID_PARAM);

    if (!hal_tcu_quadrature_group_is_configured(htcu, group)) {
        hal_tcu_error_set(htcu, HAL_TCU_ERROR_NOT_READY);
        return IM_ERR_NOT_READY;
    }

    interrupt_mask = htcu->configured_interrupt_mask & hal_tcu_quadrature_event_mask(group);
    if (interrupt_mask == 0U) {
        interrupt_mask = TCU_FLAG_HALF(hal_tcu_quadrature_b_channel(group)) |
                         TCU_FLAG_HALF(hal_tcu_quadrature_z_channel(group));
    }

    return hal_tcu_channel_mask_stop_common(htcu,
                                            hal_tcu_quadrature_channel_mask(group),
                                            interrupt_mask);
}

error_code_t hal_tcu_quadrature_position_get(const hal_tcu_handle_t *htcu,
                                             uint8_t group,
                                             uint32_t *position_out)
{
    uint8_t channel;

    IM_HAL_PARAM_CHECK_RETURN(hal_tcu_handle_is_valid(htcu), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_tcu_quadrature_group_is_valid(group),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(position_out != NULL, IM_ERR_INVALID_PARAM);

    channel = hal_tcu_quadrature_a_channel(group);
    *position_out = ll_tcu_count_get(htcu->instance, channel) & TCU_CHANNEL_VALUE_MASK;
    return IM_OK;
}

static error_code_t hal_tcu_quadrature_value_get_common(const hal_tcu_handle_t *htcu,
                                                        uint8_t group,
                                                        uint8_t channel,
                                                        hal_tcu_quadrature_value_t *value_out)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_tcu_handle_is_valid(htcu), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_tcu_quadrature_group_is_valid(group),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(value_out != NULL, IM_ERR_INVALID_PARAM);

    if (!hal_tcu_quadrature_group_is_configured(htcu, group)) {
        return IM_ERR_NOT_READY;
    }

    value_out->current = (uint16_t)ll_tcu_store_current_get(htcu->instance, channel);
    value_out->previous = (uint16_t)ll_tcu_store_previous_get(htcu->instance, channel);
    return IM_OK;
}

error_code_t hal_tcu_quadrature_position_value_get(const hal_tcu_handle_t *htcu,
                                                   uint8_t group,
                                                   hal_tcu_quadrature_value_t *value_out)
{
    return hal_tcu_quadrature_value_get_common(htcu,
                                               group,
                                               hal_tcu_quadrature_a_channel(group),
                                               value_out);
}

error_code_t hal_tcu_quadrature_index_value_get(const hal_tcu_handle_t *htcu,
                                                uint8_t group,
                                                hal_tcu_quadrature_value_t *value_out)
{
    return hal_tcu_quadrature_value_get_common(htcu,
                                               group,
                                               hal_tcu_quadrature_z_channel(group),
                                               value_out);
}

error_code_t hal_tcu_adc_trigger_start(hal_tcu_handle_t *htcu)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_tcu_handle_is_valid(htcu), IM_ERR_INVALID_PARAM);

    if (!hal_tcu_adc_trigger_is_configured(htcu)) {
        hal_tcu_error_set(htcu, HAL_TCU_ERROR_NOT_READY);
        return IM_ERR_NOT_READY;
    }

    return hal_tcu_channel_start_common(htcu, HAL_TCU_ADC_TRIGGER_CHANNEL, 0U);
}

error_code_t hal_tcu_adc_trigger_stop(hal_tcu_handle_t *htcu)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_tcu_handle_is_valid(htcu), IM_ERR_INVALID_PARAM);

    if (!hal_tcu_adc_trigger_is_configured(htcu)) {
        hal_tcu_error_set(htcu, HAL_TCU_ERROR_NOT_READY);
        return IM_ERR_NOT_READY;
    }

    return hal_tcu_channel_stop_common(htcu, HAL_TCU_ADC_TRIGGER_CHANNEL, 0U);
}

error_code_t hal_tcu_interrupt_enable(hal_tcu_handle_t *htcu, uint32_t interrupt_mask)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_tcu_handle_is_valid(htcu), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_tcu_interrupt_mask_is_valid(interrupt_mask),
                              IM_ERR_INVALID_PARAM);

    ll_tcu_interrupt_status_clear(htcu->instance, interrupt_mask);
    ll_tcu_interrupt_enable(htcu->instance, interrupt_mask);
    htcu->configured_interrupt_mask |= interrupt_mask;
    return IM_OK;
}

error_code_t hal_tcu_interrupt_disable(hal_tcu_handle_t *htcu, uint32_t interrupt_mask)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_tcu_handle_is_valid(htcu), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_tcu_interrupt_mask_is_valid(interrupt_mask),
                              IM_ERR_INVALID_PARAM);

    ll_tcu_interrupt_disable(htcu->instance, interrupt_mask);
    htcu->configured_interrupt_mask &= ~interrupt_mask;
    return IM_OK;
}

error_code_t hal_tcu_interrupt_status_get(const hal_tcu_handle_t *htcu,
                                          uint32_t *status_out)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_tcu_handle_is_valid(htcu), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(status_out != NULL, IM_ERR_INVALID_PARAM);

    *status_out = ll_tcu_interrupt_status_get(htcu->instance) & HAL_TCU_INTERRUPT_MASK_ALL;
    return IM_OK;
}

error_code_t hal_tcu_interrupt_status_clear(hal_tcu_handle_t *htcu,
                                            uint32_t interrupt_mask)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_tcu_handle_is_valid(htcu), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_tcu_interrupt_mask_is_valid(interrupt_mask),
                              IM_ERR_INVALID_PARAM);

    ll_tcu_interrupt_status_clear(htcu->instance, interrupt_mask);
    return IM_OK;
}

void hal_tcu_irq_handler(hal_tcu_handle_t *htcu)
{
    uint32_t pending;
    uint32_t full_pending;
    uint32_t capture_pending;
    uint32_t half_pending;

    IM_HAL_PARAM_CHECK_RETURN_VOID(hal_tcu_handle_is_valid(htcu));

    pending = ll_tcu_interrupt_pending_get(htcu->instance) & HAL_TCU_INTERRUPT_MASK_ALL;
    if (pending == 0U) {
        return;
    }

    ll_tcu_interrupt_status_clear(htcu->instance, pending);

    full_pending = pending & HAL_TCU_INTERRUPT_FULL_MASK_ALL;
    capture_pending = pending & HAL_TCU_INTERRUPT_CAPTURE_MASK_ALL;
    half_pending = pending & HAL_TCU_INTERRUPT_HALF_MASK_ALL;

    if (full_pending != 0U) {
        htcu->full_callback(htcu, full_pending);
    }
    if (half_pending != 0U) {
        htcu->half_callback(htcu, half_pending);
    }
    if (capture_pending != 0U) {
        htcu->capture_callback(htcu, capture_pending);
    }
}

error_code_t hal_tcu_callback_register(hal_tcu_handle_t *htcu,
                                       hal_tcu_callback_id_t callback_id,
                                       hal_tcu_callback_t callback)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_tcu_handle_is_valid(htcu), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(callback_id <= HAL_TCU_CALLBACK_CAPTURE,
                              IM_ERR_INVALID_PARAM);

    switch (callback_id) {
    case HAL_TCU_CALLBACK_FULL:
        htcu->full_callback = (callback != NULL) ?
                              callback : hal_tcu_default_callback;
        break;
    case HAL_TCU_CALLBACK_HALF:
        htcu->half_callback = (callback != NULL) ?
                              callback : hal_tcu_default_callback;
        break;
    case HAL_TCU_CALLBACK_CAPTURE:
        htcu->capture_callback = (callback != NULL) ?
                                 callback : hal_tcu_default_callback;
        break;
    default:
        return IM_ERR_INVALID_PARAM;
    }

    return IM_OK;
}

error_code_t hal_tcu_regs_dump(const hal_tcu_handle_t *htcu)
{
#if (CONFIG_SDK_ENABLE_DEBUG_HELPERS) && (CONFIG_TCU_ENABLE_DEBUG_HELPERS)
    const char *name;
    tcu_regs_t *tcux;
    uint32_t i;

    IM_HAL_PARAM_CHECK_RETURN(hal_tcu_handle_is_valid(htcu), IM_ERR_INVALID_PARAM);

    tcux = htcu->instance;
    name = (tcux == TCU) ? "TCU" : "TCU?";

    IM_LOGI("%s register dump begin", name);
    IM_LOGI("%s addr:   0x%08x", name, (unsigned int)(uintptr_t)tcux);
    hal_tcu_dump_reg(name, 0x010U, "CNT_STATUS", tcux->cnt_status);
    hal_tcu_dump_reg(name, 0x01CU, "CLOCK_STATUS", tcux->clock_status);
    hal_tcu_dump_reg(name, 0x020U, "IR", tcux->ir);
    hal_tcu_dump_reg(name, 0x030U, "IE", tcux->ie);

    for (i = 0U; i < HAL_TCU_CHANNEL_COUNT; i++) {
        hal_tcu_dump_indexed_reg(name, 0x040U + (i * 0x10U), "FULL", i, tcux->channel[i].full);
        hal_tcu_dump_indexed_reg(name, 0x044U + (i * 0x10U), "HALF", i, tcux->channel[i].half);
        hal_tcu_dump_indexed_reg(name, 0x048U + (i * 0x10U), "COUNT", i, tcux->channel[i].count);
        hal_tcu_dump_indexed_reg(name,
                                 0x04CU + (i * 0x10U),
                                 "CONTROL",
                                 i,
                                 tcux->channel[i].control);
    }
    for (i = 0U; i < HAL_TCU_CHANNEL_COUNT; i++) {
        hal_tcu_dump_indexed_reg(name, 0x0C0U + (i * 4U), "CAPTURE", i, tcux->capture[i]);
    }
    for (i = 0U; i < HAL_TCU_CHANNEL_COUNT; i++) {
        hal_tcu_dump_indexed_reg(name, 0x0E0U + (i * 4U), "CAP_VALUE", i, tcux->cap_value[i]);
    }
    for (i = 0U; i < HAL_TCU_CHANNEL_COUNT; i++) {
        hal_tcu_dump_indexed_reg(name, 0x120U + (i * 4U), "PRESCALER", i, tcux->prescaler[i]);
    }

    hal_tcu_dump_reg(name, 0x140U, "CAP_LEVEL", tcux->hall_state);

    for (i = 0U; i < HAL_TCU_CHANNEL_COUNT; i++) {
        hal_tcu_dump_indexed_reg(name, 0x1A0U + (i * 4U), "FILTER", i, tcux->filter_value[i]);
    }

    hal_tcu_dump_reg(name, 0x260U, "SOFT_RST", tcux->soft_rst);
    hal_tcu_dump_reg(name, 0x270U, "SOFT_RST_ST", tcux->soft_rst_st);
    IM_LOGI("%s register dump end", name);
    return IM_OK;
#else
    (void)htcu;
    return IM_ERR_UNSUPPORTED;
#endif
}

error_code_t hal_tcu_state_get(const hal_tcu_handle_t *htcu,
                               hal_tcu_state_t *state_out)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_tcu_handle_is_valid(htcu), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(state_out != NULL, IM_ERR_INVALID_PARAM);

    if ((htcu->state != HAL_TCU_STATE_RESET) &&
        (htcu->active_channel_mask != 0U)) {
        *state_out = HAL_TCU_STATE_BUSY;
    } else {
        *state_out = htcu->state;
    }

    return IM_OK;
}

uint32_t hal_tcu_active_channel_mask_get(const hal_tcu_handle_t *htcu)
{
    if (!hal_tcu_handle_is_valid(htcu)) {
        return 0U;
    }

    return htcu->active_channel_mask & HAL_TCU_CHANNEL_MASK_ALL;
}

uint32_t hal_tcu_error_get(const hal_tcu_handle_t *htcu)
{
    if (!hal_tcu_handle_is_valid(htcu)) {
        return HAL_TCU_ERROR_INVALID_PARAM;
    }

    return htcu->error_code;
}
