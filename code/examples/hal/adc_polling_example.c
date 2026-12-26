#include "hal_adc.h"
#include "../resource/adc_voltage.h"
#include "hal_gpio.h"
#include "im_log.h"

/*
 * ADC polling sampling example.
 *
 * This example demonstrates ADC sampling APIs that do not require interrupt,
 * DMA, or external trigger support:
 * - single-channel polling sample;
 * - SEQ0/SEQ1/SEQ2 software-trigger polling sample;
 * - software multi-sequence start and polling sample.
 *
 * This example also configures the selected ADC pins to GPIO function 0.
 * Not covered here: CPM clock, PLIC/interrupt, DMA, and external TCU/PWM
 * trigger flows. Board code must enable the ADC/GPIO clocks, initialize the SDK
 * systick time base, and connect valid analog signals before calling this example.
 */

/* The instance, polling timeout and conversion clock divider can be overridden
 * at build time; the values below are the fallback defaults. */
#ifndef EXAMPLE_ADC_INSTANCE
#define EXAMPLE_ADC_INSTANCE              ADC0
#endif
#ifndef EXAMPLE_ADC_TIMEOUT_US
#define EXAMPLE_ADC_TIMEOUT_US            (1000000U)
#endif
#ifndef EXAMPLE_ADC_CLK_DIV
#define EXAMPLE_ADC_CLK_DIV               (0x2U)
#endif
#define EXAMPLE_ADC_DELAY_CLK_DIV         (0U)
#define EXAMPLE_ADC_SOC_EXTRA_CYCLE       (0U)
#define EXAMPLE_ADC_SINGLE_CHANNEL        (0U)

#define EXAMPLE_ADC_SEQ0_CHANNEL_COUNT    (4U)
#define EXAMPLE_ADC_SEQ1_CHANNEL_COUNT    (8U)
#define EXAMPLE_ADC_SEQ2_CHANNEL_COUNT    (8U)

static const uint8_t s_example_adc_seq0_channels_0_3[EXAMPLE_ADC_SEQ0_CHANNEL_COUNT] = {
    0, 1, 2, 3,
};

static const uint8_t s_example_adc_seq0_channels_4_7[EXAMPLE_ADC_SEQ0_CHANNEL_COUNT] = {
    4, 5, 6, 7,
};

static const uint8_t s_example_adc_seq1_channels[EXAMPLE_ADC_SEQ1_CHANNEL_COUNT] = {
    0, 1, 2, 3, 4, 5, 6, 7,
};

static const uint8_t s_example_adc_seq2_channels[EXAMPLE_ADC_SEQ2_CHANNEL_COUNT] = {
    0, 1, 2, 3, 4, 5, 6, 7,
};

static error_code_t example_adc_check_ret(error_code_t ret, const char *step)
{
    if (ret != IM_OK) {
        IM_LOGE("ADC example: %s failed, ret=%d", step, (int)ret);
    }

    return ret;
}

static const char *example_adc_sequence_name(hal_adc_sequence_t sequence)
{
    switch (sequence) {
    case HAL_ADC_SEQUENCE_0:
        return "SEQ0";
    case HAL_ADC_SEQUENCE_1:
        return "SEQ1";
    default:
        return "SEQ2";
    }
}

static void example_adc_log_section(const char *section)
{
    IM_LOGI("---------------- %s ----------------", section);
}

static error_code_t example_adc_gpio_init(adc_regs_t *adcx)
{
    hal_gpio_init_t gpio_init = {0};

    hal_gpio_struct_init(&gpio_init);
    gpio_init.gpiox = GPIOC;
    gpio_init.mode = HAL_GPIO_FUNCTION_0;

    if (adcx == ADC0) {
        /* ADC0 channel 0 through 7: GPIOC pin 0 through 7. */
        gpio_init.pin_mask = GPIO_PIN_0 | GPIO_PIN_1 | GPIO_PIN_2 | GPIO_PIN_3 |
                             GPIO_PIN_4 | GPIO_PIN_5 | GPIO_PIN_6 | GPIO_PIN_7;
    } else if (adcx == ADC1) {
        /* ADC1 channel 0 through 7: GPIOC pin 8 through 15. */
        gpio_init.pin_mask = GPIO_PIN_8 | GPIO_PIN_9 | GPIO_PIN_10 | GPIO_PIN_11 |
                             GPIO_PIN_12 | GPIO_PIN_13 | GPIO_PIN_14 | GPIO_PIN_15;
    } else {
        return IM_ERR_INVALID_PARAM;
    }

    return example_adc_check_ret(hal_gpio_init(&gpio_init), "gpio_init");
}

static void example_adc_sequence_config_fill(hal_adc_sequence_config_t *config,
                                             hal_adc_sequence_t sequence,
                                             const uint8_t *channels,
                                             uint8_t channel_count)
{
    hal_adc_sequence_config_t init_config = {0};
    uint32_t i;

    *config = init_config;
    config->sequence = sequence;
    config->trigger = HAL_ADC_TRIGGER_SOFTWARE;
    config->data_ready_type = HAL_ADC_DRT_SEQUENCE_END;
    config->channel_number_enable = 1U;
    config->channel_count = channel_count;

    for (i = 0U; i < channel_count; i++) {
        config->channel[i] = channels[i];
    }
}

static error_code_t example_adc_sequence_config(hal_adc_handle_t *hadc,
                                                hal_adc_sequence_t sequence,
                                                const uint8_t *channels,
                                                uint8_t channel_count)
{
    hal_adc_sequence_config_t config;
    error_code_t ret;

    example_adc_sequence_config_fill(&config, sequence, channels, channel_count);
    ret = hal_adc_sequence_config(hadc, &config);
    return example_adc_check_ret(ret, "sequence_config");
}

static void example_adc_log_data(const char *sequence_name,
                                 const hal_adc_data_t *data,
                                 uint32_t count)
{
    uint32_t i;

    for (i = 0U; i < count; i++) {
        IM_LOGI("ADC %s rank=%u value=0x%03x channel=%u mv=%lu",
                sequence_name,
                (unsigned int)i,
                (unsigned int)data[i].value,
                (unsigned int)data[i].channel,
                (unsigned long)ADC_RAW_TO_MV(data[i].value));
    }
}

static error_code_t example_adc_poll_and_read(hal_adc_handle_t *hadc,
                                              hal_adc_sequence_t sequence,
                                              uint8_t channel_count)
{
    hal_adc_data_t data[HAL_ADC_MAX_SEQUENCE_LENGTH];
    uint32_t first_value;
    const char *sequence_name = example_adc_sequence_name(sequence);
    error_code_t ret;

    ret = hal_adc_poll_for_conversion(hadc, (uint32_t)sequence, EXAMPLE_ADC_TIMEOUT_US);
    if (ret != IM_OK) {
        (void)hal_adc_stop(hadc, (uint32_t)sequence);
        return example_adc_check_ret(ret, "poll_for_conversion");
    }

    ret = hal_adc_value_get(hadc, (uint32_t)sequence, 0U, &first_value);
    if (ret != IM_OK) {
        return example_adc_check_ret(ret, "value_get");
    }
    IM_LOGI("ADC %s rank0 value_get=0x%03x",
            sequence_name,
            (unsigned int)first_value);

    ret = hal_adc_data_get(hadc,
                           (uint32_t)sequence,
                           data,
                           channel_count);
    if (ret != IM_OK) {
        return example_adc_check_ret(ret, "data_get");
    }

    example_adc_log_data(sequence_name, data, channel_count);
    return IM_OK;
}

static error_code_t example_adc_sample_sequence(hal_adc_handle_t *hadc,
                                                const char *section_name,
                                                hal_adc_sequence_t sequence,
                                                const uint8_t *channels,
                                                uint8_t channel_count)
{
    error_code_t ret;

    example_adc_log_section(section_name);

    ret = example_adc_sequence_config(hadc, sequence, channels, channel_count);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_adc_start(hadc, (uint32_t)sequence);
    if (ret != IM_OK) {
        return example_adc_check_ret(ret, "start");
    }

    return example_adc_poll_and_read(hadc, sequence, channel_count);
}

static error_code_t example_adc_sample_single_channel(hal_adc_handle_t *hadc,
                                                      uint32_t channel)
{
    uint32_t value;
    error_code_t ret;

    example_adc_log_section("SINGLE CHANNEL");

    ret = hal_adc_channel_value_get(hadc, channel, &value, EXAMPLE_ADC_TIMEOUT_US);
    if (ret != IM_OK) {
        return example_adc_check_ret(ret, "channel_value_get");
    }

    IM_LOGI("ADC single channel=%u value=0x%03x mv=%lu",
            (unsigned int)channel,
            (unsigned int)value,
            (unsigned long)ADC_RAW_TO_MV(value));
    return IM_OK;
}

static error_code_t example_adc_sample_multi_sequence(hal_adc_handle_t *hadc)
{
    error_code_t ret;

    example_adc_log_section("MULTI SEQUENCE");

    ret = example_adc_sequence_config(hadc,
                                      HAL_ADC_SEQUENCE_0,
                                      s_example_adc_seq0_channels_0_3,
                                      EXAMPLE_ADC_SEQ0_CHANNEL_COUNT);
    if (ret != IM_OK) {
        return ret;
    }

    ret = example_adc_sequence_config(hadc,
                                      HAL_ADC_SEQUENCE_1,
                                      s_example_adc_seq1_channels,
                                      EXAMPLE_ADC_SEQ1_CHANNEL_COUNT);
    if (ret != IM_OK) {
        return ret;
    }

    ret = example_adc_sequence_config(hadc,
                                      HAL_ADC_SEQUENCE_2,
                                      s_example_adc_seq2_channels,
                                      EXAMPLE_ADC_SEQ2_CHANNEL_COUNT);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_adc_start_multi(hadc, HAL_ADC_SEQ_MASK_ALL);
    if (ret != IM_OK) {
        return example_adc_check_ret(ret, "start_multi");
    }

    ret = example_adc_poll_and_read(hadc,
                                    HAL_ADC_SEQUENCE_0,
                                    EXAMPLE_ADC_SEQ0_CHANNEL_COUNT);
    if (ret != IM_OK) {
        return ret;
    }

    ret = example_adc_poll_and_read(hadc,
                                    HAL_ADC_SEQUENCE_1,
                                    EXAMPLE_ADC_SEQ1_CHANNEL_COUNT);
    if (ret != IM_OK) {
        return ret;
    }

    return example_adc_poll_and_read(hadc,
                                     HAL_ADC_SEQUENCE_2,
                                     EXAMPLE_ADC_SEQ2_CHANNEL_COUNT);
}

error_code_t example_adc_sample_run_on(adc_regs_t *adcx)
{
    hal_adc_handle_t hadc;
    error_code_t ret;
    error_code_t deinit_ret;
    uint32_t initialized = 0U;

    IM_LOGI("ADC sample example begin");
    ret = hal_adc_handle_init(&hadc, adcx);
    if (ret != IM_OK) {
        return example_adc_check_ret(ret, "handle_init");
    }
    hadc.init.adc_clk_div = EXAMPLE_ADC_CLK_DIV;
    hadc.init.seq1_cont_clk_div = EXAMPLE_ADC_DELAY_CLK_DIV;
    hadc.init.seq1_delay_clk_div = EXAMPLE_ADC_DELAY_CLK_DIV;
    hadc.init.seq2_delay_clk_div = EXAMPLE_ADC_DELAY_CLK_DIV;
    hadc.init.soc_extra_cycle = EXAMPLE_ADC_SOC_EXTRA_CYCLE;

    ret = example_adc_gpio_init(adcx);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_adc_init(&hadc);
    if (ret != IM_OK) {
        return example_adc_check_ret(ret, "init");
    }
    initialized = 1U;

    ret = example_adc_sample_single_channel(&hadc, EXAMPLE_ADC_SINGLE_CHANNEL);
    if (ret != IM_OK) {
        goto out;
    }

    ret = example_adc_sample_sequence(&hadc,
                                      "SEQ0 CH0-3",
                                      HAL_ADC_SEQUENCE_0,
                                      s_example_adc_seq0_channels_0_3,
                                      EXAMPLE_ADC_SEQ0_CHANNEL_COUNT);
    if (ret != IM_OK) {
        goto out;
    }

    ret = example_adc_sample_sequence(&hadc,
                                      "SEQ0 CH4-7",
                                      HAL_ADC_SEQUENCE_0,
                                      s_example_adc_seq0_channels_4_7,
                                      EXAMPLE_ADC_SEQ0_CHANNEL_COUNT);
    if (ret != IM_OK) {
        goto out;
    }

    ret = example_adc_sample_sequence(&hadc,
                                      "SEQ1 CH0-7",
                                      HAL_ADC_SEQUENCE_1,
                                      s_example_adc_seq1_channels,
                                      EXAMPLE_ADC_SEQ1_CHANNEL_COUNT);
    if (ret != IM_OK) {
        goto out;
    }

    ret = example_adc_sample_sequence(&hadc,
                                      "SEQ2 CH0-7",
                                      HAL_ADC_SEQUENCE_2,
                                      s_example_adc_seq2_channels,
                                      EXAMPLE_ADC_SEQ2_CHANNEL_COUNT);
    if (ret != IM_OK) {
        goto out;
    }

    ret = example_adc_sample_multi_sequence(&hadc);

out:
    if (initialized != 0U) {
        deinit_ret = hal_adc_deinit(&hadc);
        if ((ret == IM_OK) && (deinit_ret != IM_OK)) {
            ret = example_adc_check_ret(deinit_ret, "deinit");
        }
    }

    if (ret == IM_OK) {
        IM_LOGI("ADC sample example end");
    }

    return ret;
}

error_code_t example_adc_sample_run(void)
{
    return example_adc_sample_run_on(EXAMPLE_ADC_INSTANCE);
}


