#include "im_pwm.h"

#include <stdbool.h>
#include <stdint.h>

#include "im_check.h"
#include "hal_cpm.h"
#include "hal_pwm.h"

#define IM_PWM_CLK_DIV_MAX       7U
#define IM_PWM_SOFT_RESET_TIMEOUT_COUNT  10000U
#define IM_PWM_DUTY_TO_THRESHOLD(period_count, duty_percent) \
    ((period_count) * (duty_percent) * 2U / IM_PWM_DUTY_PERCENT_MAX)

static hal_pwm_handle_t s_hal_pwm;
static uint32_t s_source_clock_hz;
static bool s_pwm_clock_enabled;
static uint8_t s_configured_groups;
static uint8_t s_duty_percent[IM_PWM_CHANNEL_COUNT];

static error_code_t im_pwm_frequency_solve(uint32_t requested_hz,
                                   hal_pwm_clk_div_t *clk_div_out,
                                   uint16_t *period_count_out)
{
    uint8_t divider_exponent;

    for (divider_exponent = 0U; divider_exponent <= IM_PWM_CLK_DIV_MAX; divider_exponent++) {
        uint64_t divider = 1ULL << divider_exponent;
        uint64_t count = (s_source_clock_hz + (requested_hz * divider ) - 1U) /
                         (requested_hz * divider );

        if (count > IM_PWM_PERIOD_COUNT_MAX) {
            continue;
        }
        *clk_div_out = divider_exponent;
        *period_count_out = (count + 1U) >> 1U;
        return IM_OK;
    }

    *clk_div_out = IM_PWM_CLK_DIV_MAX;
    *period_count_out = IM_PWM_PERIOD_COUNT_MAX >> 1U;
    return IM_ERR_INVALID_PARAM;
}

static error_code_t im_pwm_clock_disable(void)
{
    error_code_t first_error;
    error_code_t ret;

    if (!s_pwm_clock_enabled) {
        return IM_OK;
    }

    /* Try both clocks so a CGU failure cannot leave the PWM gate enabled. */
    first_error = hal_cpm_clk_disable(HAL_CPM_ID_CLK_CGU_PWM);

    ret = hal_cpm_clk_disable(HAL_CPM_ID_GATE_PWM);
    if ((first_error == IM_OK) && (ret != IM_OK)) {
        first_error = ret;
    }

    if (first_error == IM_OK) {
        s_pwm_clock_enabled = false;
    }

    return first_error;
}

error_code_t im_pwm_init(void)
{
    uint8_t channel;
    error_code_t ret;
    if (s_hal_pwm.state == HAL_PWM_STATE_READY) {
        return IM_OK;
    }
    ret = hal_cpm_clk_enable(HAL_CPM_ID_GATE_PWM);
    if (ret != IM_OK) {
        return ret;
    }
    s_pwm_clock_enabled = true;

    ret = hal_cpm_clk_enable(HAL_CPM_ID_CLK_CGU_PWM);
    if (ret != IM_OK) {
        im_pwm_clock_disable();
        return ret;
    }
    ret = hal_cpm_clk_set_rate_hz(HAL_CPM_ID_CLK_CGU_PWM, IM_PWM_MODULE_CLOCK_HZ);
    if (ret != IM_OK) {
        im_pwm_clock_disable();
        return ret;
    }

    ret = hal_cpm_clk_get_rate_hz(HAL_CPM_ID_CLK_CGU_PWM, &s_source_clock_hz);
    if (ret != IM_OK) {
        im_pwm_clock_disable();
        return ret;
    }
    if (s_source_clock_hz == 0U) {
        im_pwm_clock_disable();
        return IM_ERR_NOT_READY;
    }
    ret = hal_pwm_init(&s_hal_pwm, PWM);
    if (ret != IM_OK) {
        im_pwm_clock_disable();
        return ret;
    }

    s_configured_groups = 0U;
    for (channel = 0U; channel < IM_PWM_CHANNEL_COUNT; channel++) {
        s_duty_percent[channel] = 0U;
    }
    return IM_OK;
}

error_code_t im_pwm_deinit(void)
{
    hal_pwm_handle_t default_handle = {0};
    uint32_t reset;
    uint32_t timeout;
    uint8_t channel;
    error_code_t ret;

    if (s_hal_pwm.state != HAL_PWM_STATE_READY) {
        ret = im_pwm_clock_disable();
        if (ret != IM_OK) {
            return ret;
        }
        s_source_clock_hz = 0U;
        return IM_OK;
    }

    if (s_configured_groups != 0U) {
        ret = hal_pwm_disable(&s_hal_pwm, s_configured_groups);
        if (ret != IM_OK) {
            return ret;
        }
    }

    ret = hal_pwm_soft_reset(&s_hal_pwm);
    if (ret != IM_OK) {
        return ret;
    }

    for (timeout = 0U; timeout < IM_PWM_SOFT_RESET_TIMEOUT_COUNT; timeout++) {
        ret = hal_pwm_get_soft_reset(&s_hal_pwm, &reset);
        if (ret != IM_OK) {
            return ret;
        }
        if (reset != 0U) {
            ret = hal_pwm_clear_soft_reset_status(&s_hal_pwm);
            if (ret != IM_OK) {
                return ret;
            }
            break;
        }
    }
    if (timeout == IM_PWM_SOFT_RESET_TIMEOUT_COUNT) {
        return IM_ERR_TIMEOUT;
    }

    ret = im_pwm_clock_disable();
    if (ret != IM_OK) {
        return ret;
    }

    s_hal_pwm = default_handle;
    s_source_clock_hz = 0U;
    s_configured_groups = 0U;
    for (channel = 0U; channel < IM_PWM_CHANNEL_COUNT; channel++) {
        s_duty_percent[channel] = 0U;
    }
    return IM_OK;
}

error_code_t im_pwm_state_get(im_pwm_state_t *state_out)
{
    IM_HAL_PARAM_CHECK(state_out != NULL);

    if (s_hal_pwm.state == HAL_PWM_STATE_READY) {
        *state_out = IM_PWM_STATE_READY;
    } else {
        *state_out = IM_PWM_STATE_RESET;
    }
    return IM_OK;
}

error_code_t im_pwm_channel_configure(im_pwm_channel_t channel,
                                      const im_pwm_channel_config_t *config)
{
    hal_pwm_clk_div_t clk_div;
    uint16_t period_count;
    uint32_t group;
    im_pwm_channel_t p_channel;
    im_pwm_channel_t n_channel;
    uint32_t p_threshold = 0U;
    uint32_t n_threshold = 0U;
    error_code_t ret;

    IM_HAL_PARAM_CHECK(channel < IM_PWM_CHANNEL_COUNT);
    IM_HAL_PARAM_CHECK(config != NULL);
    IM_HAL_PARAM_CHECK(config->frequency_hz != 0U);
    IM_HAL_PARAM_CHECK(config->duty_percent <= IM_PWM_DUTY_PERCENT_MAX);

    if (s_hal_pwm.state != HAL_PWM_STATE_READY) {
        return IM_ERR_NOT_READY;
    }

    group = 1UL << (channel / 2U);
    p_channel = (channel / 2U) * 2U;
    n_channel = p_channel + 1U;
    ret = im_pwm_frequency_solve(config->frequency_hz, &clk_div, &period_count);
    if(ret != IM_OK) {
        return ret;
    }

    if ((channel & 1U) == 0U) {
        p_threshold = IM_PWM_DUTY_TO_THRESHOLD(period_count, config->duty_percent);
        n_threshold = IM_PWM_DUTY_TO_THRESHOLD(period_count, s_duty_percent[n_channel]);
    } else {
        p_threshold = IM_PWM_DUTY_TO_THRESHOLD(period_count, s_duty_percent[p_channel]);
        n_threshold = IM_PWM_DUTY_TO_THRESHOLD(period_count, config->duty_percent);
    }

    hal_pwm_init_config_t hal_config = {
        .clk_div = clk_div,
        .mode = HAL_PWM_MODE_EDGE_ALIGNED,
        .init_level = HAL_PWM_PH_NH,
        .idle_level = HAL_PWM_PL_NL,
        .param = {
            .period_count = period_count,
            .p_threshold = p_threshold,
            .n_threshold = n_threshold,
            .p_dead_time = 0U,
            .n_dead_time = 0U,
        },
    };

    ret = hal_pwm_group_init(&s_hal_pwm, group, &hal_config);
    if (ret != IM_OK) {
        return ret;
    }
    ret = hal_pwm_compare_param_update(&s_hal_pwm, group);
    if (ret != IM_OK) {
        return ret;
    }

    s_duty_percent[channel] = config->duty_percent;
    s_configured_groups |= group;
    return IM_OK;
}

error_code_t im_pwm_channel_get_config(im_pwm_channel_t channel,
                                       im_pwm_channel_config_t *config_out)
{
    hal_pwm_clk_div_t clk_div;
    uint32_t period_count;
    uint32_t p_threshold;
    uint32_t n_threshold;
    uint32_t group;
    uint64_t divider;
    error_code_t ret;

    IM_HAL_PARAM_CHECK(channel < IM_PWM_CHANNEL_COUNT);
    IM_HAL_PARAM_CHECK(config_out != NULL);

    group = 1UL << (channel / 2U);
    if ((s_configured_groups & group) == 0U) {
        return IM_ERR_NOT_READY;
    }

    ret = hal_pwm_get_clk_div(&s_hal_pwm, group, &clk_div);
    if (ret != IM_OK) {
        return ret;
    }
    ret = hal_pwm_get_period_count(&s_hal_pwm, group, &period_count);
    if (ret != IM_OK) {
        return ret;
    }
    ret = hal_pwm_get_pn_threshold(&s_hal_pwm, group, &p_threshold, &n_threshold);
    if (ret != IM_OK) {
        return ret;
    }

    divider = 1ULL << clk_div;
    config_out->frequency_hz = s_source_clock_hz / (divider * period_count * 2U);
    if ((channel & 1U) == 0U) {
        config_out->duty_percent = p_threshold * IM_PWM_DUTY_PERCENT_MAX / (period_count * 2U);
    } else {
        config_out->duty_percent = n_threshold * IM_PWM_DUTY_PERCENT_MAX / (period_count * 2U);
    }

    return IM_OK;
}

error_code_t im_pwm_channel_frequency_update(im_pwm_channel_t channel,
                                             uint32_t frequency_hz)
{
    hal_pwm_clk_div_t clk_div;
    uint16_t period_count;
    im_pwm_channel_t p_channel;
    im_pwm_channel_t n_channel;
    uint32_t p_threshold;
    uint32_t n_threshold;
    uint32_t group;
    error_code_t ret;

    IM_HAL_PARAM_CHECK(channel < IM_PWM_CHANNEL_COUNT);
    IM_HAL_PARAM_CHECK(frequency_hz != 0U);

    group = 1UL << (channel / 2U);
    if ((s_configured_groups & group) == 0U) {
        return IM_ERR_NOT_READY;
    }

    ret = im_pwm_frequency_solve(frequency_hz, &clk_div, &period_count);
    if (ret != IM_OK) {
        return ret;
    }
    p_channel = (channel / 2U) * 2U;
    n_channel = p_channel + 1U;
    p_threshold = IM_PWM_DUTY_TO_THRESHOLD(period_count, s_duty_percent[p_channel]);
    n_threshold = IM_PWM_DUTY_TO_THRESHOLD(period_count, s_duty_percent[n_channel]);

    ret = hal_pwm_set_clk_div(&s_hal_pwm, group, clk_div);
    if (ret != IM_OK) {
        return ret;
    }
    ret = hal_pwm_set_period_count(&s_hal_pwm, group, period_count);
    if (ret != IM_OK) {
        return ret;
    }
    ret = hal_pwm_set_pn_threshold(&s_hal_pwm, group, p_threshold, n_threshold);
    if (ret != IM_OK) {
        return ret;
    }
    ret = hal_pwm_compare_param_update(&s_hal_pwm, group);
    if (ret != IM_OK) {
        return ret;
    }

    return IM_OK;
}

error_code_t im_pwm_channel_duty_update(im_pwm_channel_t channel, uint8_t duty_percent)
{
    uint32_t period_count;
    uint32_t p_threshold;
    uint32_t n_threshold;
    uint32_t group;
    error_code_t ret;

    IM_HAL_PARAM_CHECK(channel < IM_PWM_CHANNEL_COUNT);
    IM_HAL_PARAM_CHECK(duty_percent <= IM_PWM_DUTY_PERCENT_MAX);

    group = 1UL << (channel / 2U);
    if ((s_configured_groups & group) == 0U) {
        return IM_ERR_NOT_READY;
    }

    ret = hal_pwm_get_period_count(&s_hal_pwm, group, &period_count);
    if (ret != IM_OK) {
        return ret;
    }
    ret = hal_pwm_get_pn_threshold(&s_hal_pwm, group, &p_threshold, &n_threshold);
    if (ret != IM_OK) {
        return ret;
    }
    if ((channel & 1U) == 0U) {
        p_threshold = IM_PWM_DUTY_TO_THRESHOLD(period_count, duty_percent);
    } else {
        n_threshold = IM_PWM_DUTY_TO_THRESHOLD(period_count, duty_percent);
    }
    ret = hal_pwm_set_pn_threshold(&s_hal_pwm, group, p_threshold, n_threshold);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_pwm_compare_param_update(&s_hal_pwm, group);
    if (ret != IM_OK) {
        return ret;
    }

    s_duty_percent[channel] = duty_percent;
    return IM_OK;
}

error_code_t im_pwm_channel_enable(im_pwm_channel_t channel)
{
    uint32_t group;

    IM_HAL_PARAM_CHECK(channel < IM_PWM_CHANNEL_COUNT);

    group = 1UL << (channel / 2U);
    if ((s_configured_groups & group) == 0U) {
        return IM_ERR_NOT_READY;
    }

    return hal_pwm_enable(&s_hal_pwm, group);
}

error_code_t im_pwm_channel_disable(im_pwm_channel_t channel)
{
    uint32_t group;

    IM_HAL_PARAM_CHECK(channel < IM_PWM_CHANNEL_COUNT);

    group = 1UL << (channel / 2U);
    if ((s_configured_groups & group) == 0U) {
        return IM_ERR_NOT_READY;
    }

    return hal_pwm_disable(&s_hal_pwm, group);
}
