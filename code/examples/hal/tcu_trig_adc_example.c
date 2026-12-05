#include <stdint.h>

#include "hal_adc.h"
#include "../resource/adc_voltage.h"
#include "hal_cpm.h"
#include "hal_gpio.h"
#include "hal_tcu.h"
#include "im_log.h"

/*
 * HAL TCU trigger ADC example.
 *
 * Board prerequisites before running this example:
 * - Configure/connect a valid analog signal to the selected ADC channel.
 * - Initialize the SDK systick time base before calling this example.
 *
 * This example enables the TCU and ADC0/ADC1 module clocks through CPM and sets
 * both ADC module clocks to 30 MHz before starting a conversion.
 *
 * Hardware trigger routing:
 * - ADC side selects HAL_ADC_TRIGGER_TCU on SEQ1.
 * - TCU channel 0 HALF compare output triggers ADC0.
 * - TCU channel 0 FULL compare output triggers ADC1.
 *
 * This file provides two independent examples:
 * - example_tcu_trig_adc0_run(): only enables ADC0 trigger from HALF.
 * - example_tcu_trig_adc1_run(): only enables ADC1 trigger from FULL.
 */

#define EXAMPLE_TCU_TRIG_ADC_CHANNEL_COUNT      (1U)
#define EXAMPLE_TCU_TRIG_ADC_CLK_DIV            (0x2U)
#define EXAMPLE_TCU_TRIG_ADC_DELAY_CLK_DIV      (0U)
#define EXAMPLE_TCU_TRIG_ADC_SOC_EXTRA_CYCLE    (0U)
#define EXAMPLE_TCU_TRIG_ADC_TIMEOUT_US         (6000000U)
#define EXAMPLE_TCU_TRIG_ADC_CLOCK_HZ           (30U * 1000U * 1000U)

#define EXAMPLE_TCU_TRIG_PERIOD_SECONDS         (5U)
#define EXAMPLE_TCU_TRIG_EXTAL_DIVIDER          (2000U)
#define EXAMPLE_TCU_TRIG_PRESCALER              HAL_TCU_PRESCALER_DIV_TO_TPRE(EXAMPLE_TCU_TRIG_EXTAL_DIVIDER)
#define EXAMPLE_TCU_TRIG_TICK_HZ                (EXTAL_CLOCK_HZ / EXAMPLE_TCU_TRIG_EXTAL_DIVIDER)
#define EXAMPLE_TCU_TRIG_COMPARE_VALUE          (EXAMPLE_TCU_TRIG_TICK_HZ * \
                                                 EXAMPLE_TCU_TRIG_PERIOD_SECONDS)
#define EXAMPLE_TCU_TRIG_SAMPLE_COUNT           (3U)

typedef struct {
    adc_regs_t *adcx;
    const char *name;
    uint8_t adc_channel;
    uint8_t adc0_trigger_enable;
    uint8_t adc1_trigger_enable;
} example_adc_target_t;

static const example_adc_target_t s_example_adc0_target = {
    ADC0,
    "ADC0",
    2U,
    1U,
    0U,
};

static const example_adc_target_t s_example_adc1_target = {
    ADC1,
    "ADC1",
    3U,
    0U,
    1U,
};

static error_code_t example_check_ret(error_code_t ret, const char *step)
{
    if (ret != IM_OK) {
        IM_LOGE("HAL TCU trigger ADC example: %s failed, ret=%d", step, (int)ret);
    }

    return ret;
}

static void example_clock_deinit(void)
{
    hal_cpm_clk_disable(HAL_CPM_ID_CLK_CGU_SADC0);
    hal_cpm_clk_disable(HAL_CPM_ID_GATE_SADC0);
    hal_cpm_clk_disable(HAL_CPM_ID_CLK_CGU_SADC1);
    hal_cpm_clk_disable(HAL_CPM_ID_GATE_SADC1);
    hal_cpm_clk_disable(HAL_CPM_ID_GATE_TCU);
}

static error_code_t example_clock_init(void)
{
    const char *step = "tcu_clock";
    error_code_t ret;

    ret = hal_cpm_clk_enable(HAL_CPM_ID_GATE_TCU);
    if (ret != IM_OK) {
        goto out;
    }

    step = "adc0_gate";
    ret = hal_cpm_clk_enable(HAL_CPM_ID_GATE_SADC0);
    if (ret != IM_OK) {
        goto out;
    }
    step = "adc0_clock";
    ret = hal_cpm_clk_enable(HAL_CPM_ID_CLK_CGU_SADC0);
    if (ret != IM_OK) {
        goto out;
    }
    step = "adc0_clock_rate";
    ret = hal_cpm_clk_set_rate_hz(HAL_CPM_ID_CLK_CGU_SADC0,
                                  EXAMPLE_TCU_TRIG_ADC_CLOCK_HZ);
    if (ret != IM_OK) {
        goto out;
    }

    step = "adc1_gate";
    ret = hal_cpm_clk_enable(HAL_CPM_ID_GATE_SADC1);
    if (ret != IM_OK) {
        goto out;
    }
    step = "adc1_clock";
    ret = hal_cpm_clk_enable(HAL_CPM_ID_CLK_CGU_SADC1);
    if (ret != IM_OK) {
        goto out;
    }
    step = "adc1_clock_rate";
    ret = hal_cpm_clk_set_rate_hz(HAL_CPM_ID_CLK_CGU_SADC1,
                                  EXAMPLE_TCU_TRIG_ADC_CLOCK_HZ);
    if (ret != IM_OK) {
        goto out;
    }

    return IM_OK;

out:
    example_clock_deinit();
    return example_check_ret(ret, step);
}

static uint32_t example_adc_gpio_pin_mask_get(adc_regs_t *adcx,
                                              uint8_t adc_channel)
{
    uint8_t gpio_pin_index = adc_channel;

    if (adcx == ADC1) {
        gpio_pin_index += 8U;
    }

    return 1U << gpio_pin_index;
}

static error_code_t example_adc_gpio_init(adc_regs_t *adcx,
                                          uint8_t adc_channel)
{
    hal_gpio_init_t gpio_init = {0};

    hal_gpio_struct_init(&gpio_init);
    gpio_init.gpiox = GPIOC;
    gpio_init.pin_mask = example_adc_gpio_pin_mask_get(adcx, adc_channel);
    gpio_init.mode = HAL_GPIO_FUNCTION_0;

    return example_check_ret(hal_gpio_init(&gpio_init), "gpio_init");
}

static error_code_t example_adc_init(hal_adc_handle_t *hadc,
                                     adc_regs_t *adcx)
{
    error_code_t ret;

    ret = hal_adc_handle_init(hadc, adcx);
    if (ret != IM_OK) {
        return example_check_ret(ret, "adc_handle_init");
    }

    hadc->init.adc_clk_div = EXAMPLE_TCU_TRIG_ADC_CLK_DIV;
    hadc->init.seq1_cont_clk_div = EXAMPLE_TCU_TRIG_ADC_DELAY_CLK_DIV;
    hadc->init.seq1_delay_clk_div = EXAMPLE_TCU_TRIG_ADC_DELAY_CLK_DIV;
    hadc->init.seq2_delay_clk_div = EXAMPLE_TCU_TRIG_ADC_DELAY_CLK_DIV;
    hadc->init.soc_extra_cycle = EXAMPLE_TCU_TRIG_ADC_SOC_EXTRA_CYCLE;

    ret = hal_adc_init(hadc);
    return example_check_ret(ret, "adc_init");
}

static error_code_t example_adc_seq1_config(hal_adc_handle_t *hadc,
                                            uint8_t adc_channel)
{
    hal_adc_sequence_config_t config = {0};
    error_code_t ret;

    config.sequence = HAL_ADC_SEQUENCE_1;
    config.trigger = HAL_ADC_TRIGGER_TCU;
    config.data_ready_type = HAL_ADC_DRT_SEQUENCE_END;
    config.channel_number_enable = 1U;
    config.channel_count = EXAMPLE_TCU_TRIG_ADC_CHANNEL_COUNT;
    config.channel[0] = adc_channel;

    ret = hal_adc_sequence_config(hadc, &config);
    return example_check_ret(ret, "adc_seq1_config");
}

static error_code_t example_tcu_init(hal_tcu_handle_t *htcu,
                                     const example_adc_target_t *target)
{
    hal_tcu_adc_trigger_config_t config;
    error_code_t ret;

    ret = hal_tcu_handle_init(htcu, TCU);
    if (ret != IM_OK) {
        return example_check_ret(ret, "tcu_handle_init");
    }

    ret = hal_tcu_init(htcu);
    if (ret != IM_OK) {
        return example_check_ret(ret, "tcu_init");
    }

    ret = hal_tcu_adc_trigger_config_default(&config);
    if (ret != IM_OK) {
        return example_check_ret(ret, "tcu_adc_trigger_config_default");
    }

    config.full_value = EXAMPLE_TCU_TRIG_COMPARE_VALUE;
    config.half_value = EXAMPLE_TCU_TRIG_COMPARE_VALUE;
    config.count_value = 0U;
    config.prescaler = EXAMPLE_TCU_TRIG_PRESCALER;
    config.adc0_trigger_enable = target->adc0_trigger_enable;
    config.adc1_trigger_enable = target->adc1_trigger_enable;
    config.extal_enable = 1U;
    config.clock_edge = HAL_TCU_EDGE_POSITIVE;

    ret = hal_tcu_adc_trigger_config(htcu, &config);
    return example_check_ret(ret, "tcu_adc_trigger_config");
}

static void example_log_config(const example_adc_target_t *target)
{
    IM_LOGI("HAL TCU trigger %s channel %u example begin",
            target->name,
            (unsigned int)target->adc_channel);
    IM_LOGI("TCU ch%u EXTAL=%luHz divider=%u tick=%luHz compare=%lu period=%us",
            (unsigned int)HAL_TCU_ADC_TRIGGER_CHANNEL,
            (unsigned long)EXTAL_CLOCK_HZ,
            (unsigned int)EXAMPLE_TCU_TRIG_EXTAL_DIVIDER,
            (unsigned long)EXAMPLE_TCU_TRIG_TICK_HZ,
            (unsigned long)EXAMPLE_TCU_TRIG_COMPARE_VALUE,
            (unsigned int)EXAMPLE_TCU_TRIG_PERIOD_SECONDS);
}

static void example_adc_log_sample(const char *adc_name,
                                   uint32_t sample_index,
                                   const hal_adc_data_t *data)
{
    IM_LOGI("HAL TCU trigger %s sample %lu value=0x%03x channel=%u mv=%lu",
            adc_name,
            (unsigned long)sample_index,
            (unsigned int)data->value,
            (unsigned int)data->channel,
            (unsigned long)ADC_RAW_TO_MV(data->value));
}

static error_code_t example_adc_sample(hal_adc_handle_t *hadc,
                                       const example_adc_target_t *target,
                                       uint32_t sample_index)
{
    hal_adc_data_t data;
    error_code_t ret;

    ret = hal_adc_poll_for_conversion(hadc,
                                      HAL_ADC_SEQUENCE_1,
                                      EXAMPLE_TCU_TRIG_ADC_TIMEOUT_US);
    if (ret != IM_OK) {
        IM_LOGE("HAL TCU trigger %s sample timeout, adc_error=0x%08lx",
                target->name,
                (unsigned long)hal_adc_error_get(hadc));
        return example_check_ret(ret, "adc_poll_for_conversion");
    }

    ret = hal_adc_data_get(hadc, HAL_ADC_SEQUENCE_1, &data, 1U);
    if (ret != IM_OK) {
        return example_check_ret(ret, "adc_data_get");
    }

    example_adc_log_sample(target->name, sample_index, &data);
    return IM_OK;
}

static error_code_t example_run_target(const example_adc_target_t *target)
{
    hal_adc_handle_t hadc;
    hal_tcu_handle_t htcu;
    error_code_t ret;
    error_code_t deinit_ret;
    uint32_t sample_index;
    uint8_t adc_initialized = 0U;
    uint8_t tcu_initialized = 0U;
    uint8_t tcu_started = 0U;

    example_log_config(target);

    ret = example_clock_init();
    if (ret != IM_OK) {
        return ret;
    }

    ret = example_adc_gpio_init(target->adcx, target->adc_channel);
    if (ret != IM_OK) {
        goto out;
    }

    ret = example_adc_init(&hadc, target->adcx);
    if (ret != IM_OK) {
        goto out;
    }
    adc_initialized = 1U;

    ret = example_adc_seq1_config(&hadc, target->adc_channel);
    if (ret != IM_OK) {
        goto out;
    }

    ret = example_tcu_init(&htcu, target);
    if (ret != IM_OK) {
        goto out;
    }
    tcu_initialized = 1U;

    ret = hal_tcu_adc_trigger_start(&htcu);
    if (ret != IM_OK) {
        ret = example_check_ret(ret, "tcu_adc_trigger_start");
        goto out;
    }
    tcu_started = 1U;

    for (sample_index = 0U; sample_index < EXAMPLE_TCU_TRIG_SAMPLE_COUNT; sample_index++) {
        ret = example_adc_sample(&hadc, target, sample_index);
        if (ret != IM_OK) {
            goto out;
        }
    }

out:
    if (tcu_started != 0U) {
        deinit_ret = hal_tcu_adc_trigger_stop(&htcu);
        if ((ret == IM_OK) && (deinit_ret != IM_OK)) {
            ret = example_check_ret(deinit_ret, "tcu_adc_trigger_stop");
        }
    }

    if (tcu_initialized != 0U) {
        deinit_ret = hal_tcu_deinit(&htcu);
        if ((ret == IM_OK) && (deinit_ret != IM_OK)) {
            ret = example_check_ret(deinit_ret, "tcu_deinit");
        }
    }

    if (adc_initialized != 0U) {
        deinit_ret = hal_adc_deinit(&hadc);
        if ((ret == IM_OK) && (deinit_ret != IM_OK)) {
            ret = example_check_ret(deinit_ret, "adc_deinit");
        }
    }

    example_clock_deinit();

    if (ret == IM_OK) {
        IM_LOGI("HAL TCU trigger %s example done", target->name);
    }

    return ret;
}

error_code_t example_tcu_trig_adc0_run(void)
{
    return example_run_target(&s_example_adc0_target);
}

error_code_t example_tcu_trig_adc1_run(void)
{
    return example_run_target(&s_example_adc1_target);
}
