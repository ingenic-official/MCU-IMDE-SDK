#include "im_pwm.h"

#include "hal_gpio.h"
#include "im_log.h"
#include "thread.h"

#include <stdint.h>

#define EXAMPLE_IM_PWM_INITIAL_FREQUENCY_HZ    10000U
#define EXAMPLE_IM_PWM_UPDATED_FREQUENCY_HZ    20000U
#define EXAMPLE_IM_PWM_RUN_TIME_MS             20U
#define EXAMPLE_IM_PWM_WAVEFORM_TIME_MS        60000U

/* This test targets the S107 chip. */
#define EXAMPLE_IM_PWM_P_CHANNEL               IM_PWM_CHANNEL_PWM2
#define EXAMPLE_IM_PWM_N_CHANNEL               IM_PWM_CHANNEL_PWM3

static error_code_t pwm_example_check_ok(const char *func_name,
                                         error_code_t ret)
{
    if (ret != IM_OK) {
        IM_LOGE("PWM MID example: %s failed ret=%d",
                func_name,
                (int)ret);
        return ret;
    }
    return IM_OK;
}

static error_code_t pwm_example_check_fail(const char *func_name,
                                           error_code_t ret)
{
    if (ret == IM_OK) {
        IM_LOGE("PWM MID example: %s faild ret=%d",
                func_name,
                (int)ret);
        return IM_ERR_IO;
    }

    IM_LOGI("PWM MID example: %s rejected ret=%d",
            func_name,
            (int)ret);
    return IM_OK;
}

static error_code_t pwm_example_verify_config(im_pwm_channel_t channel,
                                              uint32_t requested_frequency_hz,
                                              uint8_t expected_duty_percent)
{
    im_pwm_channel_config_t config;
    error_code_t ret;

    ret = im_pwm_channel_get_config(channel, &config);
    if (ret != IM_OK) {
        IM_LOGE("PWM MID example:failed in im_pwm_channel_get_config ret=%d",(int)ret);
        return ret;
    }

    if ((config.frequency_hz == 0U) ||
        (config.frequency_hz > requested_frequency_hz) ||
        (config.duty_percent != expected_duty_percent)) {
        IM_LOGE(" expected_frequency<=%u expected_duty=%u actual_frequency=%u"
                " actual_duty=%u",
                (unsigned int)requested_frequency_hz,
                (unsigned int)expected_duty_percent,
                (unsigned int)config.frequency_hz,
                (unsigned int)config.duty_percent);
        return IM_ERR_IO;
    }

    return IM_OK;
}

static error_code_t pwm_example_not_ready_run(void)
{
    im_pwm_channel_config_t config = {
        .frequency_hz = EXAMPLE_IM_PWM_INITIAL_FREQUENCY_HZ,
        .duty_percent = 50U,
    };
    error_code_t ret;

    IM_LOGI("PWM MID example: not-ready checks begin");

    ret = pwm_example_check_fail("im_pwm_channel_get_config",
                                 im_pwm_channel_get_config(EXAMPLE_IM_PWM_P_CHANNEL,
                                                           &config));
    if (ret != IM_OK) {
        return ret;
    }
    ret = pwm_example_check_fail("im_pwm_channel_configure",
                                 im_pwm_channel_configure(EXAMPLE_IM_PWM_P_CHANNEL,
                                                          &config));
    if (ret != IM_OK) {
        return ret;
    }
    ret = pwm_example_check_fail("im_pwm_channel_enable",
                                  im_pwm_channel_enable(EXAMPLE_IM_PWM_P_CHANNEL));
    if (ret != IM_OK) {
        return ret;
    }
    return IM_OK;
}

static error_code_t pwm_example_invalid_param_run(void)
{
    im_pwm_channel_config_t config = {
        .frequency_hz = EXAMPLE_IM_PWM_INITIAL_FREQUENCY_HZ,
        .duty_percent = 50U,
    };
    error_code_t ret;

    IM_LOGI("PWM MID example: invalid-parameter checks begin");

    config.frequency_hz = 0U;
    ret = pwm_example_check_fail("im_pwm_channel_configure",
                                 im_pwm_channel_configure(EXAMPLE_IM_PWM_P_CHANNEL,
                                                          &config));
    if (ret != IM_OK) {
        return ret;
    }

    config.frequency_hz = EXAMPLE_IM_PWM_INITIAL_FREQUENCY_HZ;
    config.duty_percent = IM_PWM_DUTY_PERCENT_MAX + 1U;
    ret = pwm_example_check_fail("im_pwm_channel_configure",
                                 im_pwm_channel_configure(EXAMPLE_IM_PWM_P_CHANNEL,
                                                          &config));
    if (ret != IM_OK) {
        return ret;
    }

    ret = pwm_example_check_fail("im_pwm_channel_configure",
                                 im_pwm_channel_configure(EXAMPLE_IM_PWM_P_CHANNEL,
                                                          NULL));
    if (ret != IM_OK) {
        return ret;
    }
    ret = pwm_example_check_fail("im_pwm_channel_get_config",
                                 im_pwm_channel_get_config(EXAMPLE_IM_PWM_P_CHANNEL,
                                                           NULL));
    if (ret != IM_OK) {
        return ret;
    }
    ret = pwm_example_check_fail("im_pwm_channel_frequency_update",
                                 im_pwm_channel_frequency_update(EXAMPLE_IM_PWM_P_CHANNEL,
                                                                  0U));
    if (ret != IM_OK) {
        return ret;
    }
    ret = pwm_example_check_fail("im_pwm_channel_duty_update",
                                 im_pwm_channel_duty_update(EXAMPLE_IM_PWM_P_CHANNEL,
                                                            IM_PWM_DUTY_PERCENT_MAX + 1U));
    if (ret != IM_OK) {
        return ret;
    }
    ret = pwm_example_check_fail("im_pwm_channel_enable",
                                  im_pwm_channel_enable(IM_PWM_CHANNEL_COUNT));
    return ret;
}

static error_code_t pwm_example_group_run(void)
{
    const im_pwm_channel_config_t p_config = {
        .frequency_hz = EXAMPLE_IM_PWM_INITIAL_FREQUENCY_HZ,
        .duty_percent = 25U,
    };
    const im_pwm_channel_config_t n_config = {
        .frequency_hz = EXAMPLE_IM_PWM_INITIAL_FREQUENCY_HZ,
        .duty_percent = 75U,
    };
    error_code_t ret;

    IM_LOGI("PWM MID example: group 1 configure begin");

    ret = pwm_example_check_ok( "im_pwm_channel_configure",
                               im_pwm_channel_configure(EXAMPLE_IM_PWM_P_CHANNEL,
                                                        &p_config));
    if (ret != IM_OK) {
        return ret;
    }
    ret = pwm_example_check_ok("im_pwm_channel_configure",
                               im_pwm_channel_configure(EXAMPLE_IM_PWM_N_CHANNEL,
                                                        &n_config));
    if (ret != IM_OK) {
        return ret;
    }
    ret = pwm_example_verify_config(EXAMPLE_IM_PWM_P_CHANNEL,
                                    EXAMPLE_IM_PWM_INITIAL_FREQUENCY_HZ,
                                    25U);
    if (ret != IM_OK) {
        return ret;
    }
    ret = pwm_example_verify_config(EXAMPLE_IM_PWM_N_CHANNEL,
                                    EXAMPLE_IM_PWM_INITIAL_FREQUENCY_HZ,
                                    75U);
    if (ret != IM_OK) {
        return ret;
    }

    ret = pwm_example_check_ok("im_pwm_channel_duty_update",
                               im_pwm_channel_duty_update(EXAMPLE_IM_PWM_P_CHANNEL, 50U));
    if (ret != IM_OK) {
        return ret;
    }
    ret = pwm_example_verify_config(EXAMPLE_IM_PWM_P_CHANNEL,
                                    EXAMPLE_IM_PWM_INITIAL_FREQUENCY_HZ,
                                    50U);
    if (ret != IM_OK) {
        return ret;
    }
    ret = pwm_example_verify_config(EXAMPLE_IM_PWM_N_CHANNEL,
                                    EXAMPLE_IM_PWM_INITIAL_FREQUENCY_HZ,
                                    75U);
    if (ret != IM_OK) {
        return ret;
    }
    ret = pwm_example_check_ok("im_pwm_channel_frequency_update",
                               im_pwm_channel_frequency_update(EXAMPLE_IM_PWM_P_CHANNEL,
                                                EXAMPLE_IM_PWM_UPDATED_FREQUENCY_HZ));
    if (ret != IM_OK) {
        return ret;
    }
    ret = pwm_example_verify_config(EXAMPLE_IM_PWM_P_CHANNEL,
                                    EXAMPLE_IM_PWM_UPDATED_FREQUENCY_HZ,
                                    50U);
    if (ret != IM_OK) {
        return ret;
    }
    return pwm_example_verify_config(EXAMPLE_IM_PWM_N_CHANNEL,
                                     EXAMPLE_IM_PWM_UPDATED_FREQUENCY_HZ,
                                     75U);
}

static error_code_t pwm_example_group_boundary_run(void)
{
    const im_pwm_channel_config_t pwm2_config = {
        .frequency_hz = EXAMPLE_IM_PWM_INITIAL_FREQUENCY_HZ,
        .duty_percent = 0U,
    };
    const im_pwm_channel_config_t pwm3_config = {
        .frequency_hz = EXAMPLE_IM_PWM_INITIAL_FREQUENCY_HZ,
        .duty_percent = 100U,
    };
    im_pwm_channel_config_t other_config;
    error_code_t ret;

    IM_LOGI("PWM MID example: group 1 boundary begin");

    ret = pwm_example_check_ok("im_pwm_channel_configure",
                               im_pwm_channel_configure(EXAMPLE_IM_PWM_P_CHANNEL,
                                                        &pwm2_config));
    if (ret != IM_OK) {
        return ret;
    }
    ret = pwm_example_check_ok("im_pwm_channel_configure",
                               im_pwm_channel_configure(EXAMPLE_IM_PWM_N_CHANNEL,
                                                        &pwm3_config));
    if (ret != IM_OK) {
        return ret;
    }
    ret = pwm_example_verify_config(EXAMPLE_IM_PWM_P_CHANNEL,
                                    EXAMPLE_IM_PWM_INITIAL_FREQUENCY_HZ,
                                    0U);
    if (ret != IM_OK) {
        return ret;
    }
    ret = pwm_example_verify_config(EXAMPLE_IM_PWM_N_CHANNEL,
                                    EXAMPLE_IM_PWM_INITIAL_FREQUENCY_HZ,
                                    100U);
    if (ret != IM_OK) {
        return ret;
    }
    /* Verify that group1 configuration does not affect other groups:
     * group0 is never configured and must still report not-ready. */
    ret = pwm_example_check_fail("im_pwm_channel_get_config",
                                 im_pwm_channel_get_config(IM_PWM_CHANNEL_PWM0,
                                                           &other_config));
    if (ret != IM_OK) {
        return ret;
    }
    ret = pwm_example_check_ok("im_pwm_channel_enable",
                               im_pwm_channel_enable(EXAMPLE_IM_PWM_P_CHANNEL));
    if (ret != IM_OK) {
        return ret;
    }
    os_msleep(EXAMPLE_IM_PWM_RUN_TIME_MS);
    return pwm_example_check_ok("im_pwm_channel_disable",
                                im_pwm_channel_disable(EXAMPLE_IM_PWM_P_CHANNEL));
}

static error_code_t pwm_example_group_enable_run(void)
{
    const im_pwm_channel_config_t before_config = {
        .frequency_hz = EXAMPLE_IM_PWM_INITIAL_FREQUENCY_HZ,
        .duty_percent = 25U,
    };
    const im_pwm_channel_config_t after_config = {
        .frequency_hz = EXAMPLE_IM_PWM_INITIAL_FREQUENCY_HZ,
        .duty_percent = 75U,
    };
    error_code_t ret;

    IM_LOGI("PWM MID example: group 1 enable begin");

    ret = im_pwm_channel_configure(EXAMPLE_IM_PWM_P_CHANNEL, &before_config);
    if (ret != IM_OK) {
        return ret;
    }
    /* Enabling or disabling either channel enables or disables both
     * P/N outputs in the same group. */
    ret = im_pwm_channel_enable(EXAMPLE_IM_PWM_P_CHANNEL);
    if (ret != IM_OK) {
        return ret;
    }
    /* Group enable takes effect asynchronously; allow time before reconfiguring. */
    os_msleep(EXAMPLE_IM_PWM_RUN_TIME_MS);
    ret = pwm_example_check_fail("im_pwm_channel_configure",
                                im_pwm_channel_configure(EXAMPLE_IM_PWM_P_CHANNEL, &after_config));
    if (ret != IM_OK) {
        return ret;
    }
    ret = pwm_example_check_fail("im_pwm_channel_frequency_update",
                                im_pwm_channel_frequency_update(EXAMPLE_IM_PWM_P_CHANNEL,
                                          EXAMPLE_IM_PWM_INITIAL_FREQUENCY_HZ));
    if (ret != IM_OK) {
        return ret;
    }
    ret = im_pwm_channel_disable(EXAMPLE_IM_PWM_P_CHANNEL);
    if (ret != IM_OK) {
        return ret;
    }
    /* Group disable takes effect asynchronously; allow time before reconfiguring. */
    os_msleep(EXAMPLE_IM_PWM_RUN_TIME_MS);

    ret = im_pwm_channel_configure(EXAMPLE_IM_PWM_P_CHANNEL, &after_config);
    if (ret != IM_OK) {
        return ret;
    }
    ret = im_pwm_channel_frequency_update(EXAMPLE_IM_PWM_P_CHANNEL,
                                          EXAMPLE_IM_PWM_UPDATED_FREQUENCY_HZ);
    if (ret != IM_OK) {
        return ret;
    }

    return im_pwm_channel_disable(EXAMPLE_IM_PWM_P_CHANNEL);
}

static error_code_t pwm_example_waveform_run(void)
{
    const im_pwm_channel_config_t p_config = {
        .frequency_hz = EXAMPLE_IM_PWM_UPDATED_FREQUENCY_HZ,
        .duty_percent = 90U,
    };
    const im_pwm_channel_config_t n_config = {
        .frequency_hz = EXAMPLE_IM_PWM_UPDATED_FREQUENCY_HZ,
        .duty_percent = 20U,
    };
    error_code_t ret;

    IM_LOGI("PWM MID example: waveform observation begin");
    ret = im_pwm_init();
    if(ret != IM_OK) {
        return ret;
    }
    ret = im_pwm_channel_configure(EXAMPLE_IM_PWM_P_CHANNEL, &p_config);
    if(ret != IM_OK) {
        return ret;
    }
    ret = im_pwm_channel_configure(EXAMPLE_IM_PWM_N_CHANNEL, &n_config);
    if(ret != IM_OK) {
        return ret;
    }
    ret = im_pwm_channel_enable(EXAMPLE_IM_PWM_P_CHANNEL);
    if(ret != IM_OK) {
        return ret;
    }
    os_msleep(EXAMPLE_IM_PWM_WAVEFORM_TIME_MS);

    ret = im_pwm_channel_disable(EXAMPLE_IM_PWM_P_CHANNEL);
    if(ret != IM_OK) {
        return ret;
    }
    os_msleep(EXAMPLE_IM_PWM_RUN_TIME_MS);
    ret = im_pwm_channel_frequency_update(EXAMPLE_IM_PWM_P_CHANNEL,
                                    EXAMPLE_IM_PWM_INITIAL_FREQUENCY_HZ);
    if(ret != IM_OK) {
        return ret;
    }
    ret = im_pwm_channel_enable(EXAMPLE_IM_PWM_P_CHANNEL);
    if(ret != IM_OK) {
        return ret;
    }
    os_msleep(EXAMPLE_IM_PWM_WAVEFORM_TIME_MS);

    ret = im_pwm_channel_disable(EXAMPLE_IM_PWM_P_CHANNEL);
    if(ret != IM_OK) {
        return ret;
    }
    os_msleep(EXAMPLE_IM_PWM_RUN_TIME_MS);
    ret = im_pwm_channel_configure(EXAMPLE_IM_PWM_N_CHANNEL,&p_config);
    if(ret != IM_OK) {
        return ret;
    }
    ret = im_pwm_channel_enable(EXAMPLE_IM_PWM_P_CHANNEL);

    if(ret != IM_OK) {
        return ret;
    }
    os_msleep(EXAMPLE_IM_PWM_WAVEFORM_TIME_MS);

    ret = im_pwm_channel_duty_update(EXAMPLE_IM_PWM_P_CHANNEL,50U);
    if(ret != IM_OK) {
        return ret;
    }
    os_msleep(EXAMPLE_IM_PWM_WAVEFORM_TIME_MS);

    ret = im_pwm_channel_disable(EXAMPLE_IM_PWM_P_CHANNEL);
    if(ret != IM_OK) {
        return ret;
    }

    return IM_OK;
}

static error_code_t pwm_example_run(void)
{
    error_code_t deinit_ret;
    error_code_t ret;

    IM_LOGI("PWM MID example_run: begin");

    ret = pwm_example_not_ready_run();
    if (ret != IM_OK) {
        return ret;
    }
    ret = pwm_example_check_ok("im_pwm_init", im_pwm_init());
    if (ret != IM_OK) {
        return ret;
    }
    ret = pwm_example_invalid_param_run();
    if (ret == IM_OK) {
        ret = pwm_example_group_run();
    }
    if (ret == IM_OK) {
        ret = pwm_example_group_boundary_run();
    }
    if (ret == IM_OK) {
        ret = pwm_example_group_enable_run();
    }
    deinit_ret = pwm_example_check_ok("im_pwm_deinit", im_pwm_deinit());
    if ((ret == IM_OK) && (deinit_ret != IM_OK)) {
        ret = deinit_ret;
    }
    if (ret != IM_OK) {
        return ret;
    }
    ret = pwm_example_waveform_run();
    if (ret == IM_OK) {
        IM_LOGI("PWM MID example: done");
    }
    im_pwm_deinit();
    return ret;
}

int main(void)
{
    error_code_t ret;

    IM_LOGI("PWM MID example: begin");

    ret = pwm_example_run();
    if (ret != IM_OK) {
        IM_LOGE("PWM MID example: exit ret=%d", (int)ret);
    }
    return (int)ret;
}
