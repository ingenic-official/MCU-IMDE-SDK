#include "hal_cpm.h"
#include "hal_pwm.h"
#include "im_error.h"
#include "im_log.h"
#include "im_time.h"

#include <stdbool.h>
#include <stdint.h>

/*
 * PWM HAL example.
 *
 * This example exercises the PWM HAL with register readback:
 * - handle initialization and state query;
 * - group configuration, parameter updates, and register readback;
 * - clock, counter, event, global, ADC trigger, fail, and update-IRQ setup;
 * - parameter validation, register dump, and soft reset.
 *
 * After the tests, both groups keep running for observation:
 * - group0: PWM0/PWM1 on PA27/PA28, center-aligned, 20 kHz, 50% complementary;
 * - group1: PWM2/PWM3 on PA23/PA24, edge-aligned, 20 kHz, P=50%, N=25%.
 *
 * Board prerequisites before running this example:
 * - the board pinmux maps PWM0/PWM1 and PWM2/PWM3 to their PWM function;
 * - the SDK time base is initialized before calling this example;
 * - the PWM module clock is configured by this example through CPM/CGU.
 *
 * The example returns after starting the continuous waveform, so the caller
 * must keep the application running to keep the hardware output active.
 */
#define PWM_HAL_EXAMPLE_GROUP                  HAL_PWM_GROUP_1
#define PWM_HAL_EXAMPLE_SOURCE_CLOCK_HZ        (200U * 1000U * 1000U)
#define PWM_HAL_EXAMPLE_CLK_DIV                HAL_PWM_CLK_DIV_1
#define PWM_HAL_EXAMPLE_PERIOD_COUNT           1000U
#define PWM_HAL_EXAMPLE_P_THRESHOLD            250U
#define PWM_HAL_EXAMPLE_N_THRESHOLD            750U
#define PWM_HAL_EXAMPLE_P_DEAD_TIME            10U
#define PWM_HAL_EXAMPLE_N_DEAD_TIME            20U
#define PWM_HAL_EXAMPLE_UPDATED_PERIOD_COUNT   1200U
#define PWM_HAL_EXAMPLE_UPDATED_P_THRESHOLD    300U
#define PWM_HAL_EXAMPLE_UPDATED_N_THRESHOLD    900U
#define PWM_HAL_EXAMPLE_UPDATE_IRQ_COUNT       100U
#define PWM_HAL_EXAMPLE_ADC_TTH0               100U
#define PWM_HAL_EXAMPLE_ADC_TTH1               200U
#define PWM_HAL_EXAMPLE_ADC_HOLD_COUNT         40U
#define PWM_HAL_EXAMPLE_SETTLE_MS              20U
#define PWM_HAL_EXAMPLE_RESET_TIMEOUT_MS       1000U
#define PWM_HAL_EXAMPLE_OUTPUT_CLK_DIV         HAL_PWM_CLK_DIV_1
#define PWM_HAL_EXAMPLE_OUTPUT_PERIOD_COUNT    5000U
#define PWM_HAL_EXAMPLE_OUTPUT_P_THRESHOLD     5000U
#define PWM_HAL_EXAMPLE_OUTPUT_N_THRESHOLD     2500U
#define PWM_HAL_EXAMPLE_CENTER_GROUP           HAL_PWM_GROUP_0
#define PWM_HAL_EXAMPLE_CENTER_CLK_DIV         HAL_PWM_CLK_DIV_1
#define PWM_HAL_EXAMPLE_CENTER_PERIOD_COUNT    5000U
#define PWM_HAL_EXAMPLE_CENTER_P_THRESHOLD     2500U
#define PWM_HAL_EXAMPLE_CENTER_N_THRESHOLD     7500U
#define PWM_HAL_EXAMPLE_CENTER_DEAD_TIME       2U

static hal_pwm_handle_t s_pwm;
static bool s_pwm_clock_enabled;
static uint32_t s_source_clock_hz = PWM_HAL_EXAMPLE_SOURCE_CLOCK_HZ;

static const hal_pwm_init_config_t s_init_config = {
    .clk_div = PWM_HAL_EXAMPLE_CLK_DIV,
    .mode = HAL_PWM_MODE_EDGE_ALIGNED,
    .init_level = HAL_PWM_PH_NH,
    .idle_level = HAL_PWM_PL_NL,
    .param = {
        .period_count = PWM_HAL_EXAMPLE_PERIOD_COUNT,
        .p_threshold = PWM_HAL_EXAMPLE_P_THRESHOLD,
        .n_threshold = PWM_HAL_EXAMPLE_N_THRESHOLD,
        .p_dead_time = PWM_HAL_EXAMPLE_P_DEAD_TIME,
        .n_dead_time = PWM_HAL_EXAMPLE_N_DEAD_TIME,
    },
};

static error_code_t example_pwm_hal_log_error(error_code_t ret,
                                           const char *step_name,
                                           const char *function_name)
{
    if (ret != IM_OK) {
        IM_LOGE("PWM HAL example error: step=%s function=%s ret=%d",
                step_name,
                function_name,
                (int)ret);
    }

    return ret;
}

static error_code_t example_pwm_hal_expect_error(error_code_t actual,
                                              error_code_t expected,
                                              const char *step_name)
{
    if (actual != expected) {
        IM_LOGE("PWM HAL example error: step=%s expected=%d actual=%d",
                step_name,
                (int)expected,
                (int)actual);
        return IM_ERR_IO;
    }

    return IM_OK;
}

static error_code_t example_pwm_hal_expect_u32(uint32_t actual,
                                            uint32_t expected,
                                            const char *step_name)
{
    if (actual != expected) {
        IM_LOGE("PWM HAL example error: step=%s expected=%u actual=%u",
                step_name,
                (unsigned int)expected,
                (unsigned int)actual);
        return IM_ERR_IO;
    }

    return IM_OK;
}

static error_code_t example_pwm_hal_expect_bool(bool actual,
                                             bool expected,
                                             const char *step_name)
{
    if (actual != expected) {
        IM_LOGE("PWM HAL example error: step=%s expected=%u actual=%u",
                step_name,
                (unsigned int)expected,
                (unsigned int)actual);
        return IM_ERR_IO;
    }

    return IM_OK;
}

static error_code_t example_pwm_hal_clock_setup(void)
{
    error_code_t ret;
    uint32_t rate_hz = 0U;

    ret = hal_cpm_clk_enable(HAL_CPM_ID_GATE_PWM);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "clock setup", "hal_cpm_clk_enable gate");
    }
    s_pwm_clock_enabled = true;

    ret = hal_cpm_clk_enable(HAL_CPM_ID_CLK_CGU_PWM);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "clock setup", "hal_cpm_clk_enable cgu");
    }

    ret = hal_cpm_clk_set_rate_hz(HAL_CPM_ID_CLK_CGU_PWM,
                                  PWM_HAL_EXAMPLE_SOURCE_CLOCK_HZ);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "clock setup", "hal_cpm_clk_set_rate_hz");
    }

    ret = hal_cpm_clk_get_rate_hz(HAL_CPM_ID_CLK_CGU_PWM, &rate_hz);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "clock setup", "hal_cpm_clk_get_rate_hz");
    }
    if (rate_hz != 0U) {
        s_source_clock_hz = rate_hz;
    }

    IM_LOGI("PWM HAL example: source clock=%u Hz", (unsigned int)s_source_clock_hz);
    return IM_OK;
}

static error_code_t example_pwm_hal_init_and_state(void)
{
    hal_pwm_state_t state;
    error_code_t ret;

    ret = hal_pwm_init(NULL, PWM);
    ret = example_pwm_hal_expect_error(ret, IM_ERR_INVALID_PARAM, "init null handle");
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_pwm_init(&s_pwm, NULL);
    ret = example_pwm_hal_expect_error(ret, IM_ERR_INVALID_PARAM, "init null instance");
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_pwm_init(&s_pwm, PWM);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "init", "hal_pwm_init");
    }

    ret = hal_pwm_state_get(&s_pwm, &state);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "state", "hal_pwm_state_get");
    }
    ret = example_pwm_hal_expect_u32(state,
                                  HAL_PWM_STATE_READY,
                                  "state ready");
    if (ret != IM_OK) {
        return ret;
    }

    IM_LOGI("PWM HAL example: case init/state passed");
    return IM_OK;
}

static error_code_t example_pwm_hal_verify_group_config(uint32_t period_count,
                                                     uint32_t p_threshold,
                                                     uint32_t n_threshold,
                                                     uint32_t p_dead_time,
                                                     uint32_t n_dead_time)
{
    hal_pwm_clk_div_t clk_div;
    hal_pwm_wave_mode_t mode;
    hal_pwm_pn_level_t level;
    uint32_t actual_period_count;
    uint32_t actual_p_threshold;
    uint32_t actual_n_threshold;
    uint32_t actual_p_dead_time;
    uint32_t actual_n_dead_time;
    error_code_t ret;

    ret = hal_pwm_get_clk_div(&s_pwm, PWM_HAL_EXAMPLE_GROUP, &clk_div);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "readback", "hal_pwm_get_clk_div");
    }
    ret = example_pwm_hal_expect_u32(clk_div,
                                  PWM_HAL_EXAMPLE_CLK_DIV,
                                  "clk div readback");
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_pwm_get_wave_mode(&s_pwm, PWM_HAL_EXAMPLE_GROUP, &mode);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "readback", "hal_pwm_get_wave_mode");
    }
    ret = example_pwm_hal_expect_u32(mode,
                                  HAL_PWM_MODE_EDGE_ALIGNED,
                                  "wave mode readback");
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_pwm_get_init_level(&s_pwm, PWM_HAL_EXAMPLE_GROUP, &level);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "readback", "hal_pwm_get_init_level");
    }
    ret = example_pwm_hal_expect_u32(level,
                                  HAL_PWM_PH_NH,
                                  "init level readback");
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_pwm_get_idle_level(&s_pwm, PWM_HAL_EXAMPLE_GROUP, &level);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "readback", "hal_pwm_get_idle_level");
    }
    ret = example_pwm_hal_expect_u32(level,
                                  HAL_PWM_PL_NL,
                                  "idle level readback");
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_pwm_get_period_count(&s_pwm,
                                   PWM_HAL_EXAMPLE_GROUP,
                                   &actual_period_count);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "readback", "hal_pwm_get_period_count");
    }
    ret = example_pwm_hal_expect_u32(actual_period_count,
                                  period_count,
                                  "period readback");
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_pwm_get_pn_threshold(&s_pwm,
                                   PWM_HAL_EXAMPLE_GROUP,
                                   &actual_p_threshold,
                                   &actual_n_threshold);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "readback", "hal_pwm_get_pn_threshold");
    }
    ret = example_pwm_hal_expect_u32(actual_p_threshold,
                                  p_threshold,
                                  "p threshold readback");
    if (ret != IM_OK) {
        return ret;
    }
    ret = example_pwm_hal_expect_u32(actual_n_threshold,
                                  n_threshold,
                                  "n threshold readback");
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_pwm_get_pn_dead_time(&s_pwm,
                                   PWM_HAL_EXAMPLE_GROUP,
                                   &actual_p_dead_time,
                                   &actual_n_dead_time);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "readback", "hal_pwm_get_pn_dead_time");
    }
    ret = example_pwm_hal_expect_u32(actual_p_dead_time,
                                  p_dead_time,
                                  "p dead time readback");
    if (ret != IM_OK) {
        return ret;
    }
    ret = example_pwm_hal_expect_u32(actual_n_dead_time,
                                  n_dead_time,
                                  "n dead time readback");
    if (ret != IM_OK) {
        return ret;
    }

    return IM_OK;
}

static error_code_t example_pwm_hal_group_config(void)
{
    error_code_t ret;

    ret = hal_pwm_group_init(&s_pwm, PWM_HAL_EXAMPLE_GROUP, &s_init_config);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "group config", "hal_pwm_group_init");
    }

    ret = hal_pwm_compare_param_update(&s_pwm, PWM_HAL_EXAMPLE_GROUP);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret,
                                      "group config",
                                      "hal_pwm_compare_param_update");
    }

    ret = example_pwm_hal_verify_group_config(PWM_HAL_EXAMPLE_PERIOD_COUNT,
                                           PWM_HAL_EXAMPLE_P_THRESHOLD,
                                           PWM_HAL_EXAMPLE_N_THRESHOLD,
                                           PWM_HAL_EXAMPLE_P_DEAD_TIME,
                                           PWM_HAL_EXAMPLE_N_DEAD_TIME);
    if (ret != IM_OK) {
        return ret;
    }

    IM_LOGI("PWM HAL example: case group config passed");
    return IM_OK;
}

static error_code_t example_pwm_hal_param_updates(void)
{
    const hal_pwm_param_config_t param_config = {
        .period_count = PWM_HAL_EXAMPLE_UPDATED_PERIOD_COUNT,
        .p_threshold = PWM_HAL_EXAMPLE_UPDATED_P_THRESHOLD,
        .n_threshold = PWM_HAL_EXAMPLE_UPDATED_N_THRESHOLD,
        .p_dead_time = 30U,
        .n_dead_time = 40U,
    };
    hal_pwm_output_control_t control;
    hal_pwm_pn_level_t pn_level;
    hal_pwm_wave_mode_t mode;
    hal_pwm_clk_div_t clk_div;
    uint32_t actual_n_threshold;
    uint32_t actual_p_dead_time;
    uint32_t actual_n_dead_time;
    uint32_t value;
    error_code_t ret;

    ret = hal_pwm_param_config(&s_pwm, PWM_HAL_EXAMPLE_GROUP, &param_config);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "param update", "hal_pwm_param_config");
    }
    ret = hal_pwm_compare_param_update(&s_pwm, PWM_HAL_EXAMPLE_GROUP);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret,
                                      "param update",
                                      "hal_pwm_compare_param_update");
    }

    ret = hal_pwm_get_period_count(&s_pwm, PWM_HAL_EXAMPLE_GROUP, &value);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "param update", "hal_pwm_get_period_count");
    }
    ret = example_pwm_hal_expect_u32(value,
                                  PWM_HAL_EXAMPLE_UPDATED_PERIOD_COUNT,
                                  "updated period");
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_pwm_get_pn_threshold(&s_pwm,
                                   PWM_HAL_EXAMPLE_GROUP,
                                   &value,
                                   &actual_n_threshold);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "param update", "hal_pwm_get_pn_threshold");
    }
    ret = example_pwm_hal_expect_u32(value,
                                  PWM_HAL_EXAMPLE_UPDATED_P_THRESHOLD,
                                  "updated p threshold");
    if (ret != IM_OK) {
        return ret;
    }
    ret = example_pwm_hal_expect_u32(actual_n_threshold,
                                  PWM_HAL_EXAMPLE_UPDATED_N_THRESHOLD,
                                  "updated n threshold");
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_pwm_set_p_threshold(&s_pwm, PWM_HAL_EXAMPLE_GROUP, 400U);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "param update", "hal_pwm_set_p_threshold");
    }
    ret = hal_pwm_get_p_threshold(&s_pwm, PWM_HAL_EXAMPLE_GROUP, &value);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "param update", "hal_pwm_get_p_threshold");
    }
    ret = example_pwm_hal_expect_u32(value, 400U, "p threshold setter");
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_pwm_set_n_threshold(&s_pwm, PWM_HAL_EXAMPLE_GROUP, 800U);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "param update", "hal_pwm_set_n_threshold");
    }
    ret = hal_pwm_get_n_threshold(&s_pwm, PWM_HAL_EXAMPLE_GROUP, &value);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "param update", "hal_pwm_get_n_threshold");
    }
    ret = example_pwm_hal_expect_u32(value, 800U, "n threshold setter");
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_pwm_set_p_dead_time(&s_pwm, PWM_HAL_EXAMPLE_GROUP, 50U);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "param update", "hal_pwm_set_p_dead_time");
    }
    ret = hal_pwm_set_n_dead_time(&s_pwm, PWM_HAL_EXAMPLE_GROUP, 60U);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "param update", "hal_pwm_set_n_dead_time");
    }
    ret = hal_pwm_get_pn_dead_time(&s_pwm,
                                   PWM_HAL_EXAMPLE_GROUP,
                                   &actual_p_dead_time,
                                   &actual_n_dead_time);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "param update", "hal_pwm_get_pn_dead_time");
    }
    ret = example_pwm_hal_expect_u32(actual_p_dead_time, 50U, "updated p dead time");
    if (ret != IM_OK) {
        return ret;
    }
    ret = example_pwm_hal_expect_u32(actual_n_dead_time, 60U, "updated n dead time");
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_pwm_set_p_init_level(&s_pwm, PWM_HAL_EXAMPLE_GROUP, HAL_PWM_LEVEL_HIGH);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "param update", "hal_pwm_set_p_init_level");
    }
    ret = hal_pwm_set_n_init_level(&s_pwm, PWM_HAL_EXAMPLE_GROUP, HAL_PWM_LEVEL_LOW);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "param update", "hal_pwm_set_n_init_level");
    }
    ret = hal_pwm_get_init_level(&s_pwm, PWM_HAL_EXAMPLE_GROUP, &pn_level);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "param update", "hal_pwm_get_init_level");
    }
    ret = example_pwm_hal_expect_u32(pn_level,
                                  HAL_PWM_PH_NL,
                                  "p/n init level setter");
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_pwm_set_p_idle_level(&s_pwm, PWM_HAL_EXAMPLE_GROUP, HAL_PWM_LEVEL_LOW);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "param update", "hal_pwm_set_p_idle_level");
    }
    ret = hal_pwm_set_n_idle_level(&s_pwm, PWM_HAL_EXAMPLE_GROUP, HAL_PWM_LEVEL_HIGH);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "param update", "hal_pwm_set_n_idle_level");
    }
    ret = hal_pwm_get_idle_level(&s_pwm, PWM_HAL_EXAMPLE_GROUP, &pn_level);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "param update", "hal_pwm_get_idle_level");
    }
    ret = example_pwm_hal_expect_u32(pn_level,
                                  HAL_PWM_PL_NH,
                                  "p/n idle level setter");
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_pwm_set_p_oscr(&s_pwm, PWM_HAL_EXAMPLE_GROUP, HAL_PWM_OUTPUT_L);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "param update", "hal_pwm_set_p_oscr");
    }
    ret = hal_pwm_set_n_oscr(&s_pwm, PWM_HAL_EXAMPLE_GROUP, HAL_PWM_OUTPUT_H);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "param update", "hal_pwm_set_n_oscr");
    }
    ret = hal_pwm_get_p_oscr(&s_pwm, PWM_HAL_EXAMPLE_GROUP, &control);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "param update", "hal_pwm_get_p_oscr");
    }
    ret = example_pwm_hal_expect_u32(control,
                                  HAL_PWM_OUTPUT_L,
                                  "p oscr setter");
    if (ret != IM_OK) {
        return ret;
    }
    ret = hal_pwm_get_n_oscr(&s_pwm, PWM_HAL_EXAMPLE_GROUP, &control);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "param update", "hal_pwm_get_n_oscr");
    }
    ret = example_pwm_hal_expect_u32(control,
                                  HAL_PWM_OUTPUT_H,
                                  "n oscr setter");
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_pwm_set_wave_mode(&s_pwm, PWM_HAL_EXAMPLE_GROUP, HAL_PWM_MODE_CENTER_ALIGNED);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "param update", "hal_pwm_set_wave_mode");
    }
    ret = hal_pwm_get_wave_mode(&s_pwm, PWM_HAL_EXAMPLE_GROUP, &mode);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "param update", "hal_pwm_get_wave_mode");
    }
    ret = example_pwm_hal_expect_u32(mode,
                                  HAL_PWM_MODE_CENTER_ALIGNED,
                                  "wave mode setter");
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_pwm_set_clk_div(&s_pwm, PWM_HAL_EXAMPLE_GROUP, HAL_PWM_CLK_DIV_2);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "param update", "hal_pwm_set_clk_div");
    }
    ret = hal_pwm_get_clk_div(&s_pwm, PWM_HAL_EXAMPLE_GROUP, &clk_div);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "param update", "hal_pwm_get_clk_div");
    }
    ret = example_pwm_hal_expect_u32(clk_div,
                                  HAL_PWM_CLK_DIV_2,
                                  "clk div setter");
    if (ret != IM_OK) {
        return ret;
    }

    /* Restore the edge-aligned div1 configuration used by the following cases. */
    ret = hal_pwm_set_clk_div(&s_pwm, PWM_HAL_EXAMPLE_GROUP, PWM_HAL_EXAMPLE_CLK_DIV);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "param update", "hal_pwm_set_clk_div restore");
    }
    ret = hal_pwm_set_wave_mode(&s_pwm, PWM_HAL_EXAMPLE_GROUP, HAL_PWM_MODE_EDGE_ALIGNED);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "param update", "hal_pwm_set_wave_mode restore");
    }
    ret = hal_pwm_set_init_level(&s_pwm, PWM_HAL_EXAMPLE_GROUP, HAL_PWM_PH_NH);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "param update", "hal_pwm_set_init_level restore");
    }
    ret = hal_pwm_set_idle_level(&s_pwm, PWM_HAL_EXAMPLE_GROUP, HAL_PWM_PL_NL);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "param update", "hal_pwm_set_idle_level restore");
    }
    ret = hal_pwm_set_p_oscr(&s_pwm, PWM_HAL_EXAMPLE_GROUP, HAL_PWM_OUTPUT_NORMAL);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "param update", "hal_pwm_set_p_oscr restore");
    }
    ret = hal_pwm_set_n_oscr(&s_pwm, PWM_HAL_EXAMPLE_GROUP, HAL_PWM_OUTPUT_NORMAL);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "param update", "hal_pwm_set_n_oscr restore");
    }
    ret = hal_pwm_compare_param_update(&s_pwm, PWM_HAL_EXAMPLE_GROUP);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret,
                                      "param update",
                                      "hal_pwm_compare_param_update restore");
    }

    IM_LOGI("PWM HAL example: case parameter updates passed");
    return IM_OK;
}

static error_code_t example_pwm_hal_clock_counter_apis(void)
{
    bool enabled;
    uint32_t counter;
    error_code_t ret;

    ret = hal_pwm_write_clk_enable_bits(&s_pwm, 0U);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "clock api", "hal_pwm_write_clk_enable_bits");
    }
    ret = hal_pwm_is_clk_enabled(&s_pwm, PWM_HAL_EXAMPLE_GROUP, &enabled);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "clock api", "hal_pwm_is_clk_enabled");
    }
    ret = example_pwm_hal_expect_bool(enabled, false, "clk disabled");
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_pwm_write_clk_enable_bits(&s_pwm, PWM_HAL_EXAMPLE_GROUP);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "clock api", "hal_pwm_write_clk_enable_bits");
    }
    ret = hal_pwm_clk_update(&s_pwm);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "clock api", "hal_pwm_clk_update");
    }
    ret = hal_pwm_is_clk_enabled(&s_pwm, PWM_HAL_EXAMPLE_GROUP, &enabled);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "clock api", "hal_pwm_is_clk_enabled");
    }
    ret = example_pwm_hal_expect_bool(enabled, true, "clk enabled");
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_pwm_write_counter_enable_bits(&s_pwm, PWM_HAL_EXAMPLE_GROUP);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret,
                                      "counter api",
                                      "hal_pwm_write_counter_enable_bits");
    }
    ret = hal_pwm_is_counter_enabled(&s_pwm, PWM_HAL_EXAMPLE_GROUP, &enabled);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "counter api", "hal_pwm_is_counter_enabled");
    }
    ret = example_pwm_hal_expect_bool(enabled, true, "counter enabled");
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_pwm_pause_counter(&s_pwm, PWM_HAL_EXAMPLE_GROUP);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "counter api", "hal_pwm_pause_counter");
    }
    ret = hal_pwm_is_counter_enabled(&s_pwm, PWM_HAL_EXAMPLE_GROUP, &enabled);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "counter api", "hal_pwm_is_counter_enabled");
    }
    ret = example_pwm_hal_expect_bool(enabled, false, "counter paused");
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_pwm_resume_counter(&s_pwm, PWM_HAL_EXAMPLE_GROUP);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "counter api", "hal_pwm_resume_counter");
    }
    ret = hal_pwm_is_counter_enabled(&s_pwm, PWM_HAL_EXAMPLE_GROUP, &enabled);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "counter api", "hal_pwm_is_counter_enabled");
    }
    ret = example_pwm_hal_expect_bool(enabled, true, "counter resumed");
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_pwm_get_counter(&s_pwm, PWM_HAL_EXAMPLE_GROUP, &counter);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "counter api", "hal_pwm_get_counter");
    }
    IM_LOGI("PWM HAL example: counter=%u", (unsigned int)counter);

    ret = hal_pwm_write_counter_enable_bits(&s_pwm, 0U);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret,
                                      "counter api",
                                      "hal_pwm_write_counter_enable_bits");
    }

    IM_LOGI("PWM HAL example: case clock/counter APIs passed");
    return IM_OK;
}

static error_code_t example_pwm_hal_enable_busy_disable(void)
{
    bool enabled;
    bool working;
    error_code_t ret;

    ret = hal_pwm_enable(&s_pwm, PWM_HAL_EXAMPLE_GROUP);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "enable", "hal_pwm_enable");
    }
    sys_time_delay_ms(PWM_HAL_EXAMPLE_SETTLE_MS);

    ret = hal_pwm_is_clk_enabled(&s_pwm, PWM_HAL_EXAMPLE_GROUP, &enabled);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "enable", "hal_pwm_is_clk_enabled");
    }
    ret = example_pwm_hal_expect_bool(enabled, true, "enabled clk");
    if (ret != IM_OK) {
        return ret;
    }

    sys_time_delay_ms(PWM_HAL_EXAMPLE_SETTLE_MS);

    ret = hal_pwm_is_counter_enabled(&s_pwm, PWM_HAL_EXAMPLE_GROUP, &enabled);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "enable", "hal_pwm_is_counter_enabled");
    }
    ret = example_pwm_hal_expect_bool(enabled, true, "enabled counter");
    if (ret != IM_OK) {
        return ret;
    }
    ret = hal_pwm_is_counter_working(&s_pwm, PWM_HAL_EXAMPLE_GROUP, &working);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "enable", "hal_pwm_is_counter_working");
    }
    ret = example_pwm_hal_expect_bool(working, true, "counter working");
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_pwm_group_init(&s_pwm, PWM_HAL_EXAMPLE_GROUP, &s_init_config);
    ret = example_pwm_hal_expect_error(ret, IM_ERR_BUSY, "group init while busy");
    if (ret != IM_OK) {
        return ret;
    }
    ret = hal_pwm_set_clk_div(&s_pwm, PWM_HAL_EXAMPLE_GROUP, HAL_PWM_CLK_DIV_2);
    ret = example_pwm_hal_expect_error(ret, IM_ERR_BUSY, "clk div while busy");
    if (ret != IM_OK) {
        return ret;
    }
    ret = hal_pwm_set_wave_mode(&s_pwm, PWM_HAL_EXAMPLE_GROUP, HAL_PWM_MODE_CENTER_ALIGNED);
    ret = example_pwm_hal_expect_error(ret, IM_ERR_BUSY, "wave mode while busy");
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_pwm_pause_counter(&s_pwm, PWM_HAL_EXAMPLE_GROUP);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "pause", "hal_pwm_pause_counter");
    }
    ret = hal_pwm_resume_counter(&s_pwm, PWM_HAL_EXAMPLE_GROUP);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "resume", "hal_pwm_resume_counter");
    }

    ret = hal_pwm_disable(&s_pwm, PWM_HAL_EXAMPLE_GROUP);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "disable", "hal_pwm_disable");
    }
    sys_time_delay_ms(PWM_HAL_EXAMPLE_SETTLE_MS);

    ret = hal_pwm_is_clk_enabled(&s_pwm, PWM_HAL_EXAMPLE_GROUP, &enabled);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "disable", "hal_pwm_is_clk_enabled");
    }
    ret = example_pwm_hal_expect_bool(enabled, false, "disabled clk");
    if (ret != IM_OK) {
        return ret;
    }
    ret = hal_pwm_is_counter_working(&s_pwm, PWM_HAL_EXAMPLE_GROUP, &working);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "disable", "hal_pwm_is_counter_working");
    }
    ret = example_pwm_hal_expect_bool(working, false, "counter stopped");
    if (ret != IM_OK) {
        return ret;
    }

    IM_LOGI("PWM HAL example: case enable/busy/disable passed");
    return IM_OK;
}

static error_code_t example_pwm_hal_event_global_apis(void)
{
    bool value;
    error_code_t ret;

    ret = hal_pwm_event_enable(&s_pwm, PWM_HAL_EXAMPLE_GROUP);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "event", "hal_pwm_event_enable");
    }
    ret = hal_pwm_is_event_enabled(&s_pwm, PWM_HAL_EXAMPLE_GROUP, &value);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "event", "hal_pwm_is_event_enabled");
    }
    ret = example_pwm_hal_expect_bool(value, true, "event enabled");
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_pwm_event_disable(&s_pwm, PWM_HAL_EXAMPLE_GROUP);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "event", "hal_pwm_event_disable");
    }
    ret = hal_pwm_is_event_enabled(&s_pwm, PWM_HAL_EXAMPLE_GROUP, &value);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "event", "hal_pwm_is_event_enabled");
    }
    ret = example_pwm_hal_expect_bool(value, false, "event disabled");
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_pwm_write_event_enable_bits(&s_pwm, PWM_HAL_EXAMPLE_GROUP);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "event", "hal_pwm_write_event_enable_bits");
    }
    ret = hal_pwm_is_event_enabled(&s_pwm, PWM_HAL_EXAMPLE_GROUP, &value);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "event", "hal_pwm_is_event_enabled");
    }
    ret = example_pwm_hal_expect_bool(value, true, "event write bits");
    if (ret != IM_OK) {
        return ret;
    }
    ret = hal_pwm_write_event_enable_bits(&s_pwm, 0U);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "event", "hal_pwm_write_event_enable_bits");
    }

    ret = hal_pwm_set_global(&s_pwm, PWM_HAL_EXAMPLE_GROUP);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "global", "hal_pwm_set_global");
    }
    ret = hal_pwm_is_global_set(&s_pwm, PWM_HAL_EXAMPLE_GROUP, &value);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "global", "hal_pwm_is_global_set");
    }
    ret = example_pwm_hal_expect_bool(value, true, "global set");
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_pwm_clear_global(&s_pwm, PWM_HAL_EXAMPLE_GROUP);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "global", "hal_pwm_clear_global");
    }
    ret = hal_pwm_is_global_set(&s_pwm, PWM_HAL_EXAMPLE_GROUP, &value);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "global", "hal_pwm_is_global_set");
    }
    ret = example_pwm_hal_expect_bool(value, false, "global cleared");
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_pwm_write_global_bits(&s_pwm, PWM_HAL_EXAMPLE_GROUP);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "global", "hal_pwm_write_global_bits");
    }
    ret = hal_pwm_is_global_set(&s_pwm, PWM_HAL_EXAMPLE_GROUP, &value);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "global", "hal_pwm_is_global_set");
    }
    ret = example_pwm_hal_expect_bool(value, true, "global write bits");
    if (ret != IM_OK) {
        return ret;
    }
    ret = hal_pwm_write_global_bits(&s_pwm, 0U);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "global", "hal_pwm_write_global_bits");
    }

    IM_LOGI("PWM HAL example: case event/global APIs passed");
    return IM_OK;
}

static error_code_t example_pwm_hal_adc_trigger_apis(void)
{
    hal_pwm_adc_debug_io_t debug_io;
    hal_pwm_group_t group;
    uint32_t threshold0;
    uint32_t threshold1;
    uint32_t hold_count;
    bool masked;
    bool pending;
    error_code_t ret;

    ret = hal_pwm_adc_trigger_path_config(&s_pwm,
                                          HAL_PWM_ADC0_TRIGGER0,
                                          PWM_HAL_EXAMPLE_GROUP);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret,
                                      "adc trigger",
                                      "hal_pwm_adc_trigger_path_config");
    }
    ret = hal_pwm_get_adc_trigger_path(&s_pwm, HAL_PWM_ADC0_TRIGGER0, &group);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret,
                                      "adc trigger",
                                      "hal_pwm_get_adc_trigger_path");
    }
    ret = example_pwm_hal_expect_u32(group,
                                  PWM_HAL_EXAMPLE_GROUP,
                                  "adc trigger path readback");
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_pwm_adc_trigger_timing_config(&s_pwm,
                                            PWM_HAL_EXAMPLE_GROUP,
                                            PWM_HAL_EXAMPLE_ADC_TTH0,
                                            PWM_HAL_EXAMPLE_ADC_TTH1);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret,
                                      "adc trigger",
                                      "hal_pwm_adc_trigger_timing_config");
    }
    ret = hal_pwm_get_adc_trigger_timing(&s_pwm,
                                         PWM_HAL_EXAMPLE_GROUP,
                                         &threshold0,
                                         &threshold1);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret,
                                      "adc trigger",
                                      "hal_pwm_get_adc_trigger_timing");
    }
    ret = example_pwm_hal_expect_u32(threshold0, PWM_HAL_EXAMPLE_ADC_TTH0, "adc tth0");
    if (ret != IM_OK) {
        return ret;
    }
    ret = example_pwm_hal_expect_u32(threshold1, PWM_HAL_EXAMPLE_ADC_TTH1, "adc tth1");
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_pwm_event_param_update(&s_pwm, PWM_HAL_EXAMPLE_GROUP);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "adc trigger", "hal_pwm_event_param_update");
    }

    ret = hal_pwm_set_adc_debug_io(&s_pwm,
                                   HAL_PWM_ADC0_TRIGGER0,
                                   HAL_PWM_ADC_DEBUG_IO_0);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "adc trigger", "hal_pwm_set_adc_debug_io");
    }
    ret = hal_pwm_get_adc_debug_io(&s_pwm, HAL_PWM_ADC0_TRIGGER0, &debug_io);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "adc trigger", "hal_pwm_get_adc_debug_io");
    }
    ret = example_pwm_hal_expect_u32(debug_io,
                                  HAL_PWM_ADC_DEBUG_IO_0,
                                  "adc debug io readback");
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_pwm_set_adc_debug_hold_count(&s_pwm, PWM_HAL_EXAMPLE_ADC_HOLD_COUNT);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret,
                                      "adc trigger",
                                      "hal_pwm_set_adc_debug_hold_count");
    }
    ret = hal_pwm_get_adc_debug_hold_count(&s_pwm, &hold_count);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret,
                                      "adc trigger",
                                      "hal_pwm_get_adc_debug_hold_count");
    }
    ret = example_pwm_hal_expect_u32(hold_count,
                                  PWM_HAL_EXAMPLE_ADC_HOLD_COUNT,
                                  "adc hold count readback");
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_pwm_adc_trigger_interrupt_mask(&s_pwm, PWM_HAL_EXAMPLE_GROUP);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret,
                                      "adc trigger",
                                      "hal_pwm_adc_trigger_interrupt_mask");
    }
    ret = hal_pwm_is_adc_trigger_interrupt_masked(&s_pwm,
                                                  PWM_HAL_EXAMPLE_GROUP,
                                                  &masked);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret,
                                      "adc trigger",
                                      "hal_pwm_is_adc_trigger_interrupt_masked");
    }
    ret = example_pwm_hal_expect_bool(masked, true, "adc interrupt masked");
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_pwm_is_adc_trigger_interrupt_pending(&s_pwm,
                                                   PWM_HAL_EXAMPLE_GROUP,
                                                   &pending);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret,
                                      "adc trigger",
                                      "hal_pwm_is_adc_trigger_interrupt_pending");
    }
    IM_LOGI("PWM HAL example: adc pending=%u", (unsigned int)pending);

    ret = hal_pwm_clear_adc_trigger_interrupt_status(&s_pwm, PWM_HAL_EXAMPLE_GROUP);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret,
                                      "adc trigger",
                                      "hal_pwm_clear_adc_trigger_interrupt_status");
    }
    ret = hal_pwm_adc_trigger_interrupt_unmask(&s_pwm, PWM_HAL_EXAMPLE_GROUP);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret,
                                      "adc trigger",
                                      "hal_pwm_adc_trigger_interrupt_unmask");
    }

    IM_LOGI("PWM HAL example: case ADC trigger APIs passed");
    return IM_OK;
}

static error_code_t example_pwm_hal_fail_apis(void)
{
    hal_pwm_fail_config_t fail_config = {
        .mode = HAL_PWM_FAIL_DISABLE,
        .source = HAL_PWM_FAIL_SOURCE_IO0,
        .valid_level = HAL_PWM_LEVEL_HIGH,
        .default_output = HAL_PWM_PL_NL,
        .filter_div = 0U,
    };
    hal_pwm_fail_enable_t mode;
    hal_pwm_fail_source_t source;
    hal_pwm_fail_bits_t bits;
    hal_pwm_level_t level;
    hal_pwm_pn_level_t pn_level;
    uint32_t div;
    error_code_t ret;

    ret = hal_pwm_fail_config(&s_pwm, PWM_HAL_EXAMPLE_GROUP, &fail_config);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "fail", "hal_pwm_fail_config");
    }
    ret = hal_pwm_get_fail_enable_mode(&s_pwm, PWM_HAL_EXAMPLE_GROUP, &mode);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "fail", "hal_pwm_get_fail_enable_mode");
    }
    ret = example_pwm_hal_expect_u32(mode,
                                  HAL_PWM_FAIL_DISABLE,
                                  "fail mode readback");
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_pwm_set_fail_source(&s_pwm,
                                  PWM_HAL_EXAMPLE_GROUP,
                                  (HAL_PWM_FAIL_SOURCE_IO1 |
                                                          HAL_PWM_FAIL_SOURCE_ADC1));
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "fail", "hal_pwm_set_fail_source");
    }
    ret = hal_pwm_get_fail_source(&s_pwm, PWM_HAL_EXAMPLE_GROUP, &source);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "fail", "hal_pwm_get_fail_source");
    }
    ret = example_pwm_hal_expect_u32(source,
                                  (HAL_PWM_FAIL_SOURCE_IO1 |
                                             HAL_PWM_FAIL_SOURCE_ADC1),
                                  "fail source readback");
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_pwm_set_fail_io_valid_level(&s_pwm, PWM_HAL_EXAMPLE_GROUP, HAL_PWM_LEVEL_LOW);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "fail", "hal_pwm_set_fail_io_valid_level");
    }
    ret = hal_pwm_get_fail_io_valid_level(&s_pwm, PWM_HAL_EXAMPLE_GROUP, &level);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "fail", "hal_pwm_get_fail_io_valid_level");
    }
    ret = example_pwm_hal_expect_u32(level,
                                  HAL_PWM_LEVEL_LOW,
                                  "fail valid level readback");
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_pwm_set_fail_default_output(&s_pwm, PWM_HAL_EXAMPLE_GROUP, HAL_PWM_PH_NH);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "fail", "hal_pwm_set_fail_default_output");
    }
    ret = hal_pwm_get_fail_default_output(&s_pwm, PWM_HAL_EXAMPLE_GROUP, &pn_level);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "fail", "hal_pwm_get_fail_default_output");
    }
    ret = example_pwm_hal_expect_u32(pn_level,
                                  HAL_PWM_PH_NH,
                                  "fail default output readback");
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_pwm_set_fail_io_filter_div(&s_pwm, PWM_HAL_EXAMPLE_GROUP, 5U);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "fail", "hal_pwm_set_fail_io_filter_div");
    }
    ret = hal_pwm_get_fail_io_filter_div(&s_pwm, PWM_HAL_EXAMPLE_GROUP, &div);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "fail", "hal_pwm_get_fail_io_filter_div");
    }
    ret = example_pwm_hal_expect_u32(div, 5U, "fail filter div readback");
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_pwm_fail_interrupt_mask(&s_pwm,
                                      PWM_HAL_EXAMPLE_GROUP,
                                      HAL_PWM_FAIL_BIT_BOTH);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "fail", "hal_pwm_fail_interrupt_mask");
    }
    ret = hal_pwm_get_fail_interrupt_mask(&s_pwm, PWM_HAL_EXAMPLE_GROUP, &bits);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "fail", "hal_pwm_get_fail_interrupt_mask");
    }
    ret = example_pwm_hal_expect_u32(bits,
                                  HAL_PWM_FAIL_BIT_BOTH,
                                  "fail interrupt mask readback");
    if (ret != IM_OK) {
        return ret;
    }
    ret = hal_pwm_fail_interrupt_unmask(&s_pwm,
                                        PWM_HAL_EXAMPLE_GROUP,
                                        HAL_PWM_FAIL_BIT_BOTH);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "fail", "hal_pwm_fail_interrupt_unmask");
    }

    ret = hal_pwm_get_fail_status(&s_pwm, PWM_HAL_EXAMPLE_GROUP, &bits);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "fail", "hal_pwm_get_fail_status");
    }
    IM_LOGI("PWM HAL example: fail status=0x%x", (unsigned int)bits);

    ret = hal_pwm_set_fail_enable_mode(&s_pwm, PWM_HAL_EXAMPLE_GROUP, HAL_PWM_FAIL_DISABLE);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "fail", "hal_pwm_set_fail_enable_mode");
    }

    IM_LOGI("PWM HAL example: case FAIL APIs passed");
    return IM_OK;
}

static error_code_t example_pwm_hal_update_irq_apis(void)
{
    uint32_t count;
    bool masked;
    bool pending;
    error_code_t ret;

    ret = hal_pwm_set_update_irq_count(&s_pwm,
                                       PWM_HAL_EXAMPLE_GROUP,
                                       PWM_HAL_EXAMPLE_UPDATE_IRQ_COUNT);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret,
                                      "update irq",
                                      "hal_pwm_set_update_irq_count");
    }
    ret = hal_pwm_get_update_irq_count(&s_pwm, PWM_HAL_EXAMPLE_GROUP, &count);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret,
                                      "update irq",
                                      "hal_pwm_get_update_irq_count");
    }
    ret = example_pwm_hal_expect_u32(count,
                                  PWM_HAL_EXAMPLE_UPDATE_IRQ_COUNT,
                                  "update irq count readback");
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_pwm_set_update_irq_count(&s_pwm,
                                       PWM_HAL_EXAMPLE_GROUP,
                                       HAL_PWM_UPDATE_IRQ_COUNT_MAX);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret,
                                      "update irq",
                                      "hal_pwm_set_update_irq_count max");
    }
    ret = hal_pwm_get_update_irq_count(&s_pwm, PWM_HAL_EXAMPLE_GROUP, &count);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret,
                                      "update irq",
                                      "hal_pwm_get_update_irq_count");
    }
    ret = example_pwm_hal_expect_u32(count,
                                  HAL_PWM_UPDATE_IRQ_COUNT_MAX,
                                  "update irq count max readback");
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_pwm_set_update_irq_count(&s_pwm,
                                       PWM_HAL_EXAMPLE_GROUP,
                                       HAL_PWM_UPDATE_IRQ_COUNT_MIN);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret,
                                      "update irq",
                                      "hal_pwm_set_update_irq_count min");
    }

    ret = hal_pwm_update_interrupt_mask(&s_pwm, PWM_HAL_EXAMPLE_GROUP);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret,
                                      "update irq",
                                      "hal_pwm_update_interrupt_mask");
    }
    ret = hal_pwm_is_update_interrupt_masked(&s_pwm, PWM_HAL_EXAMPLE_GROUP, &masked);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret,
                                      "update irq",
                                      "hal_pwm_is_update_interrupt_masked");
    }
    ret = example_pwm_hal_expect_bool(masked, true, "update irq masked");
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_pwm_is_update_interrupt_pending(&s_pwm, PWM_HAL_EXAMPLE_GROUP, &pending);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret,
                                      "update irq",
                                      "hal_pwm_is_update_interrupt_pending");
    }
    IM_LOGI("PWM HAL example: update pending=%u", (unsigned int)pending);

    ret = hal_pwm_clear_update_interrupt_status(&s_pwm, PWM_HAL_EXAMPLE_GROUP);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret,
                                      "update irq",
                                      "hal_pwm_clear_update_interrupt_status");
    }
    ret = hal_pwm_update_interrupt_unmask(&s_pwm, PWM_HAL_EXAMPLE_GROUP);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret,
                                      "update irq",
                                      "hal_pwm_update_interrupt_unmask");
    }

    IM_LOGI("PWM HAL example: case update IRQ APIs passed");
    return IM_OK;
}

static error_code_t example_pwm_hal_invalid_params(void)
{
    error_code_t ret;

    ret = hal_pwm_group_init(NULL, PWM_HAL_EXAMPLE_GROUP, &s_init_config);
    ret = example_pwm_hal_expect_error(ret, IM_ERR_INVALID_PARAM, "group init null handle");
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_pwm_group_init(&s_pwm, HAL_PWM_GROUP_NONE, &s_init_config);
    ret = example_pwm_hal_expect_error(ret, IM_ERR_INVALID_PARAM, "group init none");
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_pwm_group_init(&s_pwm, HAL_PWM_GROUP_ALL, &s_init_config);
    ret = example_pwm_hal_expect_error(ret, IM_ERR_INVALID_PARAM, "group init all");
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_pwm_group_init(&s_pwm, PWM_HAL_EXAMPLE_GROUP, NULL);
    ret = example_pwm_hal_expect_error(ret, IM_ERR_INVALID_PARAM, "group init null config");
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_pwm_set_wave_mode(&s_pwm, PWM_HAL_EXAMPLE_GROUP, 2);
    ret = example_pwm_hal_expect_error(ret, IM_ERR_INVALID_PARAM, "invalid wave mode");
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_pwm_set_update_irq_count(&s_pwm, PWM_HAL_EXAMPLE_GROUP, 0U);
    ret = example_pwm_hal_expect_error(ret, IM_ERR_INVALID_PARAM, "update count zero");
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_pwm_set_update_irq_count(&s_pwm,
                                       PWM_HAL_EXAMPLE_GROUP,
                                       HAL_PWM_UPDATE_IRQ_COUNT_MAX + 1U);
    ret = example_pwm_hal_expect_error(ret, IM_ERR_INVALID_PARAM, "update count too large");
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_pwm_adc_trigger_path_config(&s_pwm,
                                          4,
                                          PWM_HAL_EXAMPLE_GROUP);
    ret = example_pwm_hal_expect_error(ret, IM_ERR_INVALID_PARAM, "invalid adc trigger");
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_pwm_get_period_count(&s_pwm, PWM_HAL_EXAMPLE_GROUP, NULL);
    ret = example_pwm_hal_expect_error(ret, IM_ERR_INVALID_PARAM, "period null output");
    if (ret != IM_OK) {
        return ret;
    }

    IM_LOGI("PWM HAL example: case invalid parameters passed");
    return IM_OK;
}

static error_code_t example_pwm_hal_dump(void)
{
    error_code_t ret;

    ret = hal_pwm_regs_dump(&s_pwm);
    if (ret == IM_ERR_UNSUPPORTED) {
        IM_LOGI("PWM HAL example: register dump skipped (debug helpers disabled)");
        ret = IM_OK;
    } else if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "dump", "hal_pwm_regs_dump");
    }

    ret = hal_pwm_irq_regs_dump(&s_pwm);
    if (ret == IM_ERR_UNSUPPORTED) {
        IM_LOGI("PWM HAL example: IRQ register dump skipped (debug helpers disabled)");
        ret = IM_OK;
    } else if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "dump", "hal_pwm_irq_regs_dump");
    }

    IM_LOGI("PWM HAL example: case register dump passed");
    return IM_OK;
}

static error_code_t example_pwm_hal_soft_reset(void)
{
    hal_pwm_state_t state;
    uint32_t reset;
    uint32_t status;
    uint32_t elapsed_ms = 0U;
    error_code_t ret;

    ret = hal_pwm_soft_reset(&s_pwm);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "soft reset", "hal_pwm_soft_reset");
    }

    ret = hal_pwm_state_get(&s_pwm, &state);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "soft reset", "hal_pwm_state_get");
    }
    ret = example_pwm_hal_expect_u32(state,
                                  HAL_PWM_STATE_RESET,
                                  "state reset");
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_pwm_group_init(&s_pwm, PWM_HAL_EXAMPLE_GROUP, &s_init_config);
    ret = example_pwm_hal_expect_error(ret, IM_ERR_NOT_READY, "group init after reset");
    if (ret != IM_OK) {
        return ret;
    }

    reset = 0U;
    while ((reset == 0U) && (elapsed_ms < PWM_HAL_EXAMPLE_RESET_TIMEOUT_MS)) {
        ret = hal_pwm_get_soft_reset(&s_pwm, &reset);
        if (ret != IM_OK) {
            return example_pwm_hal_log_error(ret, "soft reset", "hal_pwm_get_soft_reset");
        }
        if (reset == 0U) {
            sys_time_delay_ms(1U);
            elapsed_ms++;
        }
    }
    if (reset == 0U) {
        IM_LOGE("PWM HAL example error: step=soft reset ret=timeout");
        return IM_ERR_TIMEOUT;
    }

    ret = hal_pwm_clear_soft_reset_status(&s_pwm);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret,
                                      "soft reset",
                                      "hal_pwm_clear_soft_reset_status");
    }
    ret = hal_pwm_get_soft_reset_status(&s_pwm, &status);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret,
                                      "soft reset",
                                      "hal_pwm_get_soft_reset_status");
    }
    ret = example_pwm_hal_expect_u32(status, 1U, "soft reset status cleared");
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_pwm_init(&s_pwm, PWM);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "soft reset", "hal_pwm_init");
    }
    ret = hal_pwm_state_get(&s_pwm, &state);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "soft reset", "hal_pwm_state_get");
    }
    ret = example_pwm_hal_expect_u32(state,
                                  HAL_PWM_STATE_READY,
                                  "state ready after reinit");
    if (ret != IM_OK) {
        return ret;
    }

    IM_LOGI("PWM HAL example: case soft reset passed");
    return IM_OK;
}

/* Configure both groups and leave the waveforms running for observation. */
static error_code_t example_pwm_hal_output_start(void)
{
    const hal_pwm_init_config_t edge_config = {
        .clk_div = PWM_HAL_EXAMPLE_OUTPUT_CLK_DIV,
        .mode = HAL_PWM_MODE_EDGE_ALIGNED,
        .init_level = HAL_PWM_PH_NH,
        .idle_level = HAL_PWM_PL_NL,
        .param = {
            .period_count = PWM_HAL_EXAMPLE_OUTPUT_PERIOD_COUNT,
            .p_threshold = PWM_HAL_EXAMPLE_OUTPUT_P_THRESHOLD,
            .n_threshold = PWM_HAL_EXAMPLE_OUTPUT_N_THRESHOLD,
            .p_dead_time = 0U,
            .n_dead_time = 0U,
        },
    };
    const hal_pwm_init_config_t center_config = {
        .clk_div = PWM_HAL_EXAMPLE_CENTER_CLK_DIV,
        .mode = HAL_PWM_MODE_CENTER_ALIGNED,
        .init_level = HAL_PWM_PL_NL,
        .idle_level = HAL_PWM_PL_NL,
        .param = {
            .period_count = PWM_HAL_EXAMPLE_CENTER_PERIOD_COUNT,
            .p_threshold = PWM_HAL_EXAMPLE_CENTER_P_THRESHOLD,
            .n_threshold = PWM_HAL_EXAMPLE_CENTER_N_THRESHOLD,
            .p_dead_time = PWM_HAL_EXAMPLE_CENTER_DEAD_TIME,
            .n_dead_time = PWM_HAL_EXAMPLE_CENTER_DEAD_TIME,
        },
    };
    const uint32_t groups = PWM_HAL_EXAMPLE_GROUP |
                            PWM_HAL_EXAMPLE_CENTER_GROUP;
    error_code_t ret;

    ret = hal_pwm_group_init(&s_pwm, PWM_HAL_EXAMPLE_CENTER_GROUP, &center_config);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "output", "hal_pwm_group_init center");
    }
    ret = hal_pwm_group_init(&s_pwm, PWM_HAL_EXAMPLE_GROUP, &edge_config);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "output", "hal_pwm_group_init edge");
    }
    ret = hal_pwm_compare_param_update(&s_pwm, groups);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret,
                                         "output",
                                         "hal_pwm_compare_param_update");
    }
    ret = hal_pwm_enable(&s_pwm, groups);
    if (ret != IM_OK) {
        return example_pwm_hal_log_error(ret, "output", "hal_pwm_enable");
    }
    sys_time_delay_ms(PWM_HAL_EXAMPLE_SETTLE_MS);
    IM_LOGI("PWM HAL example: output running: PWM0/PWM1 center 20 kHz 50%%, "
            "PWM2/PWM3 edge 20 kHz P=50%% N=25%%");
    return IM_OK;
}

static void example_pwm_hal_cleanup(void)
{
    const uint32_t groups = PWM_HAL_EXAMPLE_GROUP |
                            PWM_HAL_EXAMPLE_CENTER_GROUP;

    if (s_pwm.state == HAL_PWM_STATE_READY) {
        hal_pwm_disable(&s_pwm, groups);
    }

    if (s_pwm_clock_enabled) {
        hal_cpm_clk_disable(HAL_CPM_ID_CLK_CGU_PWM);
        hal_cpm_clk_disable(HAL_CPM_ID_GATE_PWM);
        s_pwm_clock_enabled = false;
    }
}

error_code_t example_pwm_hal_run(void)
{
    error_code_t ret;

    IM_LOGI("PWM HAL example: begin");

    ret = example_pwm_hal_clock_setup();
    if (ret == IM_OK) {
        ret = example_pwm_hal_init_and_state();
    }
    if (ret == IM_OK) {
        ret = example_pwm_hal_group_config();
    }
    if (ret == IM_OK) {
        ret = example_pwm_hal_param_updates();
    }
    if (ret == IM_OK) {
        ret = example_pwm_hal_clock_counter_apis();
    }
    if (ret == IM_OK) {
        ret = example_pwm_hal_enable_busy_disable();
    }
    if (ret == IM_OK) {
        ret = example_pwm_hal_event_global_apis();
    }
    if (ret == IM_OK) {
        ret = example_pwm_hal_adc_trigger_apis();
    }
    if (ret == IM_OK) {
        ret = example_pwm_hal_fail_apis();
    }
    if (ret == IM_OK) {
        ret = example_pwm_hal_update_irq_apis();
    }
    if (ret == IM_OK) {
        ret = example_pwm_hal_invalid_params();
    }
    if (ret == IM_OK) {
        ret = example_pwm_hal_dump();
    }
    if (ret == IM_OK) {
        ret = example_pwm_hal_soft_reset();
    }

    if (ret != IM_OK) {
        example_pwm_hal_cleanup();
        return ret;
    }

    ret = example_pwm_hal_output_start();
    if (ret != IM_OK) {
        example_pwm_hal_cleanup();
        return ret;
    }

    IM_LOGI("PWM HAL example: all cases passed");
    return IM_OK;
}
