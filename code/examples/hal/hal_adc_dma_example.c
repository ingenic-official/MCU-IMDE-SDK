#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "hal_adc.h"
#include "../resource/adc_voltage.h"
#include "hal_gpio.h"
#include "im_cache.h"
#include "im_error.h"
#include "im_irq.h"
#include "im_log.h"
#include "im_time.h"

/*
 * ADC HAL DMA sampling example.
 *
 * This example configures SEQ1 and SEQ2 on one ADC instance. Both sequences
 * sample channel 0 through channel 7, enable ADC-side DMA-complete interrupts,
 * and use cyclic DMA with one descriptor to match the old SDK flow:
 * dma_start_cyclic(..., descriptor_count = 1).
 *
 * Board prerequisites:
 * - Enable ADC, DMA, GPIOC, and interrupt-controller clocks in board/SoC code.
 * - Initialize the SDK IRQ dispatch framework and CPU external IRQ delivery
 *   before running this example.
 * - Initialize the SDK systick time base before running this example.
 * - Connect valid analog signals to the selected ADC channel pins.
 */

/* The instance, capture timeout and conversion clock divider can be overridden
 * at build time; the values below are the fallback defaults. */
#ifndef EXAMPLE_HAL_ADC_DMA_INSTANCE
#define EXAMPLE_HAL_ADC_DMA_INSTANCE              ADC1
#endif
#ifndef EXAMPLE_HAL_ADC_DMA_TIMEOUT_MS
#define EXAMPLE_HAL_ADC_DMA_TIMEOUT_MS            (1000U)
#endif
#ifndef EXAMPLE_HAL_ADC_DMA_CLK_DIV
#define EXAMPLE_HAL_ADC_DMA_CLK_DIV               (0x2U)
#endif
#define EXAMPLE_HAL_ADC_DMA_DELAY_CLK_DIV         (0U)
#define EXAMPLE_HAL_ADC_DMA_SOC_EXTRA_CYCLE       (0U)
#define EXAMPLE_HAL_ADC_DMA_CHANNEL_COUNT         (8U)
#define EXAMPLE_HAL_ADC_DMA_DESCRIPTOR_COUNT      (1U)
#define EXAMPLE_HAL_ADC_DMA_SAMPLE_VALUE_MASK     (0x0FFFU)
#define EXAMPLE_HAL_ADC_DMA_SAMPLE_CHANNEL_SHIFT  (12U)
#define EXAMPLE_HAL_ADC_DMA_SAMPLE_CHANNEL_MASK   (0x0FU)

#define EXAMPLE_HAL_ADC_DMA_SEQ_MASK \
    ((1UL << (uint32_t)HAL_ADC_SEQUENCE_1) | \
     (1UL << (uint32_t)HAL_ADC_SEQUENCE_2))

static volatile bool s_example_hal_adc_dma_seq1_done;
static volatile bool s_example_hal_adc_dma_seq2_done;
static volatile bool s_example_hal_adc_dma_error;
static const uint8_t s_example_hal_adc_dma_channels[EXAMPLE_HAL_ADC_DMA_CHANNEL_COUNT] = {
    0U, 1U, 2U, 3U, 4U, 5U, 6U, 7U,
};

static uint32_t s_example_hal_adc_dma_seq1_buffer[EXAMPLE_HAL_ADC_DMA_CHANNEL_COUNT]
    __attribute__((aligned(IM_CACHE_MAX_LINE_SIZE_BYTES)));
static uint32_t s_example_hal_adc_dma_seq2_buffer[EXAMPLE_HAL_ADC_DMA_CHANNEL_COUNT]
    __attribute__((aligned(IM_CACHE_MAX_LINE_SIZE_BYTES)));

static uint8_t s_example_hal_adc_dma_seq1_desc[
    HAL_DMA_DESCRIPTOR_BUFFER_SIZE(EXAMPLE_HAL_ADC_DMA_DESCRIPTOR_COUNT)]
    __attribute__((aligned(HAL_DMA_DESCRIPTOR_ALIGN)));
static uint8_t s_example_hal_adc_dma_seq2_desc[
    HAL_DMA_DESCRIPTOR_BUFFER_SIZE(EXAMPLE_HAL_ADC_DMA_DESCRIPTOR_COUNT)]
    __attribute__((aligned(HAL_DMA_DESCRIPTOR_ALIGN)));

static uint32_t example_hal_adc_dma_irq_id_get(adc_regs_t *adcx)
{
    return (adcx == ADC0) ? (uint32_t)IRQ_SADC0 : (uint32_t)IRQ_SADC1;
}

static error_code_t example_hal_adc_dma_gpio_init(adc_regs_t *adcx)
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

    return hal_gpio_init(&gpio_init);
}

static void example_hal_adc_dma_irq_handler(uint32_t irq_id, void *arg)
{
    (void)irq_id;

    hal_adc_irq_handler((hal_adc_handle_t *)arg);
}

static error_code_t example_hal_adc_dma_irq_register(hal_adc_handle_t *hadc)
{
    uint32_t irq_id;
    error_code_t ret;

    irq_id = example_hal_adc_dma_irq_id_get(hadc->instance);
    ret = sys_irq_request(irq_id,
                         example_hal_adc_dma_irq_handler,
                         "hal_adc_dma",
                         hadc);
    if (ret != IM_OK) {
        return ret;
    }

    ret = sys_irq_enable(irq_id);
    if (ret != IM_OK) {
        (void)sys_irq_release(irq_id);
    }

    return ret;
}

static void example_hal_adc_dma_irq_unregister(adc_regs_t *adcx)
{
    uint32_t irq_id;

    irq_id = example_hal_adc_dma_irq_id_get(adcx);
    (void)sys_irq_disable(irq_id);
    (void)sys_irq_release(irq_id);
}

static void example_hal_adc_dma_seq1_callback(hal_adc_handle_t *hadc)
{
    (void)hadc;
    s_example_hal_adc_dma_seq1_done = true;
}

static void example_hal_adc_dma_seq2_callback(hal_adc_handle_t *hadc)
{
    (void)hadc;
    s_example_hal_adc_dma_seq2_done = true;
}

static void example_hal_adc_dma_error_callback(hal_adc_handle_t *hadc)
{
    (void)hadc;
    s_example_hal_adc_dma_error = true;
}

static error_code_t example_hal_adc_dma_callbacks_register(hal_adc_handle_t *hadc)
{
    error_code_t ret;

    ret = hal_adc_callback_register(hadc,
                                    HAL_ADC_CALLBACK_SEQ1_DMA_COMPLETE,
                                    example_hal_adc_dma_seq1_callback);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_adc_callback_register(hadc,
                                    HAL_ADC_CALLBACK_SEQ2_DMA_COMPLETE,
                                    example_hal_adc_dma_seq2_callback);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_adc_callback_register(hadc,
                                    HAL_ADC_CALLBACK_ERROR,
                                    example_hal_adc_dma_error_callback);
    return ret;
}

static void example_hal_adc_dma_sequence_config_fill(hal_adc_sequence_config_t *config,
                                                     hal_adc_sequence_t sequence,
                                                     uint32_t *buffer,
                                                     uint8_t *descriptor)
{
    hal_adc_sequence_config_t init_config = {0};
    uint32_t i;

    *config = init_config;
    config->sequence = sequence;
    config->trigger = HAL_ADC_TRIGGER_SOFTWARE;
    config->data_ready_type = HAL_ADC_DRT_SEQUENCE_END;
    config->channel_number_enable = 1U;
    config->channel_count = EXAMPLE_HAL_ADC_DMA_CHANNEL_COUNT;
    config->storage_mask = HAL_ADC_SEQ_STORAGE_MASK;
    config->dma_enable = 1U;
    config->dma_buffer = buffer;
    config->dma_len = EXAMPLE_HAL_ADC_DMA_CHANNEL_COUNT * HAL_ADC_DMA_UNIT_SIZE;
    config->dma_mode = HAL_ADC_DMA_MODE_CYCLIC;
    config->dma_desc = descriptor;
    config->dma_desc_count = EXAMPLE_HAL_ADC_DMA_DESCRIPTOR_COUNT;
    config->continuous_enable = 0U;

    for (i = 0U; i < EXAMPLE_HAL_ADC_DMA_CHANNEL_COUNT; i++) {
        config->channel[i] = s_example_hal_adc_dma_channels[i];
        config->delay_count[i] = 0U;
    }
}

static error_code_t example_hal_adc_dma_sequence_config(hal_adc_handle_t *hadc,
                                                        hal_adc_sequence_t sequence,
                                                        uint32_t *buffer,
                                                        uint8_t *descriptor)
{
    hal_adc_sequence_config_t config;

    example_hal_adc_dma_sequence_config_fill(&config, sequence, buffer, descriptor);
    return hal_adc_sequence_config(hadc, &config);
}

static error_code_t example_hal_adc_dma_wait_done(hal_adc_handle_t *hadc)
{
    uint32_t start_ms;

    if (!sys_time_is_initialized()) {
        return IM_ERR_NOT_READY;
    }

    start_ms = sys_time_get_ms();
    while (!s_example_hal_adc_dma_seq1_done || !s_example_hal_adc_dma_seq2_done) {
        if (s_example_hal_adc_dma_error) {
            IM_LOGE("ADC DMA example: ADC error_code=0x%08lx",
                    (unsigned long)hal_adc_error_get(hadc));
            return IM_ERR_NOT_READY;
        }
        if ((sys_time_get_ms() - start_ms) >= EXAMPLE_HAL_ADC_DMA_TIMEOUT_MS) {
            return IM_ERR_TIMEOUT;
        }
    }

    return IM_OK;
}

static void example_hal_adc_dma_log_buffer(const char *sequence_name,
                                           const uint32_t *buffer,
                                           uint32_t sample_count)
{
    uint32_t i;
    uint32_t raw;
    uint32_t channel;
    uint32_t value;

    for (i = 0U; i < sample_count; i++) {
        raw = buffer[i];
        value = raw & EXAMPLE_HAL_ADC_DMA_SAMPLE_VALUE_MASK;
        channel = (raw >> EXAMPLE_HAL_ADC_DMA_SAMPLE_CHANNEL_SHIFT) &
                  EXAMPLE_HAL_ADC_DMA_SAMPLE_CHANNEL_MASK;
        IM_LOGI("ADC DMA %s rank=%u channel=%u value=0x%03x raw=0x%08lx mv=%lu",
                sequence_name,
                (unsigned int)i,
                (unsigned int)channel,
                (unsigned int)value,
                (unsigned long)raw,
                (unsigned long)ADC_RAW_TO_MV(value));
    }
}


error_code_t example_hal_adc_dma_run(void)
{
    adc_regs_t *adcx = EXAMPLE_HAL_ADC_DMA_INSTANCE;
    hal_adc_handle_t hadc;
    bool adc_initialized = false;
    bool irq_registered = false;
    error_code_t ret;

    memset(s_example_hal_adc_dma_seq1_buffer, 0, sizeof(s_example_hal_adc_dma_seq1_buffer));
    memset(s_example_hal_adc_dma_seq2_buffer, 0, sizeof(s_example_hal_adc_dma_seq2_buffer));
    s_example_hal_adc_dma_seq1_done = false;
    s_example_hal_adc_dma_seq2_done = false;
    s_example_hal_adc_dma_error = false;

    IM_LOGI("ADC DMA example begin");

    ret = hal_adc_handle_init(&hadc, adcx);
    if (ret != IM_OK) {
        return ret;
    }

    hadc.init.adc_clk_div = EXAMPLE_HAL_ADC_DMA_CLK_DIV;
    hadc.init.seq1_cont_clk_div = EXAMPLE_HAL_ADC_DMA_DELAY_CLK_DIV;
    hadc.init.seq1_delay_clk_div = EXAMPLE_HAL_ADC_DMA_DELAY_CLK_DIV;
    hadc.init.seq2_delay_clk_div = EXAMPLE_HAL_ADC_DMA_DELAY_CLK_DIV;
    hadc.init.soc_extra_cycle = EXAMPLE_HAL_ADC_DMA_SOC_EXTRA_CYCLE;

    ret = example_hal_adc_dma_gpio_init(adcx);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_adc_init(&hadc);
    if (ret != IM_OK) {
        return ret;
    }
    adc_initialized = true;

    ret = example_hal_adc_dma_callbacks_register(&hadc);
    if (ret != IM_OK) {
        goto out;
    }

    ret = example_hal_adc_dma_irq_register(&hadc);
    if (ret != IM_OK) {
        goto out;
    }
    irq_registered = true;

    ret = example_hal_adc_dma_sequence_config(&hadc,
                                              HAL_ADC_SEQUENCE_1,
                                              s_example_hal_adc_dma_seq1_buffer,
                                              s_example_hal_adc_dma_seq1_desc);
    if (ret != IM_OK) {
        goto out;
    }
    ret = example_hal_adc_dma_sequence_config(&hadc,
                                              HAL_ADC_SEQUENCE_2,
                                              s_example_hal_adc_dma_seq2_buffer,
                                              s_example_hal_adc_dma_seq2_desc);
    if (ret != IM_OK) {
        goto out;
    }

    ret = hal_adc_start_multi_it(&hadc, EXAMPLE_HAL_ADC_DMA_SEQ_MASK);
    if (ret != IM_OK) {
        goto out;
    }

    ret = example_hal_adc_dma_wait_done(&hadc);
    if (ret != IM_OK) {
        goto out;
    }

    example_hal_adc_dma_log_buffer("SEQ1",
                                   s_example_hal_adc_dma_seq1_buffer,
                                   EXAMPLE_HAL_ADC_DMA_CHANNEL_COUNT);
    example_hal_adc_dma_log_buffer("SEQ2",
                                   s_example_hal_adc_dma_seq2_buffer,
                                   EXAMPLE_HAL_ADC_DMA_CHANNEL_COUNT);

out:
    if (irq_registered) {
        example_hal_adc_dma_irq_unregister(adcx);
    }

    if (adc_initialized) {
        hal_adc_deinit(&hadc);
    }

    if (ret == IM_OK) {
        IM_LOGI("ADC DMA example end");
    }

    return ret;
}
