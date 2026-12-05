#include "hal_pwm.h"

#include "im_check.h"
#include "im_log.h"

static bool hal_pwm_instance_is_valid(const pwm_regs_t *instance)
{
    return IS_PWM_ALL_INSTANCE(instance);
}

static bool hal_pwm_group_is_valid(const uint32_t group)
{
    return (group != HAL_PWM_GROUP_NONE) &&
           ((group & ~HAL_PWM_GROUP_ALL) == 0U) &&
           ((group & (group - 1U)) == 0U);
}

static uint8_t hal_pwm_group_index(const uint32_t group)
{
    uint32_t group_value = group;
    uint8_t group_index = 0U;

    while ((group_value > 1U) && ((group_value & 1U) == 0U)) {
        group_value >>= 1U;
        group_index++;
    }

    return group_index;
}

static bool hal_pwm_groups_are_valid(const uint32_t groups)
{
    return (groups & ~HAL_PWM_GROUP_ALL) == 0U;
}

static bool hal_pwm_irq_type_is_valid(const hal_pwm_irq_type_t type)
{
    return (type == HAL_PWM_IRQ_TYPE_EVENT) ||
           (type == HAL_PWM_IRQ_TYPE_GLOBAL) ||
           (type == HAL_PWM_IRQ_TYPE_FAIL_IO) ||
           (type == HAL_PWM_IRQ_TYPE_FAIL_ADC);
}

static bool hal_pwm_init_config_is_valid(const hal_pwm_init_config_t *config)
{
    if (config == NULL) {
        return false;
    }

    return (config->clk_div <= HAL_PWM_CLK_DIV_128) &&
           (config->mode <= HAL_PWM_MODE_CENTER_ALIGNED) &&
           (config->init_level <= HAL_PWM_PH_NH) &&
           (config->idle_level <= HAL_PWM_PH_NH);
}

static bool hal_pwm_fail_config_is_valid(const hal_pwm_fail_config_t *config)
{
    if (config == NULL) {
        return false;
    }

    return (config->mode <= HAL_PWM_FAIL_ENABLE_BOTH) &&
           (config->source <= (HAL_PWM_FAIL_SOURCE_IO1 | HAL_PWM_FAIL_SOURCE_ADC1)) &&
           (config->valid_level <= HAL_PWM_LEVEL_HIGH) &&
           (config->default_output <= HAL_PWM_PH_NH);
}

static bool hal_pwm_adc_debug_config_is_valid(const hal_pwm_adc_debug_config_t *config)
{
    if (config == NULL) {
        return false;
    }

    return (config->adc_trigger <= HAL_PWM_ADC1_TRIGGER1) &&
           (config->debug_io <= HAL_PWM_ADC_DEBUG_IO_3);
}

static uint32_t hal_pwm_get_valid_fail_pending_bits(const pwm_regs_t *instance)
{
    return ll_pwm_get_fail_status_bits(instance) &
           ~ll_pwm_get_fail_interrupt_mask_bits(instance) &
           PWM_FST_MASK_ALL;
}

static uint32_t hal_pwm_get_valid_adc_trigger_pending_groups(const pwm_regs_t *instance)
{
    return ll_pwm_get_adc_trigger_interrupt_status_bits(instance) &
           ~ll_pwm_get_adc_trigger_interrupt_mask_bits(instance) &
           PWM_ADC_TRIG_ST_MASK_ALL;
}

static uint32_t hal_pwm_get_valid_global_pending_groups(const pwm_regs_t *instance)
{
    return ll_pwm_get_global_interrupt_status_bits(instance) &
           ~ll_pwm_get_global_interrupt_mask_bits(instance) &
           PWM_GLOBAL_INT_MASK_ALL;
}

static uint32_t hal_pwm_get_valid_update_pending_groups(const pwm_regs_t *instance)
{
    return ll_pwm_get_update_interrupt_status_bits(instance) &
           ~ll_pwm_get_update_interrupt_mask_bits(instance) &
           PWM_UPDATE_INT_MASK_ALL;
}

static uint16_t hal_pwm_default_dead_time(const hal_pwm_wave_mode_t mode,
                                          const uint16_t dead_time)
{
    if ((mode == HAL_PWM_MODE_CENTER_ALIGNED) && (dead_time == 0U)) {
        return HAL_PWM_CENTER_ALIGNED_DEAD_TIME;
    }

    return dead_time;
}

error_code_t hal_pwm_init(hal_pwm_handle_t *hpwm, pwm_regs_t *instance)
{
    hal_pwm_handle_t default_handle = {0};

    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(instance));

    *hpwm = default_handle;
    hpwm->instance = instance;
    hpwm->state = HAL_PWM_STATE_READY;

    return IM_OK;
}

error_code_t hal_pwm_state_get(const hal_pwm_handle_t *hpwm,
                               hal_pwm_state_t *state_out)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_PARAM_CHECK(state_out != NULL);

    *state_out = hpwm->state;

    return IM_OK;
}

error_code_t hal_pwm_group_init(hal_pwm_handle_t *hpwm,
                                const hal_pwm_group_t group,
                                const hal_pwm_init_config_t *config)
{
    uint8_t group_index;
    uint16_t p_dead_time;
    uint16_t n_dead_time;

    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_group_is_valid(group));
    IM_HAL_PARAM_CHECK(hal_pwm_init_config_is_valid(config));

    group_index = hal_pwm_group_index(group);
    if (ll_pwm_is_counter_working(hpwm->instance, group_index)) {
        return IM_ERR_BUSY;
    }

    p_dead_time = hal_pwm_default_dead_time(config->mode, config->param.p_dead_time);
    n_dead_time = hal_pwm_default_dead_time(config->mode, config->param.n_dead_time);

    ll_pwm_set_clk_div(hpwm->instance, group_index, config->clk_div);
    ll_pwm_set_init_level(hpwm->instance, group_index, config->init_level);
    ll_pwm_set_idle_level(hpwm->instance, group_index, config->idle_level);
    ll_pwm_set_period_count(hpwm->instance, group_index, config->param.period_count);
    ll_pwm_set_pn_threshold(hpwm->instance,
                            group_index,
                            config->param.p_threshold,
                            config->param.n_threshold);
    ll_pwm_set_pn_dead_time(hpwm->instance, group_index, p_dead_time, n_dead_time);
    ll_pwm_set_wave_mode(hpwm->instance, group_index, config->mode);

    return IM_OK;
}

error_code_t hal_pwm_param_config(hal_pwm_handle_t *hpwm,
                                  const hal_pwm_group_t group,
                                  const hal_pwm_param_config_t *config)
{
    uint8_t group_index;
    hal_pwm_wave_mode_t mode;
    uint16_t p_dead_time;
    uint16_t n_dead_time;

    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_group_is_valid(group));
    IM_HAL_PARAM_CHECK(config != NULL);

    group_index = hal_pwm_group_index(group);
    mode = ll_pwm_get_wave_mode(hpwm->instance, group_index);
    p_dead_time = hal_pwm_default_dead_time(mode, config->p_dead_time);
    n_dead_time = hal_pwm_default_dead_time(mode, config->n_dead_time);

    ll_pwm_set_period_count(hpwm->instance, group_index, config->period_count);
    ll_pwm_set_pn_threshold(hpwm->instance, group_index, config->p_threshold, config->n_threshold);
    ll_pwm_set_pn_dead_time(hpwm->instance, group_index, p_dead_time, n_dead_time);

    return IM_OK;
}

error_code_t hal_pwm_enable(hal_pwm_handle_t *hpwm, const uint32_t groups)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_groups_are_valid(groups));

    IM_HAL_PARAM_CHECK(groups != HAL_PWM_GROUP_NONE);

    ll_pwm_clk_enable(hpwm->instance, groups);
    ll_pwm_clk_update(hpwm->instance);

    return IM_OK;
}

error_code_t hal_pwm_disable(hal_pwm_handle_t *hpwm, const uint32_t groups)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_groups_are_valid(groups));

    IM_HAL_PARAM_CHECK(groups != HAL_PWM_GROUP_NONE);

    ll_pwm_clk_disable(hpwm->instance, groups);
    ll_pwm_clk_update(hpwm->instance);

    return IM_OK;
}

error_code_t hal_pwm_set_clk_div(hal_pwm_handle_t *hpwm,
                                 const hal_pwm_group_t group,
                                 const hal_pwm_clk_div_t div)
{
    uint8_t group_index;

    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_group_is_valid(group));
    IM_HAL_PARAM_CHECK(div <= HAL_PWM_CLK_DIV_128);

    group_index = hal_pwm_group_index(group);
    if (ll_pwm_is_counter_working(hpwm->instance, group_index)) {
        return IM_ERR_BUSY;
    }

    ll_pwm_set_clk_div(hpwm->instance, group_index, div);

    return IM_OK;
}

error_code_t hal_pwm_get_clk_div(const hal_pwm_handle_t *hpwm,
                                 const hal_pwm_group_t group,
                                 hal_pwm_clk_div_t *div_out)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_group_is_valid(group));
    IM_HAL_PARAM_CHECK(div_out != NULL);

    *div_out = ll_pwm_get_clk_div(hpwm->instance, hal_pwm_group_index(group));

    return IM_OK;
}

error_code_t hal_pwm_write_clk_enable_bits(hal_pwm_handle_t *hpwm, const uint32_t groups)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_groups_are_valid(groups));

    ll_pwm_write_clk_enable_bits(hpwm->instance, groups);

    return IM_OK;
}

error_code_t hal_pwm_is_clk_enabled(const hal_pwm_handle_t *hpwm,
                                    const hal_pwm_group_t group,
                                    bool *enabled_out)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_group_is_valid(group));
    IM_HAL_PARAM_CHECK(enabled_out != NULL);

    *enabled_out = ll_pwm_is_clk_enabled(hpwm->instance, hal_pwm_group_index(group));

    return IM_OK;
}

error_code_t hal_pwm_clk_update(hal_pwm_handle_t *hpwm)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);

    ll_pwm_clk_update(hpwm->instance);

    return IM_OK;
}

error_code_t hal_pwm_write_counter_enable_bits(hal_pwm_handle_t *hpwm, const uint32_t groups)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_groups_are_valid(groups));

    ll_pwm_write_counter_enable_bits(hpwm->instance, groups);

    return IM_OK;
}

error_code_t hal_pwm_resume_counter(hal_pwm_handle_t *hpwm, const uint32_t groups)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_groups_are_valid(groups));
    IM_HAL_PARAM_CHECK(groups != HAL_PWM_GROUP_NONE);

    ll_pwm_counter_enable(hpwm->instance, groups);

    return IM_OK;
}

error_code_t hal_pwm_pause_counter(hal_pwm_handle_t *hpwm, const uint32_t groups)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_groups_are_valid(groups));
    IM_HAL_PARAM_CHECK(groups != HAL_PWM_GROUP_NONE);

    ll_pwm_counter_disable(hpwm->instance, groups);

    return IM_OK;
}

error_code_t hal_pwm_is_counter_enabled(const hal_pwm_handle_t *hpwm,
                                        const hal_pwm_group_t group,
                                        bool *enabled_out)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_group_is_valid(group));
    IM_HAL_PARAM_CHECK(enabled_out != NULL);

    *enabled_out = ll_pwm_is_counter_enabled(hpwm->instance, hal_pwm_group_index(group));

    return IM_OK;
}

error_code_t hal_pwm_write_event_enable_bits(hal_pwm_handle_t *hpwm, const uint32_t groups)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_groups_are_valid(groups));

    ll_pwm_write_event_enable_bits(hpwm->instance, groups);

    return IM_OK;
}

error_code_t hal_pwm_event_enable(hal_pwm_handle_t *hpwm, const uint32_t groups)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_groups_are_valid(groups));
    IM_HAL_PARAM_CHECK(groups != HAL_PWM_GROUP_NONE);

    ll_pwm_event_enable(hpwm->instance, groups);

    return IM_OK;
}

error_code_t hal_pwm_event_disable(hal_pwm_handle_t *hpwm, const uint32_t groups)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_groups_are_valid(groups));
    IM_HAL_PARAM_CHECK(groups != HAL_PWM_GROUP_NONE);

    ll_pwm_event_disable(hpwm->instance, groups);

    return IM_OK;
}

error_code_t hal_pwm_is_event_enabled(const hal_pwm_handle_t *hpwm,
                                      const hal_pwm_group_t group,
                                      bool *enabled_out)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_group_is_valid(group));
    IM_HAL_PARAM_CHECK(enabled_out != NULL);

    *enabled_out = ll_pwm_is_event_enabled(hpwm->instance, hal_pwm_group_index(group));

    return IM_OK;
}

error_code_t hal_pwm_compare_param_update(hal_pwm_handle_t *hpwm, const uint32_t groups)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_groups_are_valid(groups));
    IM_HAL_PARAM_CHECK(groups != HAL_PWM_GROUP_NONE);

    ll_pwm_compare_param_update(hpwm->instance, groups);

    return IM_OK;
}

error_code_t hal_pwm_event_param_update(hal_pwm_handle_t *hpwm, const uint32_t groups)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_groups_are_valid(groups));
    IM_HAL_PARAM_CHECK(groups != HAL_PWM_GROUP_NONE);

    ll_pwm_event_param_update(hpwm->instance, groups);

    return IM_OK;
}

error_code_t hal_pwm_set_wave_mode(hal_pwm_handle_t *hpwm,
                                   const hal_pwm_group_t group,
                                   const hal_pwm_wave_mode_t mode)
{
    uint8_t group_index;

    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_group_is_valid(group));
    IM_HAL_PARAM_CHECK(mode <= HAL_PWM_MODE_CENTER_ALIGNED);

    group_index = hal_pwm_group_index(group);
    if (ll_pwm_is_counter_working(hpwm->instance, group_index)) {
        return IM_ERR_BUSY;
    }

    ll_pwm_set_wave_mode(hpwm->instance, group_index, mode);

    return IM_OK;
}

error_code_t hal_pwm_get_wave_mode(const hal_pwm_handle_t *hpwm,
                                   const hal_pwm_group_t group,
                                   hal_pwm_wave_mode_t *mode_out)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_group_is_valid(group));
    IM_HAL_PARAM_CHECK(mode_out != NULL);

    *mode_out = ll_pwm_get_wave_mode(hpwm->instance, hal_pwm_group_index(group));

    return IM_OK;
}

error_code_t hal_pwm_set_init_level(hal_pwm_handle_t *hpwm,
                                    const hal_pwm_group_t group,
                                    const hal_pwm_pn_level_t level)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_group_is_valid(group));
    IM_HAL_PARAM_CHECK(level <= HAL_PWM_PH_NH);

    ll_pwm_set_init_level(hpwm->instance, hal_pwm_group_index(group), level);

    return IM_OK;
}

error_code_t hal_pwm_get_init_level(const hal_pwm_handle_t *hpwm,
                                    const hal_pwm_group_t group,
                                    hal_pwm_pn_level_t *level_out)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_group_is_valid(group));
    IM_HAL_PARAM_CHECK(level_out != NULL);

    *level_out = ll_pwm_get_init_level(hpwm->instance, hal_pwm_group_index(group));

    return IM_OK;
}

error_code_t hal_pwm_set_idle_level(hal_pwm_handle_t *hpwm,
                                    const hal_pwm_group_t group,
                                    const hal_pwm_pn_level_t level)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_group_is_valid(group));
    IM_HAL_PARAM_CHECK(level <= HAL_PWM_PH_NH);

    ll_pwm_set_idle_level(hpwm->instance, hal_pwm_group_index(group), level);

    return IM_OK;
}

error_code_t hal_pwm_get_idle_level(const hal_pwm_handle_t *hpwm,
                                    const hal_pwm_group_t group,
                                    hal_pwm_pn_level_t *level_out)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_group_is_valid(group));
    IM_HAL_PARAM_CHECK(level_out != NULL);

    *level_out = ll_pwm_get_idle_level(hpwm->instance, hal_pwm_group_index(group));

    return IM_OK;
}

error_code_t hal_pwm_set_p_init_level(hal_pwm_handle_t *hpwm,
                                      const hal_pwm_group_t group,
                                      const hal_pwm_level_t level)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_group_is_valid(group));
    IM_HAL_PARAM_CHECK(level <= HAL_PWM_LEVEL_HIGH);

    ll_pwm_set_p_init_level(hpwm->instance, hal_pwm_group_index(group), level);

    return IM_OK;
}

error_code_t hal_pwm_get_p_init_level(const hal_pwm_handle_t *hpwm,
                                      const hal_pwm_group_t group,
                                      hal_pwm_level_t *level_out)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_group_is_valid(group));
    IM_HAL_PARAM_CHECK(level_out != NULL);

    *level_out = ll_pwm_get_p_init_level(hpwm->instance, hal_pwm_group_index(group));

    return IM_OK;
}

error_code_t hal_pwm_set_n_init_level(hal_pwm_handle_t *hpwm,
                                      const hal_pwm_group_t group,
                                      const hal_pwm_level_t level)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_group_is_valid(group));
    IM_HAL_PARAM_CHECK(level <= HAL_PWM_LEVEL_HIGH);

    ll_pwm_set_n_init_level(hpwm->instance, hal_pwm_group_index(group), level);

    return IM_OK;
}

error_code_t hal_pwm_get_n_init_level(const hal_pwm_handle_t *hpwm,
                                      const hal_pwm_group_t group,
                                      hal_pwm_level_t *level_out)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_group_is_valid(group));
    IM_HAL_PARAM_CHECK(level_out != NULL);

    *level_out = ll_pwm_get_n_init_level(hpwm->instance, hal_pwm_group_index(group));

    return IM_OK;
}

error_code_t hal_pwm_set_p_idle_level(hal_pwm_handle_t *hpwm,
                                      const hal_pwm_group_t group,
                                      const hal_pwm_level_t level)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_group_is_valid(group));
    IM_HAL_PARAM_CHECK(level <= HAL_PWM_LEVEL_HIGH);

    ll_pwm_set_p_idle_level(hpwm->instance, hal_pwm_group_index(group), level);

    return IM_OK;
}

error_code_t hal_pwm_get_p_idle_level(const hal_pwm_handle_t *hpwm,
                                      const hal_pwm_group_t group,
                                      hal_pwm_level_t *level_out)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_group_is_valid(group));
    IM_HAL_PARAM_CHECK(level_out != NULL);

    *level_out = ll_pwm_get_p_idle_level(hpwm->instance, hal_pwm_group_index(group));

    return IM_OK;
}

error_code_t hal_pwm_set_n_idle_level(hal_pwm_handle_t *hpwm,
                                      const hal_pwm_group_t group,
                                      const hal_pwm_level_t level)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_group_is_valid(group));
    IM_HAL_PARAM_CHECK(level <= HAL_PWM_LEVEL_HIGH);

    ll_pwm_set_n_idle_level(hpwm->instance, hal_pwm_group_index(group), level);

    return IM_OK;
}

error_code_t hal_pwm_get_n_idle_level(const hal_pwm_handle_t *hpwm,
                                      const hal_pwm_group_t group,
                                      hal_pwm_level_t *level_out)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_group_is_valid(group));
    IM_HAL_PARAM_CHECK(level_out != NULL);

    *level_out = ll_pwm_get_n_idle_level(hpwm->instance, hal_pwm_group_index(group));

    return IM_OK;
}

error_code_t hal_pwm_set_p_oscr(hal_pwm_handle_t *hpwm,
                                const hal_pwm_group_t group,
                                const hal_pwm_output_control_t control)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_group_is_valid(group));
    IM_HAL_PARAM_CHECK(control <= HAL_PWM_OUTPUT_H);

    ll_pwm_set_p_oscr(hpwm->instance, hal_pwm_group_index(group), control);

    return IM_OK;
}

error_code_t hal_pwm_get_p_oscr(const hal_pwm_handle_t *hpwm,
                                const hal_pwm_group_t group,
                                hal_pwm_output_control_t *control_out)
{
    uint32_t oscr;

    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_group_is_valid(group));
    IM_HAL_PARAM_CHECK(control_out != NULL);

    oscr = ll_pwm_get_p_oscr(hpwm->instance, hal_pwm_group_index(group));
    if (oscr == 3U) {
        oscr = HAL_PWM_OUTPUT_H;
    }
    *control_out = oscr;

    return IM_OK;
}

error_code_t hal_pwm_set_n_oscr(hal_pwm_handle_t *hpwm,
                                const hal_pwm_group_t group,
                                const hal_pwm_output_control_t control)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_group_is_valid(group));
    IM_HAL_PARAM_CHECK(control <= HAL_PWM_OUTPUT_H);

    ll_pwm_set_n_oscr(hpwm->instance, hal_pwm_group_index(group), control);

    return IM_OK;
}

error_code_t hal_pwm_get_n_oscr(const hal_pwm_handle_t *hpwm,
                                const hal_pwm_group_t group,
                                hal_pwm_output_control_t *control_out)
{
    uint32_t oscr;

    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_group_is_valid(group));
    IM_HAL_PARAM_CHECK(control_out != NULL);

    oscr = ll_pwm_get_n_oscr(hpwm->instance, hal_pwm_group_index(group));
    if (oscr == 3U) {
        oscr = HAL_PWM_OUTPUT_H;
    }
    *control_out = oscr;

    return IM_OK;
}

error_code_t hal_pwm_set_period_count(hal_pwm_handle_t *hpwm,
                                      const hal_pwm_group_t group,
                                      const uint16_t count)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_group_is_valid(group));

    ll_pwm_set_period_count(hpwm->instance, hal_pwm_group_index(group), count);

    return IM_OK;
}

error_code_t hal_pwm_get_period_count(const hal_pwm_handle_t *hpwm,
                                      const hal_pwm_group_t group,
                                      uint32_t *count_out)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_group_is_valid(group));
    IM_HAL_PARAM_CHECK(count_out != NULL);

    *count_out = ll_pwm_get_period_count(hpwm->instance, hal_pwm_group_index(group));

    return IM_OK;
}

error_code_t hal_pwm_set_p_threshold(hal_pwm_handle_t *hpwm,
                                     const hal_pwm_group_t group,
                                     const uint16_t threshold)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_group_is_valid(group));

    ll_pwm_set_p_threshold(hpwm->instance, hal_pwm_group_index(group), threshold);

    return IM_OK;
}

error_code_t hal_pwm_set_n_threshold(hal_pwm_handle_t *hpwm,
                                     const hal_pwm_group_t group,
                                     const uint16_t threshold)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_group_is_valid(group));

    ll_pwm_set_n_threshold(hpwm->instance, hal_pwm_group_index(group), threshold);

    return IM_OK;
}

error_code_t hal_pwm_get_p_threshold(const hal_pwm_handle_t *hpwm,
                                     const hal_pwm_group_t group,
                                     uint32_t *threshold_out)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_group_is_valid(group));
    IM_HAL_PARAM_CHECK(threshold_out != NULL);

    *threshold_out = ll_pwm_get_p_threshold(hpwm->instance, hal_pwm_group_index(group));

    return IM_OK;
}

error_code_t hal_pwm_get_n_threshold(const hal_pwm_handle_t *hpwm,
                                     const hal_pwm_group_t group,
                                     uint32_t *threshold_out)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_group_is_valid(group));
    IM_HAL_PARAM_CHECK(threshold_out != NULL);

    *threshold_out = ll_pwm_get_n_threshold(hpwm->instance, hal_pwm_group_index(group));

    return IM_OK;
}

error_code_t hal_pwm_set_pn_threshold(hal_pwm_handle_t *hpwm,
                                      const hal_pwm_group_t group,
                                      const uint16_t p_threshold,
                                      const uint16_t n_threshold)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_group_is_valid(group));

    ll_pwm_set_pn_threshold(hpwm->instance, hal_pwm_group_index(group), p_threshold, n_threshold);

    return IM_OK;
}

error_code_t hal_pwm_get_pn_threshold(const hal_pwm_handle_t *hpwm,
                                      const hal_pwm_group_t group,
                                      uint32_t *p_threshold_out,
                                      uint32_t *n_threshold_out)
{
    uint8_t group_index;

    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_group_is_valid(group));
    IM_HAL_PARAM_CHECK(p_threshold_out != NULL);
    IM_HAL_PARAM_CHECK(n_threshold_out != NULL);

    group_index = hal_pwm_group_index(group);
    *p_threshold_out = ll_pwm_get_p_threshold(hpwm->instance, group_index);
    *n_threshold_out = ll_pwm_get_n_threshold(hpwm->instance, group_index);

    return IM_OK;
}

error_code_t hal_pwm_set_p_dead_time(hal_pwm_handle_t *hpwm,
                                     const hal_pwm_group_t group,
                                     const uint16_t dead_time)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_group_is_valid(group));
    IM_HAL_PARAM_CHECK(dead_time != 0U);

    ll_pwm_set_p_dead_time(hpwm->instance, hal_pwm_group_index(group), dead_time);

    return IM_OK;
}

error_code_t hal_pwm_set_n_dead_time(hal_pwm_handle_t *hpwm,
                                     const hal_pwm_group_t group,
                                     const uint16_t dead_time)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_group_is_valid(group));
    IM_HAL_PARAM_CHECK(dead_time != 0U);

    ll_pwm_set_n_dead_time(hpwm->instance, hal_pwm_group_index(group), dead_time);

    return IM_OK;
}

error_code_t hal_pwm_get_p_dead_time(const hal_pwm_handle_t *hpwm,
                                     const hal_pwm_group_t group,
                                     uint32_t *dead_time_out)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_group_is_valid(group));
    IM_HAL_PARAM_CHECK(dead_time_out != NULL);

    *dead_time_out = ll_pwm_get_p_dead_time(hpwm->instance, hal_pwm_group_index(group));

    return IM_OK;
}

error_code_t hal_pwm_get_n_dead_time(const hal_pwm_handle_t *hpwm,
                                     const hal_pwm_group_t group,
                                     uint32_t *dead_time_out)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_group_is_valid(group));
    IM_HAL_PARAM_CHECK(dead_time_out != NULL);

    *dead_time_out = ll_pwm_get_n_dead_time(hpwm->instance, hal_pwm_group_index(group));

    return IM_OK;
}

error_code_t hal_pwm_set_pn_dead_time(hal_pwm_handle_t *hpwm,
                                      const hal_pwm_group_t group,
                                      const uint16_t p_dead_time,
                                      const uint16_t n_dead_time)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_group_is_valid(group));
    IM_HAL_PARAM_CHECK(p_dead_time != 0U);
    IM_HAL_PARAM_CHECK(n_dead_time != 0U);

    ll_pwm_set_pn_dead_time(hpwm->instance, hal_pwm_group_index(group), p_dead_time, n_dead_time);

    return IM_OK;
}

error_code_t hal_pwm_get_pn_dead_time(const hal_pwm_handle_t *hpwm,
                                      const hal_pwm_group_t group,
                                      uint32_t *p_dead_time_out,
                                      uint32_t *n_dead_time_out)
{
    uint8_t group_index;

    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_group_is_valid(group));
    IM_HAL_PARAM_CHECK(p_dead_time_out != NULL);
    IM_HAL_PARAM_CHECK(n_dead_time_out != NULL);

    group_index = hal_pwm_group_index(group);
    *p_dead_time_out = ll_pwm_get_p_dead_time(hpwm->instance, group_index);
    *n_dead_time_out = ll_pwm_get_n_dead_time(hpwm->instance, group_index);

    return IM_OK;
}

error_code_t hal_pwm_get_adc_trigger_timing(const hal_pwm_handle_t *hpwm,
                                            const hal_pwm_group_t group,
                                            uint32_t *threshold0_out,
                                            uint32_t *threshold1_out)
{
    uint8_t group_index;

    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_group_is_valid(group));
    IM_HAL_PARAM_CHECK(threshold0_out != NULL);
    IM_HAL_PARAM_CHECK(threshold1_out != NULL);

    group_index = hal_pwm_group_index(group);
    *threshold0_out = ll_pwm_get_event_threshold0(hpwm->instance, group_index);
    *threshold1_out = ll_pwm_get_event_threshold1(hpwm->instance, group_index);

    return IM_OK;
}

error_code_t hal_pwm_adc_trigger_timing_config(hal_pwm_handle_t *hpwm,
                                               const hal_pwm_group_t group,
                                               const uint16_t threshold0,
                                               const uint16_t threshold1)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_group_is_valid(group));

    ll_pwm_set_event_threshold(hpwm->instance, hal_pwm_group_index(group), threshold0, threshold1);

    return IM_OK;
}

error_code_t hal_pwm_get_adc_trigger_path(const hal_pwm_handle_t *hpwm,
                                          const hal_pwm_adc_trigger_t adc_trigger,
                                          hal_pwm_group_t *group_out)
{
    uint32_t group_index;

    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(adc_trigger <= HAL_PWM_ADC1_TRIGGER1);
    IM_HAL_PARAM_CHECK(group_out != NULL);

    group_index = ll_pwm_get_adc_trigger_group(hpwm->instance, adc_trigger);
    IM_HAL_PARAM_CHECK(group_index < HAL_PWM_GROUP_COUNT);

    *group_out = 1UL << group_index;

    return IM_OK;
}

error_code_t hal_pwm_adc_trigger_path_config(hal_pwm_handle_t *hpwm,
                                             const hal_pwm_adc_trigger_t adc_trigger,
                                             const hal_pwm_group_t group)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(adc_trigger <= HAL_PWM_ADC1_TRIGGER1);
    IM_HAL_PARAM_CHECK(hal_pwm_group_is_valid(group));

    ll_pwm_set_adc_trigger_group(hpwm->instance, adc_trigger, hal_pwm_group_index(group));

    return IM_OK;
}

error_code_t hal_pwm_adc_debug_config(hal_pwm_handle_t *hpwm,
                                      const hal_pwm_adc_debug_config_t *config)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_adc_debug_config_is_valid(config));

    ll_pwm_set_adc_debug_io(hpwm->instance, config->adc_trigger, config->debug_io);

    return IM_OK;
}

error_code_t hal_pwm_set_adc_debug_io(hal_pwm_handle_t *hpwm,
                                      const hal_pwm_adc_trigger_t adc_trigger,
                                      const hal_pwm_adc_debug_io_t debug_io)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(adc_trigger <= HAL_PWM_ADC1_TRIGGER1);
    IM_HAL_PARAM_CHECK(debug_io <= HAL_PWM_ADC_DEBUG_IO_3);

    ll_pwm_set_adc_debug_io(hpwm->instance, adc_trigger, debug_io);

    return IM_OK;
}

error_code_t hal_pwm_get_adc_debug_io(const hal_pwm_handle_t *hpwm,
                                      const hal_pwm_adc_trigger_t adc_trigger,
                                      hal_pwm_adc_debug_io_t *debug_io_out)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(adc_trigger <= HAL_PWM_ADC1_TRIGGER1);
    IM_HAL_PARAM_CHECK(debug_io_out != NULL);

    *debug_io_out = ll_pwm_get_adc_debug_io(hpwm->instance, adc_trigger);

    return IM_OK;
}

error_code_t hal_pwm_set_adc_debug_hold_count(hal_pwm_handle_t *hpwm, const uint16_t hold_count)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);

    ll_pwm_set_adc_debug_hold_count(hpwm->instance, hold_count);

    return IM_OK;
}

error_code_t hal_pwm_get_adc_debug_hold_count(const hal_pwm_handle_t *hpwm,
                                              uint32_t *hold_count_out)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hold_count_out != NULL);

    *hold_count_out = ll_pwm_get_adc_debug_hold_count(hpwm->instance);

    return IM_OK;
}

error_code_t hal_pwm_is_counter_working(const hal_pwm_handle_t *hpwm,
                                        const hal_pwm_group_t group,
                                        bool *working_out)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_group_is_valid(group));
    IM_HAL_PARAM_CHECK(working_out != NULL);

    *working_out = ll_pwm_is_counter_working(hpwm->instance, hal_pwm_group_index(group));

    return IM_OK;
}

error_code_t hal_pwm_clear_adc_trigger_interrupt_status(hal_pwm_handle_t *hpwm,
                                                        const uint32_t groups)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_groups_are_valid(groups));
    IM_HAL_PARAM_CHECK(groups != HAL_PWM_GROUP_NONE);

    ll_pwm_clear_adc_trigger_interrupt_status(hpwm->instance, groups);

    return IM_OK;
}

error_code_t hal_pwm_is_adc_trigger_interrupt_pending(const hal_pwm_handle_t *hpwm,
                                                      const hal_pwm_group_t group,
                                                      bool *pending_out)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_group_is_valid(group));
    IM_HAL_PARAM_CHECK(pending_out != NULL);

    *pending_out = ll_pwm_is_adc_trigger_interrupt_pending(hpwm->instance,
                                                           hal_pwm_group_index(group));

    return IM_OK;
}

error_code_t hal_pwm_adc_trigger_interrupt_mask(hal_pwm_handle_t *hpwm, const uint32_t groups)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_groups_are_valid(groups));
    IM_HAL_PARAM_CHECK(groups != HAL_PWM_GROUP_NONE);

    ll_pwm_adc_trigger_interrupt_mask(hpwm->instance, groups);

    return IM_OK;
}

error_code_t hal_pwm_adc_trigger_interrupt_unmask(hal_pwm_handle_t *hpwm, const uint32_t groups)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_groups_are_valid(groups));
    IM_HAL_PARAM_CHECK(groups != HAL_PWM_GROUP_NONE);

    ll_pwm_adc_trigger_interrupt_unmask(hpwm->instance, groups);

    return IM_OK;
}

error_code_t hal_pwm_is_adc_trigger_interrupt_masked(const hal_pwm_handle_t *hpwm,
                                                     const hal_pwm_group_t group,
                                                     bool *masked_out)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_group_is_valid(group));
    IM_HAL_PARAM_CHECK(masked_out != NULL);

    *masked_out = ll_pwm_is_adc_trigger_interrupt_masked(hpwm->instance,
                                                         hal_pwm_group_index(group));

    return IM_OK;
}

error_code_t hal_pwm_write_global_bits(hal_pwm_handle_t *hpwm, const uint32_t groups)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_groups_are_valid(groups));

    ll_pwm_write_global_bits(hpwm->instance, groups);

    return IM_OK;
}

error_code_t hal_pwm_set_global(hal_pwm_handle_t *hpwm, const uint32_t groups)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_groups_are_valid(groups));
    IM_HAL_PARAM_CHECK(groups != HAL_PWM_GROUP_NONE);

    ll_pwm_set_global(hpwm->instance, groups);

    return IM_OK;
}

error_code_t hal_pwm_clear_global(hal_pwm_handle_t *hpwm, const uint32_t groups)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_groups_are_valid(groups));
    IM_HAL_PARAM_CHECK(groups != HAL_PWM_GROUP_NONE);

    ll_pwm_clear_global(hpwm->instance, groups);

    return IM_OK;
}

error_code_t hal_pwm_is_global_set(const hal_pwm_handle_t *hpwm,
                                   const hal_pwm_group_t group,
                                   bool *set_out)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_group_is_valid(group));
    IM_HAL_PARAM_CHECK(set_out != NULL);

    *set_out = ll_pwm_is_global_set(hpwm->instance, hal_pwm_group_index(group));

    return IM_OK;
}

error_code_t hal_pwm_clear_global_interrupt_status(hal_pwm_handle_t *hpwm, const uint32_t groups)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_groups_are_valid(groups));
    IM_HAL_PARAM_CHECK(groups != HAL_PWM_GROUP_NONE);

    ll_pwm_clear_global_interrupt_status(hpwm->instance, groups);

    return IM_OK;
}

error_code_t hal_pwm_is_global_interrupt_pending(const hal_pwm_handle_t *hpwm,
                                                 const hal_pwm_group_t group,
                                                 bool *pending_out)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_group_is_valid(group));
    IM_HAL_PARAM_CHECK(pending_out != NULL);

    *pending_out = ll_pwm_is_global_interrupt_pending(hpwm->instance, hal_pwm_group_index(group));

    return IM_OK;
}

error_code_t hal_pwm_global_interrupt_mask(hal_pwm_handle_t *hpwm, const uint32_t groups)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_groups_are_valid(groups));
    IM_HAL_PARAM_CHECK(groups != HAL_PWM_GROUP_NONE);

    ll_pwm_global_interrupt_mask(hpwm->instance, groups);

    return IM_OK;
}

error_code_t hal_pwm_global_interrupt_unmask(hal_pwm_handle_t *hpwm, const uint32_t groups)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_groups_are_valid(groups));
    IM_HAL_PARAM_CHECK(groups != HAL_PWM_GROUP_NONE);

    ll_pwm_global_interrupt_unmask(hpwm->instance, groups);

    return IM_OK;
}

error_code_t hal_pwm_is_global_interrupt_masked(const hal_pwm_handle_t *hpwm,
                                                const hal_pwm_group_t group,
                                                bool *masked_out)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_group_is_valid(group));
    IM_HAL_PARAM_CHECK(masked_out != NULL);

    *masked_out = ll_pwm_is_global_interrupt_masked(hpwm->instance, hal_pwm_group_index(group));

    return IM_OK;
}

error_code_t hal_pwm_fail_config(hal_pwm_handle_t *hpwm,
                                 const hal_pwm_group_t group,
                                 const hal_pwm_fail_config_t *config)
{
    uint8_t group_index;

    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_group_is_valid(group));
    IM_HAL_PARAM_CHECK(hal_pwm_fail_config_is_valid(config));

    group_index = hal_pwm_group_index(group);
    ll_pwm_set_fail_source(hpwm->instance, group_index, config->source);
    ll_pwm_set_fail_io_valid_level(hpwm->instance, group_index, config->valid_level);
    ll_pwm_set_fail_default_output(hpwm->instance, group_index, config->default_output);
    ll_pwm_set_fail_io_filter_div(hpwm->instance, group_index, config->filter_div);
    ll_pwm_set_fail_enable_mode(hpwm->instance, group_index, config->mode);

    return IM_OK;
}

error_code_t hal_pwm_set_fail_enable_mode(hal_pwm_handle_t *hpwm,
                                          const hal_pwm_group_t group,
                                          const hal_pwm_fail_enable_t mode)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_group_is_valid(group));
    IM_HAL_PARAM_CHECK(mode <= HAL_PWM_FAIL_ENABLE_BOTH);

    ll_pwm_set_fail_enable_mode(hpwm->instance, hal_pwm_group_index(group), mode);

    return IM_OK;
}

error_code_t hal_pwm_get_fail_enable_mode(const hal_pwm_handle_t *hpwm,
                                          const hal_pwm_group_t group,
                                          hal_pwm_fail_enable_t *mode_out)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_group_is_valid(group));
    IM_HAL_PARAM_CHECK(mode_out != NULL);

    *mode_out = ll_pwm_get_fail_enable_mode(hpwm->instance, hal_pwm_group_index(group));

    return IM_OK;
}

error_code_t hal_pwm_set_fail_source(hal_pwm_handle_t *hpwm,
                                     const hal_pwm_group_t group,
                                     const hal_pwm_fail_source_t source)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_group_is_valid(group));
    IM_HAL_PARAM_CHECK(source <= (HAL_PWM_FAIL_SOURCE_IO1 | HAL_PWM_FAIL_SOURCE_ADC1));

    ll_pwm_set_fail_source(hpwm->instance, hal_pwm_group_index(group), source);

    return IM_OK;
}

error_code_t hal_pwm_get_fail_source(const hal_pwm_handle_t *hpwm,
                                     const hal_pwm_group_t group,
                                     hal_pwm_fail_source_t *source_out)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_group_is_valid(group));
    IM_HAL_PARAM_CHECK(source_out != NULL);

    *source_out = ll_pwm_get_fail_source(hpwm->instance, hal_pwm_group_index(group));

    return IM_OK;
}

error_code_t hal_pwm_set_fail_io_valid_level(hal_pwm_handle_t *hpwm,
                                             const hal_pwm_group_t group,
                                             const hal_pwm_level_t valid_level)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_group_is_valid(group));
    IM_HAL_PARAM_CHECK(valid_level <= HAL_PWM_LEVEL_HIGH);

    ll_pwm_set_fail_io_valid_level(hpwm->instance, hal_pwm_group_index(group), valid_level);

    return IM_OK;
}

error_code_t hal_pwm_get_fail_io_valid_level(const hal_pwm_handle_t *hpwm,
                                             const hal_pwm_group_t group,
                                             hal_pwm_level_t *valid_level_out)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_group_is_valid(group));
    IM_HAL_PARAM_CHECK(valid_level_out != NULL);

    *valid_level_out = ll_pwm_get_fail_io_valid_level(hpwm->instance, hal_pwm_group_index(group));

    return IM_OK;
}

error_code_t hal_pwm_set_p_fail_default_output(hal_pwm_handle_t *hpwm,
                                               const hal_pwm_group_t group,
                                               const hal_pwm_level_t level)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_group_is_valid(group));
    IM_HAL_PARAM_CHECK(level <= HAL_PWM_LEVEL_HIGH);

    ll_pwm_set_p_fail_default_output(hpwm->instance, hal_pwm_group_index(group), level);

    return IM_OK;
}

error_code_t hal_pwm_set_n_fail_default_output(hal_pwm_handle_t *hpwm,
                                               const hal_pwm_group_t group,
                                               const hal_pwm_level_t level)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_group_is_valid(group));
    IM_HAL_PARAM_CHECK(level <= HAL_PWM_LEVEL_HIGH);

    ll_pwm_set_n_fail_default_output(hpwm->instance, hal_pwm_group_index(group), level);

    return IM_OK;
}

error_code_t hal_pwm_get_p_fail_default_output(const hal_pwm_handle_t *hpwm,
                                               const hal_pwm_group_t group,
                                               hal_pwm_level_t *level_out)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_group_is_valid(group));
    IM_HAL_PARAM_CHECK(level_out != NULL);

    *level_out = ll_pwm_get_p_fail_default_output(hpwm->instance, hal_pwm_group_index(group));

    return IM_OK;
}

error_code_t hal_pwm_get_n_fail_default_output(const hal_pwm_handle_t *hpwm,
                                               const hal_pwm_group_t group,
                                               hal_pwm_level_t *level_out)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_group_is_valid(group));
    IM_HAL_PARAM_CHECK(level_out != NULL);

    *level_out = ll_pwm_get_n_fail_default_output(hpwm->instance, hal_pwm_group_index(group));

    return IM_OK;
}

error_code_t hal_pwm_set_fail_default_output(hal_pwm_handle_t *hpwm,
                                             const hal_pwm_group_t group,
                                             const hal_pwm_pn_level_t level)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_group_is_valid(group));
    IM_HAL_PARAM_CHECK(level <= HAL_PWM_PH_NH);

    ll_pwm_set_fail_default_output(hpwm->instance, hal_pwm_group_index(group), level);

    return IM_OK;
}

error_code_t hal_pwm_get_fail_default_output(const hal_pwm_handle_t *hpwm,
                                             const hal_pwm_group_t group,
                                             hal_pwm_pn_level_t *level_out)
{
    uint8_t group_index;
    uint32_t p_level;
    uint32_t n_level;

    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_group_is_valid(group));
    IM_HAL_PARAM_CHECK(level_out != NULL);

    group_index = hal_pwm_group_index(group);
    p_level = ll_pwm_get_p_fail_default_output(hpwm->instance, group_index);
    n_level = ll_pwm_get_n_fail_default_output(hpwm->instance, group_index);
    *level_out = p_level | (n_level << 1U);

    return IM_OK;
}

error_code_t hal_pwm_set_fail_io_filter_div(hal_pwm_handle_t *hpwm,
                                            const hal_pwm_group_t group,
                                            const uint8_t div)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_group_is_valid(group));

    ll_pwm_set_fail_io_filter_div(hpwm->instance, hal_pwm_group_index(group), div);

    return IM_OK;
}

error_code_t hal_pwm_get_fail_io_filter_div(const hal_pwm_handle_t *hpwm,
                                            const hal_pwm_group_t group,
                                            uint32_t *div_out)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_group_is_valid(group));
    IM_HAL_PARAM_CHECK(div_out != NULL);

    *div_out = ll_pwm_get_fail_io_filter_div(hpwm->instance, hal_pwm_group_index(group));

    return IM_OK;
}

error_code_t hal_pwm_clear_fail_status_bits(hal_pwm_handle_t *hpwm, const uint16_t status_bits)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(status_bits != 0U);

    ll_pwm_clear_fail_status_bits(hpwm->instance, status_bits);

    return IM_OK;
}

error_code_t hal_pwm_clear_fail_status(hal_pwm_handle_t *hpwm,
                                       const hal_pwm_group_t group,
                                       const hal_pwm_fail_bits_t fail_bits)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_group_is_valid(group));
    IM_HAL_PARAM_CHECK(fail_bits != HAL_PWM_FAIL_BIT_NONE);
    IM_HAL_PARAM_CHECK(fail_bits <= HAL_PWM_FAIL_BIT_BOTH);

    ll_pwm_clear_fail_status(hpwm->instance, hal_pwm_group_index(group), fail_bits);

    return IM_OK;
}

error_code_t hal_pwm_get_fail_status(const hal_pwm_handle_t *hpwm,
                                     const hal_pwm_group_t group,
                                     hal_pwm_fail_bits_t *fail_bits_out)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_group_is_valid(group));
    IM_HAL_PARAM_CHECK(fail_bits_out != NULL);

    *fail_bits_out = ll_pwm_get_fail_status(hpwm->instance, hal_pwm_group_index(group));

    return IM_OK;
}

error_code_t hal_pwm_fail_interrupt_mask(hal_pwm_handle_t *hpwm,
                                         const hal_pwm_group_t group,
                                         const hal_pwm_fail_bits_t fail_bits)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_group_is_valid(group));
    IM_HAL_PARAM_CHECK(fail_bits != HAL_PWM_FAIL_BIT_NONE);
    IM_HAL_PARAM_CHECK(fail_bits <= HAL_PWM_FAIL_BIT_BOTH);

    ll_pwm_fail_interrupt_mask(hpwm->instance, hal_pwm_group_index(group), fail_bits);

    return IM_OK;
}

error_code_t hal_pwm_fail_interrupt_unmask(hal_pwm_handle_t *hpwm,
                                           const hal_pwm_group_t group,
                                           const hal_pwm_fail_bits_t fail_bits)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_group_is_valid(group));
    IM_HAL_PARAM_CHECK(fail_bits != HAL_PWM_FAIL_BIT_NONE);
    IM_HAL_PARAM_CHECK(fail_bits <= HAL_PWM_FAIL_BIT_BOTH);

    ll_pwm_fail_interrupt_unmask(hpwm->instance, hal_pwm_group_index(group), fail_bits);

    return IM_OK;
}

error_code_t hal_pwm_get_fail_interrupt_mask(const hal_pwm_handle_t *hpwm,
                                             const hal_pwm_group_t group,
                                             hal_pwm_fail_bits_t *fail_bits_out)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_group_is_valid(group));
    IM_HAL_PARAM_CHECK(fail_bits_out != NULL);

    *fail_bits_out = ll_pwm_get_fail_interrupt_mask(hpwm->instance, hal_pwm_group_index(group));

    return IM_OK;
}

error_code_t hal_pwm_get_counter(const hal_pwm_handle_t *hpwm,
                                 const hal_pwm_group_t group,
                                 uint32_t *counter_out)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_group_is_valid(group));
    IM_HAL_PARAM_CHECK(counter_out != NULL);

    *counter_out = ll_pwm_get_counter(hpwm->instance, hal_pwm_group_index(group));

    return IM_OK;
}

error_code_t hal_pwm_clear_update_interrupt_status(hal_pwm_handle_t *hpwm, const uint32_t groups)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_groups_are_valid(groups));
    IM_HAL_PARAM_CHECK(groups != HAL_PWM_GROUP_NONE);

    ll_pwm_clear_update_interrupt_status(hpwm->instance, groups);

    return IM_OK;
}

error_code_t hal_pwm_is_update_interrupt_pending(const hal_pwm_handle_t *hpwm,
                                                 const hal_pwm_group_t group,
                                                 bool *pending_out)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_group_is_valid(group));
    IM_HAL_PARAM_CHECK(pending_out != NULL);

    *pending_out = ll_pwm_is_update_interrupt_pending(hpwm->instance, hal_pwm_group_index(group));

    return IM_OK;
}

error_code_t hal_pwm_update_interrupt_mask(hal_pwm_handle_t *hpwm, const uint32_t groups)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_groups_are_valid(groups));
    IM_HAL_PARAM_CHECK(groups != HAL_PWM_GROUP_NONE);

    ll_pwm_update_interrupt_mask(hpwm->instance, groups);

    return IM_OK;
}

error_code_t hal_pwm_update_interrupt_unmask(hal_pwm_handle_t *hpwm, const uint32_t groups)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_groups_are_valid(groups));
    IM_HAL_PARAM_CHECK(groups != HAL_PWM_GROUP_NONE);

    ll_pwm_update_interrupt_unmask(hpwm->instance, groups);

    return IM_OK;
}

error_code_t hal_pwm_is_update_interrupt_masked(const hal_pwm_handle_t *hpwm,
                                                const hal_pwm_group_t group,
                                                bool *masked_out)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_group_is_valid(group));
    IM_HAL_PARAM_CHECK(masked_out != NULL);

    *masked_out = ll_pwm_is_update_interrupt_masked(hpwm->instance, hal_pwm_group_index(group));

    return IM_OK;
}

error_code_t hal_pwm_set_update_irq_count(hal_pwm_handle_t *hpwm,
                                          const hal_pwm_group_t group,
                                          const uint32_t count)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_group_is_valid(group));
    IM_HAL_PARAM_CHECK((count >= HAL_PWM_UPDATE_IRQ_COUNT_MIN) &&
                       (count <= HAL_PWM_UPDATE_IRQ_COUNT_MAX));

    ll_pwm_set_update_irq_count(hpwm->instance, hal_pwm_group_index(group), count - 1U);

    return IM_OK;
}

error_code_t hal_pwm_get_update_irq_count(const hal_pwm_handle_t *hpwm,
                                          const hal_pwm_group_t group,
                                          uint32_t *count_out)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_pwm_group_is_valid(group));
    IM_HAL_PARAM_CHECK(count_out != NULL);

    *count_out = ll_pwm_get_update_irq_count(hpwm->instance, hal_pwm_group_index(group)) + 1U;

    return IM_OK;
}

error_code_t hal_pwm_soft_reset(hal_pwm_handle_t *hpwm)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_STATE_CHECK_RETURN(hpwm->state == HAL_PWM_STATE_READY, IM_ERR_NOT_READY);

    ll_pwm_soft_reset(hpwm->instance);
    hpwm->state = HAL_PWM_STATE_RESET;

    return IM_OK;
}

error_code_t hal_pwm_get_soft_reset(const hal_pwm_handle_t *hpwm, uint32_t *reset_out)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_PARAM_CHECK(reset_out != NULL);

    *reset_out = ll_pwm_get_soft_reset(hpwm->instance);

    return IM_OK;
}

error_code_t hal_pwm_get_soft_reset_status(const hal_pwm_handle_t *hpwm, uint32_t *status_out)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_PARAM_CHECK(status_out != NULL);

    *status_out = ll_pwm_get_soft_reset_status(hpwm->instance);

    return IM_OK;
}

error_code_t hal_pwm_clear_soft_reset_status(hal_pwm_handle_t *hpwm)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));

    ll_pwm_clear_soft_reset_status(hpwm->instance);

    return IM_OK;
}

error_code_t hal_pwm_register_irq_callback(hal_pwm_handle_t *hpwm,
                                           const hal_pwm_irq_type_t type,
                                           hal_pwm_irq_callback_t callback)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));
    IM_HAL_PARAM_CHECK(hal_pwm_irq_type_is_valid(type));

    hpwm->irq_callbacks[type] = callback;

    return IM_OK;
}

error_code_t hal_pwm_register_update_irq_callback(hal_pwm_handle_t *hpwm,
                                                  hal_pwm_update_irq_callback_t callback)
{
    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));

    hpwm->update_irq_callback = callback;

    return IM_OK;
}

void hal_pwm_irq_handler(uint32_t irq_id, void *user_ctx)
{
    hal_pwm_handle_t *hpwm = (hal_pwm_handle_t *)user_ctx;
    uint32_t fail_pending_bits;
    uint32_t fail_io_pending_bits;
    uint32_t fail_adc_pending_bits;
    uint32_t adc_trigger_pending_groups;
    uint32_t global_pending_groups;

    (void)irq_id;

    IM_HAL_PARAM_CHECK_RETURN_VOID(hpwm != NULL);
    IM_HAL_PARAM_CHECK_RETURN_VOID(hal_pwm_instance_is_valid(hpwm->instance));

    if ((fail_pending_bits = hal_pwm_get_valid_fail_pending_bits(hpwm->instance)) != 0U) {
        ll_pwm_clear_fail_status_bits(hpwm->instance, fail_pending_bits);

        fail_io_pending_bits = fail_pending_bits & PWM_FST_IO_MASK_ALL;
        if ((fail_io_pending_bits != 0U) &&
            (hpwm->irq_callbacks[HAL_PWM_IRQ_TYPE_FAIL_IO] != NULL)) {
            hpwm->irq_callbacks[HAL_PWM_IRQ_TYPE_FAIL_IO](hpwm, fail_io_pending_bits);
        }

        fail_adc_pending_bits = fail_pending_bits & PWM_FST_ADC_MASK_ALL;
        if ((fail_adc_pending_bits != 0U) &&
            (hpwm->irq_callbacks[HAL_PWM_IRQ_TYPE_FAIL_ADC] != NULL)) {
            hpwm->irq_callbacks[HAL_PWM_IRQ_TYPE_FAIL_ADC](hpwm, fail_adc_pending_bits);
        }
    }

    if ((global_pending_groups =
             hal_pwm_get_valid_global_pending_groups(hpwm->instance)) != 0U) {
        /* GLOBAL_INT holds the active global state until software clears it. */
        if (hpwm->irq_callbacks[HAL_PWM_IRQ_TYPE_GLOBAL] != NULL) {
            hpwm->irq_callbacks[HAL_PWM_IRQ_TYPE_GLOBAL](hpwm, global_pending_groups);
        }
    }

    if ((adc_trigger_pending_groups =
             hal_pwm_get_valid_adc_trigger_pending_groups(hpwm->instance)) != 0U) {
        ll_pwm_clear_adc_trigger_interrupt_status(hpwm->instance,
                                                  adc_trigger_pending_groups);
        if (hpwm->irq_callbacks[HAL_PWM_IRQ_TYPE_EVENT] != NULL) {
            hpwm->irq_callbacks[HAL_PWM_IRQ_TYPE_EVENT](hpwm,
                                                        adc_trigger_pending_groups);
        }
    }
}

void hal_pwm_update_irq_handler(uint32_t irq_id, void *user_ctx)
{
    hal_pwm_handle_t *hpwm = (hal_pwm_handle_t *)user_ctx;
    uint32_t update_pending_groups;

    (void)irq_id;

    IM_HAL_PARAM_CHECK_RETURN_VOID(hpwm != NULL);
    IM_HAL_PARAM_CHECK_RETURN_VOID(hal_pwm_instance_is_valid(hpwm->instance));

    if ((update_pending_groups =
             hal_pwm_get_valid_update_pending_groups(hpwm->instance)) != 0U) {
        ll_pwm_clear_update_interrupt_status(hpwm->instance, update_pending_groups);
        if (hpwm->update_irq_callback != NULL) {
            hpwm->update_irq_callback(hpwm, update_pending_groups);
        }
    }
}

#if (CONFIG_SDK_ENABLE_DEBUG_HELPERS) && (CONFIG_PWM_ENABLE_DEBUG_HELPERS)
static void hal_pwm_dump_common_regs(const char *pwm_name, const pwm_regs_t *pwmx)
{
    IM_LOGI("%s common: addr=0x%08x soft_reset=%u soft_reset_status=%u",
            pwm_name,
            (unsigned int)(uintptr_t)pwmx,
            (unsigned int)ll_pwm_get_soft_reset(pwmx),
            (unsigned int)ll_pwm_get_soft_reset_status(pwmx));
}

static void hal_pwm_dump_group_regs(const char *pwm_name,
                                    const pwm_regs_t *pwmx,
                                    const uint8_t group_index)
{
    uint8_t p_output = group_index * 2U;
    uint8_t n_output = p_output + 1U;

    IM_LOGI("%s group%u wave config: clk_div=%u mode=%u period=0x%04x",
            pwm_name,
            (unsigned int)group_index,
            (unsigned int)ll_pwm_get_clk_div(pwmx, group_index),
            (unsigned int)ll_pwm_get_wave_mode(pwmx, group_index),
            (unsigned int)ll_pwm_get_period_count(pwmx, group_index));
    IM_LOGI("%s group%u status: clk_en=%u clk_busy=%u cnt_en=%u working=%u "
            "global_set=%u compare_busy=%u counter=0x%05x",
            pwm_name,
            (unsigned int)group_index,
            (unsigned int)ll_pwm_is_clk_enabled(pwmx, group_index),
            (unsigned int)ll_pwm_is_clk_update_busy(pwmx, group_index),
            (unsigned int)ll_pwm_is_counter_enabled(pwmx, group_index),
            (unsigned int)ll_pwm_is_counter_working(pwmx, group_index),
            (unsigned int)ll_pwm_is_global_set(pwmx, group_index),
            (unsigned int)ll_pwm_is_compare_update_busy(pwmx, group_index),
            (unsigned int)ll_pwm_get_counter(pwmx, group_index));
    IM_LOGI("%s group%u adc event: enable=%u busy=%u threshold0=0x%04x threshold1=0x%04x",
            pwm_name,
            (unsigned int)group_index,
            (unsigned int)ll_pwm_is_event_enabled(pwmx, group_index),
            (unsigned int)ll_pwm_is_event_update_busy(pwmx, group_index),
            (unsigned int)ll_pwm_get_event_threshold0(pwmx, group_index),
            (unsigned int)ll_pwm_get_event_threshold1(pwmx, group_index));
    IM_LOGI("%s group%u fail config: mode=%u source=%u io_valid_level=%u io_filter=0x%02x",
            pwm_name,
            (unsigned int)group_index,
            (unsigned int)ll_pwm_get_fail_enable_mode(pwmx, group_index),
            (unsigned int)ll_pwm_get_fail_source(pwmx, group_index),
            (unsigned int)ll_pwm_get_fail_io_valid_level(pwmx, group_index),
            (unsigned int)ll_pwm_get_fail_io_filter_div(pwmx, group_index));
    IM_LOGI("%s group%u P output%u: init=%u idle=%u control=%u threshold=0x%04x "
            "dead_time=0x%04x fail_default=%u",
            pwm_name,
            (unsigned int)group_index,
            (unsigned int)p_output,
            (unsigned int)ll_pwm_get_p_init_level(pwmx, group_index),
            (unsigned int)ll_pwm_get_p_idle_level(pwmx, group_index),
            (unsigned int)ll_pwm_get_p_oscr(pwmx, group_index),
            (unsigned int)ll_pwm_get_p_threshold(pwmx, group_index),
            (unsigned int)ll_pwm_get_p_dead_time(pwmx, group_index),
            (unsigned int)ll_pwm_get_p_fail_default_output(pwmx, group_index));
    IM_LOGI("%s group%u N output%u: init=%u idle=%u control=%u threshold=0x%04x "
            "dead_time=0x%04x fail_default=%u",
            pwm_name,
            (unsigned int)group_index,
            (unsigned int)n_output,
            (unsigned int)ll_pwm_get_n_init_level(pwmx, group_index),
            (unsigned int)ll_pwm_get_n_idle_level(pwmx, group_index),
            (unsigned int)ll_pwm_get_n_oscr(pwmx, group_index),
            (unsigned int)ll_pwm_get_n_threshold(pwmx, group_index),
            (unsigned int)ll_pwm_get_n_dead_time(pwmx, group_index),
            (unsigned int)ll_pwm_get_n_fail_default_output(pwmx, group_index));
}

static void hal_pwm_dump_adc_debug_regs(const char *pwm_name, const pwm_regs_t *pwmx)
{
    uint8_t adc_trigger;
    uint32_t group_index;

    IM_LOGI("%s debug common: hold_count=0x%04x",
            pwm_name,
            (unsigned int)ll_pwm_get_adc_debug_hold_count(pwmx));
    for (adc_trigger = 0U; adc_trigger <= (uint8_t)HAL_PWM_ADC1_TRIGGER1; adc_trigger++) {
        group_index = ll_pwm_get_adc_trigger_group(pwmx, adc_trigger);
        IM_LOGI("%s debug route adc%u_trigger%u: source_group=%u debug_io=%u",
                pwm_name,
                (unsigned int)(adc_trigger / 2U),
                (unsigned int)(adc_trigger % 2U),
                (unsigned int)group_index,
                (unsigned int)ll_pwm_get_adc_debug_io(pwmx, adc_trigger));
    }
}

static void hal_pwm_irq_dump_group_regs(const char *pwm_name,
                                        const pwm_regs_t *pwmx,
                                        const uint8_t group_index)
{
    uint32_t fail_status = ll_pwm_get_fail_status(pwmx, group_index);
    uint32_t fail_mask = ll_pwm_get_fail_interrupt_mask(pwmx, group_index);
    uint32_t irq_count = ll_pwm_get_update_irq_count(pwmx, group_index);

    IM_LOGI("%s group%u event=fail_io: pending=%u masked=%u",
            pwm_name,
            (unsigned int)group_index,
            (unsigned int)((fail_status & HAL_PWM_FAIL_BIT_IO) != 0U),
            (unsigned int)((fail_mask & HAL_PWM_FAIL_BIT_IO) != 0U));
    IM_LOGI("%s group%u event=fail_adc: pending=%u masked=%u",
            pwm_name,
            (unsigned int)group_index,
            (unsigned int)((fail_status & HAL_PWM_FAIL_BIT_ADC) != 0U),
            (unsigned int)((fail_mask & HAL_PWM_FAIL_BIT_ADC) != 0U));
    IM_LOGI("%s group%u event=global: pending=%u masked=%u",
            pwm_name,
            (unsigned int)group_index,
            (unsigned int)ll_pwm_is_global_interrupt_pending(pwmx, group_index),
            (unsigned int)ll_pwm_is_global_interrupt_masked(pwmx, group_index));
    IM_LOGI("%s group%u event=adc_trigger: pending=%u masked=%u",
            pwm_name,
            (unsigned int)group_index,
            (unsigned int)ll_pwm_is_adc_trigger_interrupt_pending(pwmx, group_index),
            (unsigned int)ll_pwm_is_adc_trigger_interrupt_masked(pwmx, group_index));
    IM_LOGI("%s group%u event=update: pending=%u masked=%u irq_count=0x%05x periods=%u",
            pwm_name,
            (unsigned int)group_index,
            (unsigned int)ll_pwm_is_update_interrupt_pending(pwmx, group_index),
            (unsigned int)ll_pwm_is_update_interrupt_masked(pwmx, group_index),
            (unsigned int)irq_count,
            (unsigned int)(irq_count + 1U));
}
#endif

error_code_t hal_pwm_regs_dump(const hal_pwm_handle_t *hpwm)
{
#if (CONFIG_SDK_ENABLE_DEBUG_HELPERS) && (CONFIG_PWM_ENABLE_DEBUG_HELPERS)
    const char *name = "PWM";
    uint8_t group_index;

    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));

    IM_LOGI("%s register dump begin", name);
    hal_pwm_dump_common_regs(name, hpwm->instance);

    for (group_index = 0U; group_index < HAL_PWM_GROUP_COUNT; group_index++) {
        hal_pwm_dump_group_regs(name, hpwm->instance, group_index);
    }

    hal_pwm_dump_adc_debug_regs(name, hpwm->instance);
    IM_LOGI("%s register dump end", name);
    return IM_OK;
#else
    (void)hpwm;
    return IM_ERR_UNSUPPORTED;
#endif
}

error_code_t hal_pwm_irq_regs_dump(const hal_pwm_handle_t *hpwm)
{
#if (CONFIG_SDK_ENABLE_DEBUG_HELPERS) && (CONFIG_PWM_ENABLE_DEBUG_HELPERS)
    const char *name = "PWM_IRQ";
    uint8_t group_index;

    IM_HAL_PARAM_CHECK(hpwm != NULL);
    IM_HAL_PARAM_CHECK(hal_pwm_instance_is_valid(hpwm->instance));

    IM_LOGI("%s register dump begin", name);
    IM_LOGI("%s common: addr=0x%08x", name, (unsigned int)(uintptr_t)hpwm->instance);
    IM_LOGI("%s callback addresses: event=0x%08x global=0x%08x fail_io=0x%08x fail_adc=0x%08x update=0x%08x",
            name,
            (unsigned int)(uintptr_t)hpwm->irq_callbacks[HAL_PWM_IRQ_TYPE_EVENT],
            (unsigned int)(uintptr_t)hpwm->irq_callbacks[HAL_PWM_IRQ_TYPE_GLOBAL],
            (unsigned int)(uintptr_t)hpwm->irq_callbacks[HAL_PWM_IRQ_TYPE_FAIL_IO],
            (unsigned int)(uintptr_t)hpwm->irq_callbacks[HAL_PWM_IRQ_TYPE_FAIL_ADC],
            (unsigned int)(uintptr_t)hpwm->update_irq_callback);

    for (group_index = 0U; group_index < HAL_PWM_GROUP_COUNT; group_index++) {
        hal_pwm_irq_dump_group_regs(name, hpwm->instance, group_index);
    }

    IM_LOGI("%s register dump end", name);
    return IM_OK;
#else
    (void)hpwm;
    return IM_ERR_UNSUPPORTED;
#endif
}
