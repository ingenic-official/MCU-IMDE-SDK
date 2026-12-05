#include <stdbool.h>
#include <stdint.h>

#include "hal_cpm.h"
#include "im_error.h"
#include "im_log.h"
#include "im_time.h"
#include "ll_pwm.h"
#include "pwm_regs.h"

/*
 * LL PWM dual-group example.
 *
 * This example drives the PWM registers directly without the PWM HAL:
 * - group0 (PWM0/PWM1): center-aligned, 20 kHz, 50% complementary,
 *   dead time 2 counts;
 * - group1 (PWM2/PWM3): edge-aligned, 20 kHz, P=50%, N=25%.
 *
 * Both groups keep running after the function returns. The output remains
 * active until the caller disables the counters or resets the PWM module.
 *
 * Board prerequisites before running this example:
 * - the board pinmux maps PWM0/PWM1 to PA27/PA28 and PWM2/PWM3 to PA23/PA24;
 * - the SDK time base is initialized before calling this example;
 * - the PWM CPM gate and module clock are configured by this example.
 */

#define EXAMPLE_PWM_GROUP0_INDEX               (0U)
#define EXAMPLE_PWM_GROUP1_INDEX               (1U)
#define EXAMPLE_PWM_GROUP0_MASK                (1UL << EXAMPLE_PWM_GROUP0_INDEX)
#define EXAMPLE_PWM_GROUP1_MASK                (1UL << EXAMPLE_PWM_GROUP1_INDEX)
#define EXAMPLE_PWM_GROUP_MASK                 (EXAMPLE_PWM_GROUP0_MASK | \
                                                EXAMPLE_PWM_GROUP1_MASK)

#define EXAMPLE_PWM_SOURCE_CLOCK_HZ            (200U * 1000U * 1000U)
#define EXAMPLE_PWM_CLK_DIV                    (0U)
#define EXAMPLE_PWM_PERIOD_COUNT               (5000U)
#define EXAMPLE_PWM_EDGE_P_THRESHOLD           (5000U)
#define EXAMPLE_PWM_EDGE_N_THRESHOLD           (2500U)
#define EXAMPLE_PWM_CENTER_P_THRESHOLD         (2500U)
#define EXAMPLE_PWM_CENTER_N_THRESHOLD         (7500U)
#define EXAMPLE_PWM_CENTER_DEAD_TIME           (2U)
#define EXAMPLE_PWM_START_DELAY_MS             (20U)

/* WMODE encoding: 0 = edge-aligned, 1 = center-aligned complementary. */
#define EXAMPLE_PWM_MODE_EDGE_ALIGNED          (0U)
#define EXAMPLE_PWM_MODE_CENTER_ALIGNED        (1U)
/* P/N level encoding: 0 = both low, 3 = both high. */
#define EXAMPLE_PWM_LEVEL_PL_NL                (0U)
#define EXAMPLE_PWM_LEVEL_PH_NH                (3U)

static bool s_example_pwm_clock_enabled;

static error_code_t example_pwm_log_error(error_code_t ret, const char *step)
{
    if (ret != IM_OK) {
        IM_LOGE("PWM LL example: %s failed, ret=%d", step, (int)ret);
    }

    return ret;
}

static error_code_t example_pwm_expect(bool condition, const char *step)
{
    if (!condition) {
        IM_LOGE("PWM LL example: %s check failed", step);
        return IM_ERR_IO;
    }

    return IM_OK;
}

static void example_pwm_clock_close(void)
{
    if (!s_example_pwm_clock_enabled) {
        return;
    }

    hal_cpm_clk_disable(HAL_CPM_ID_CLK_CGU_PWM);
    hal_cpm_clk_disable(HAL_CPM_ID_GATE_PWM);
    s_example_pwm_clock_enabled = false;
}

static error_code_t example_pwm_clock_setup(void)
{
    error_code_t ret;
    uint32_t rate_hz = 0U;

    ret = hal_cpm_clk_enable(HAL_CPM_ID_GATE_PWM);
    if (ret != IM_OK) {
        return example_pwm_log_error(ret, "enable PWM gate");
    }
    s_example_pwm_clock_enabled = true;

    ret = hal_cpm_clk_enable(HAL_CPM_ID_CLK_CGU_PWM);
    if (ret != IM_OK) {
        example_pwm_clock_close();
        return example_pwm_log_error(ret, "enable PWM CGU clock");
    }

    ret = hal_cpm_clk_set_rate_hz(HAL_CPM_ID_CLK_CGU_PWM,
                                  EXAMPLE_PWM_SOURCE_CLOCK_HZ);
    if (ret != IM_OK) {
        example_pwm_clock_close();
        return example_pwm_log_error(ret, "set PWM module clock");
    }

    ret = hal_cpm_clk_get_rate_hz(HAL_CPM_ID_CLK_CGU_PWM, &rate_hz);
    if (ret != IM_OK) {
        example_pwm_clock_close();
        return example_pwm_log_error(ret, "get PWM module clock");
    }

    IM_LOGI("PWM LL example: source clock=%u Hz", (unsigned int)rate_hz);
    return IM_OK;
}

static void example_pwm_stop_output(void)
{
    ll_pwm_clk_disable(PWM, EXAMPLE_PWM_GROUP_MASK);
    ll_pwm_clk_update(PWM);
}

static void example_pwm_configure_group0(void)
{
    ll_pwm_set_clk_div(PWM, EXAMPLE_PWM_GROUP0_INDEX, EXAMPLE_PWM_CLK_DIV);
    ll_pwm_set_wave_mode(PWM,
                         EXAMPLE_PWM_GROUP0_INDEX,
                         EXAMPLE_PWM_MODE_CENTER_ALIGNED);
    ll_pwm_set_init_level(PWM,
                          EXAMPLE_PWM_GROUP0_INDEX,
                          EXAMPLE_PWM_LEVEL_PL_NL);
    ll_pwm_set_idle_level(PWM,
                          EXAMPLE_PWM_GROUP0_INDEX,
                          EXAMPLE_PWM_LEVEL_PL_NL);
    ll_pwm_set_period_count(PWM,
                            EXAMPLE_PWM_GROUP0_INDEX,
                            EXAMPLE_PWM_PERIOD_COUNT);
    ll_pwm_set_pn_threshold(PWM,
                            EXAMPLE_PWM_GROUP0_INDEX,
                            EXAMPLE_PWM_CENTER_P_THRESHOLD,
                            EXAMPLE_PWM_CENTER_N_THRESHOLD);
    ll_pwm_set_pn_dead_time(PWM,
                            EXAMPLE_PWM_GROUP0_INDEX,
                            EXAMPLE_PWM_CENTER_DEAD_TIME,
                            EXAMPLE_PWM_CENTER_DEAD_TIME);
}

static void example_pwm_configure_group1(void)
{
    ll_pwm_set_clk_div(PWM, EXAMPLE_PWM_GROUP1_INDEX, EXAMPLE_PWM_CLK_DIV);
    ll_pwm_set_wave_mode(PWM,
                         EXAMPLE_PWM_GROUP1_INDEX,
                         EXAMPLE_PWM_MODE_EDGE_ALIGNED);
    ll_pwm_set_init_level(PWM,
                          EXAMPLE_PWM_GROUP1_INDEX,
                          EXAMPLE_PWM_LEVEL_PH_NH);
    ll_pwm_set_idle_level(PWM,
                          EXAMPLE_PWM_GROUP1_INDEX,
                          EXAMPLE_PWM_LEVEL_PL_NL);
    ll_pwm_set_period_count(PWM,
                            EXAMPLE_PWM_GROUP1_INDEX,
                            EXAMPLE_PWM_PERIOD_COUNT);
    ll_pwm_set_pn_threshold(PWM,
                            EXAMPLE_PWM_GROUP1_INDEX,
                            EXAMPLE_PWM_EDGE_P_THRESHOLD,
                            EXAMPLE_PWM_EDGE_N_THRESHOLD);
    ll_pwm_set_pn_dead_time(PWM, EXAMPLE_PWM_GROUP1_INDEX, 0U, 0U);
}

static error_code_t example_pwm_check_group0(void)
{
    error_code_t ret;

    ret = example_pwm_expect(ll_pwm_get_clk_div(PWM, EXAMPLE_PWM_GROUP0_INDEX) ==
                             EXAMPLE_PWM_CLK_DIV,
                             "group0 clock divider");
    if (ret != IM_OK) {
        return ret;
    }
    ret = example_pwm_expect(ll_pwm_get_wave_mode(PWM, EXAMPLE_PWM_GROUP0_INDEX) ==
                             EXAMPLE_PWM_MODE_CENTER_ALIGNED,
                             "group0 wave mode");
    if (ret != IM_OK) {
        return ret;
    }
    ret = example_pwm_expect(ll_pwm_get_init_level(PWM, EXAMPLE_PWM_GROUP0_INDEX) ==
                             EXAMPLE_PWM_LEVEL_PL_NL,
                             "group0 init level");
    if (ret != IM_OK) {
        return ret;
    }
    ret = example_pwm_expect(ll_pwm_get_idle_level(PWM, EXAMPLE_PWM_GROUP0_INDEX) ==
                             EXAMPLE_PWM_LEVEL_PL_NL,
                             "group0 idle level");
    if (ret != IM_OK) {
        return ret;
    }
    ret = example_pwm_expect(ll_pwm_get_period_count(PWM, EXAMPLE_PWM_GROUP0_INDEX) ==
                             EXAMPLE_PWM_PERIOD_COUNT,
                             "group0 period");
    if (ret != IM_OK) {
        return ret;
    }
    ret = example_pwm_expect(ll_pwm_get_p_threshold(PWM, EXAMPLE_PWM_GROUP0_INDEX) ==
                             EXAMPLE_PWM_CENTER_P_THRESHOLD,
                             "group0 P threshold");
    if (ret != IM_OK) {
        return ret;
    }
    ret = example_pwm_expect(ll_pwm_get_n_threshold(PWM, EXAMPLE_PWM_GROUP0_INDEX) ==
                             EXAMPLE_PWM_CENTER_N_THRESHOLD,
                             "group0 N threshold");
    if (ret != IM_OK) {
        return ret;
    }
    ret = example_pwm_expect(ll_pwm_get_p_dead_time(PWM, EXAMPLE_PWM_GROUP0_INDEX) ==
                             EXAMPLE_PWM_CENTER_DEAD_TIME,
                             "group0 P dead time");
    if (ret != IM_OK) {
        return ret;
    }

    return example_pwm_expect(ll_pwm_get_n_dead_time(PWM, EXAMPLE_PWM_GROUP0_INDEX) ==
                              EXAMPLE_PWM_CENTER_DEAD_TIME,
                              "group0 N dead time");
}

static error_code_t example_pwm_check_group1(void)
{
    error_code_t ret;

    ret = example_pwm_expect(ll_pwm_get_clk_div(PWM, EXAMPLE_PWM_GROUP1_INDEX) ==
                             EXAMPLE_PWM_CLK_DIV,
                             "group1 clock divider");
    if (ret != IM_OK) {
        return ret;
    }
    ret = example_pwm_expect(ll_pwm_get_wave_mode(PWM, EXAMPLE_PWM_GROUP1_INDEX) ==
                             EXAMPLE_PWM_MODE_EDGE_ALIGNED,
                             "group1 wave mode");
    if (ret != IM_OK) {
        return ret;
    }
    ret = example_pwm_expect(ll_pwm_get_init_level(PWM, EXAMPLE_PWM_GROUP1_INDEX) ==
                             EXAMPLE_PWM_LEVEL_PH_NH,
                             "group1 init level");
    if (ret != IM_OK) {
        return ret;
    }
    ret = example_pwm_expect(ll_pwm_get_idle_level(PWM, EXAMPLE_PWM_GROUP1_INDEX) ==
                             EXAMPLE_PWM_LEVEL_PL_NL,
                             "group1 idle level");
    if (ret != IM_OK) {
        return ret;
    }
    ret = example_pwm_expect(ll_pwm_get_period_count(PWM, EXAMPLE_PWM_GROUP1_INDEX) ==
                             EXAMPLE_PWM_PERIOD_COUNT,
                             "group1 period");
    if (ret != IM_OK) {
        return ret;
    }
    ret = example_pwm_expect(ll_pwm_get_p_threshold(PWM, EXAMPLE_PWM_GROUP1_INDEX) ==
                             EXAMPLE_PWM_EDGE_P_THRESHOLD,
                             "group1 P threshold");
    if (ret != IM_OK) {
        return ret;
    }
    ret = example_pwm_expect(ll_pwm_get_n_threshold(PWM, EXAMPLE_PWM_GROUP1_INDEX) ==
                             EXAMPLE_PWM_EDGE_N_THRESHOLD,
                             "group1 N threshold");
    if (ret != IM_OK) {
        return ret;
    }
    ret = example_pwm_expect(ll_pwm_get_p_dead_time(PWM, EXAMPLE_PWM_GROUP1_INDEX) == 0U,
                             "group1 P dead time");
    if (ret != IM_OK) {
        return ret;
    }

    return example_pwm_expect(ll_pwm_get_n_dead_time(PWM, EXAMPLE_PWM_GROUP1_INDEX) == 0U,
                              "group1 N dead time");
}

static error_code_t example_pwm_check_running(void)
{
    error_code_t ret;

    ret = example_pwm_expect(ll_pwm_is_clk_enabled(PWM, EXAMPLE_PWM_GROUP0_INDEX),
                             "group0 clock enabled");
    if (ret != IM_OK) {
        return ret;
    }
    ret = example_pwm_expect(ll_pwm_is_clk_enabled(PWM, EXAMPLE_PWM_GROUP1_INDEX),
                             "group1 clock enabled");
    if (ret != IM_OK) {
        return ret;
    }
    ret = example_pwm_expect(ll_pwm_is_counter_enabled(PWM, EXAMPLE_PWM_GROUP0_INDEX),
                             "group0 counter enabled");
    if (ret != IM_OK) {
        return ret;
    }
    ret = example_pwm_expect(ll_pwm_is_counter_enabled(PWM, EXAMPLE_PWM_GROUP1_INDEX),
                             "group1 counter enabled");
    if (ret != IM_OK) {
        return ret;
    }
    ret = example_pwm_expect(ll_pwm_is_counter_working(PWM, EXAMPLE_PWM_GROUP0_INDEX),
                             "group0 counter working");
    if (ret != IM_OK) {
        return ret;
    }

    return example_pwm_expect(ll_pwm_is_counter_working(PWM, EXAMPLE_PWM_GROUP1_INDEX),
                              "group1 counter working");
}

error_code_t example_pwm_ll_run(void)
{
    error_code_t ret;

    IM_LOGI("PWM LL example: begin");

    ret = example_pwm_clock_setup();
    if (ret != IM_OK) {
        return ret;
    }

    example_pwm_stop_output();
    example_pwm_configure_group0();
    example_pwm_configure_group1();
    ll_pwm_clk_enable(PWM, EXAMPLE_PWM_GROUP_MASK);
    ll_pwm_clk_update(PWM);
    sys_time_delay_ms(EXAMPLE_PWM_START_DELAY_MS);

    ret = example_pwm_check_group0();
    if (ret == IM_OK) {
        ret = example_pwm_check_group1();
    }
    if (ret == IM_OK) {
        ret = example_pwm_check_running();
    }
    if (ret != IM_OK) {
        example_pwm_stop_output();
        example_pwm_clock_close();
        return ret;
    }

    IM_LOGI("PWM LL example: counters=%u/%u",
            (unsigned int)ll_pwm_get_counter(PWM, EXAMPLE_PWM_GROUP0_INDEX),
            (unsigned int)ll_pwm_get_counter(PWM, EXAMPLE_PWM_GROUP1_INDEX));
    IM_LOGI("PWM LL example: running: PWM0/PWM1 center 20 kHz 50%%, "
            "PWM2/PWM3 edge 20 kHz P=50%% N=25%%");
    return IM_OK;
}
