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
 * ADC HAL DMA multi-round loop example.
 *
 * This example builds on hal_adc_dma_example.c. Instead of running a single
 * SEQ1/SEQ2 DMA capture and logging the result immediately, it repeats the
 * sampling task EXAMPLE_HAL_ADC_DMA_LOOP_ROUNDS times:
 *
 *   1. The ADC instance, SEQ1/SEQ2 sequences, callbacks and IRQ are set up once.
 *   2. Each round starts SEQ1 and SEQ2 together, waits for both DMA-complete
 *      events, and then copies the two DMA buffers into a preset 2D result
 *      array (s_..._seq1_result / s_..._seq2_result) with memcpy().
 *   3. After all rounds finish, every stored round is printed so the caller can
 *      compare the results over time.
 *
 * Each round stops the sequences with hal_adc_stop_multi_it() before the next
 * start. The sequence configuration (including the DMA descriptor storage) is
 * kept, so hal_adc_start_multi_it() can be called again for the next round.
 * The stop is required because cyclic DMA keeps the HAL active-sequence state
 * set after a DMA-complete event, and a fresh start is rejected while the
 * sequences are still marked active.
 *
 * Board prerequisites (same as hal_adc_dma_example.c):
 * - Enable ADC, DMA, GPIOC, and interrupt-controller clocks in board/SoC code.
 *   This example does not touch CPM: the SADC source clock and gate must be
 *   brought up by the caller, so the same code runs unchanged on FPGA.
 * - Initialize the SDK IRQ dispatch framework and CPU external IRQ delivery
 *   before running this example.
 * - Initialize the SDK systick time base before running this example.
 * - Connect valid analog signals to the selected ADC channel pins.
 *
 * The instance, completion timeout, conversion clock divider and round count
 * can be overridden at build time through EXAMPLE_HAL_ADC_DMA_LOOP_INSTANCE,
 * EXAMPLE_HAL_ADC_DMA_LOOP_TIMEOUT_MS, EXAMPLE_HAL_ADC_DMA_LOOP_CLK_DIV and
 * EXAMPLE_HAL_ADC_DMA_LOOP_ROUNDS; the values below are the fallback defaults
 * when no override is provided.
 *
 * Like the other files in this directory, this example has no header of its
 * own: its public types and API are declared below, and a caller that needs
 * them (for example the test app) includes
 * this .c file instead of compiling it as a separate translation unit. The
 * public API consists of:
 *   - example_hal_adc_dma_loop_run()
 *   - example_hal_adc_dma_loop_soak_get_default_config()
 *   - example_hal_adc_dma_loop_soak_run()
 */

#ifndef EXAMPLE_HAL_ADC_DMA_LOOP_INSTANCE
#define EXAMPLE_HAL_ADC_DMA_LOOP_INSTANCE              ADC1
#endif
#ifndef EXAMPLE_HAL_ADC_DMA_LOOP_TIMEOUT_MS
#define EXAMPLE_HAL_ADC_DMA_LOOP_TIMEOUT_MS            (1000U)
#endif
#ifndef EXAMPLE_HAL_ADC_DMA_LOOP_ROUNDS
#define EXAMPLE_HAL_ADC_DMA_LOOP_ROUNDS                (4U)
#endif
#ifndef EXAMPLE_HAL_ADC_DMA_LOOP_CLK_DIV
#define EXAMPLE_HAL_ADC_DMA_LOOP_CLK_DIV               (0x2U)
#endif
#define EXAMPLE_HAL_ADC_DMA_LOOP_DELAY_CLK_DIV         (0U)
#define EXAMPLE_HAL_ADC_DMA_LOOP_SOC_EXTRA_CYCLE       (0U)
#define EXAMPLE_HAL_ADC_DMA_LOOP_CHANNEL_COUNT         (8U)
#define EXAMPLE_HAL_ADC_DMA_LOOP_DESCRIPTOR_COUNT      (1U)
#define EXAMPLE_HAL_ADC_DMA_LOOP_SAMPLE_VALUE_MASK     (0x0FFFU)
#define EXAMPLE_HAL_ADC_DMA_LOOP_SAMPLE_CHANNEL_SHIFT  (12U)
#define EXAMPLE_HAL_ADC_DMA_LOOP_SAMPLE_CHANNEL_MASK   (0x0FU)

#define EXAMPLE_HAL_ADC_DMA_LOOP_SEQ_MASK \
    ((1UL << (uint32_t)HAL_ADC_SEQUENCE_1) | \
     (1UL << (uint32_t)HAL_ADC_SEQUENCE_2))

/*
 * Public API: one multi-round run, plus the long-running soak mode used for
 * overnight validation.
 */
typedef struct {
    /** Total runtime in seconds; 0 runs until reset or power-off. */
    uint32_t runtime_seconds;
    /** Per-round completion timeout in ms; 0 disables hang detection. */
    uint32_t round_timeout_ms;
    /** Heartbeat log interval in ms; 0 disables the heartbeat. */
    uint32_t heartbeat_interval_ms;
    /** Stop after this many consecutive hangs; 0 keeps retrying forever. */
    uint32_t max_consecutive_hangs;
    /** Non-zero to stop and restart the sequences after a failed round. */
    uint8_t recovery_enable;
} example_hal_adc_dma_loop_soak_config_t;

/**
 * @brief Run the multi-round DMA example for EXAMPLE_HAL_ADC_DMA_LOOP_ROUNDS
 *        rounds and log the collected result arrays.
 * @return IM_OK when every round passed, otherwise an error code.
 * @note Blocking task/main-loop API. It waits for the DMA completion
 *       interrupts with a millisecond timeout and must therefore run in task
 *       context, never in an ISR or an ADC callback. The systick millisecond
 *       time base must be initialized before the call.
 */
error_code_t example_hal_adc_dma_loop_run(void);

/**
 * @brief Fill a soak configuration with safe default values.
 * @param config_out Caller-owned output; must not be NULL.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM when config_out is NULL.
 */
error_code_t example_hal_adc_dma_loop_soak_get_default_config(
    example_hal_adc_dma_loop_soak_config_t *config_out);

/**
 * @brief Run the example in long-running soak mode.
 *
 * Initializes the ADC/DMA path once, then repeats the sampling task. Every
 * round is bounded by config->round_timeout_ms: a round that does not finish in
 * time is logged as a hang with the ADC/DMA state snapshot, and a periodic
 * heartbeat reports liveness.
 *
 * @param config Soak configuration; must not be NULL.
 * @return IM_OK when the configured runtime ends without any hang or error,
 *         otherwise an error code.
 * @note Blocking task/main-loop API.
 */
error_code_t example_hal_adc_dma_loop_soak_run(
    const example_hal_adc_dma_loop_soak_config_t *config);

static volatile bool s_example_hal_adc_dma_loop_seq1_done;
static volatile bool s_example_hal_adc_dma_loop_seq2_done;
static volatile bool s_example_hal_adc_dma_loop_error;
static const uint8_t s_example_hal_adc_dma_loop_channels[EXAMPLE_HAL_ADC_DMA_LOOP_CHANNEL_COUNT] = {
    0U, 1U, 2U, 3U, 4U, 5U, 6U, 7U,
};

/* Two DMA targets, one per sequence. Hardware requires cache-line alignment. */
static uint32_t s_example_hal_adc_dma_loop_seq1_buffer[EXAMPLE_HAL_ADC_DMA_LOOP_CHANNEL_COUNT]
    __attribute__((aligned(IM_CACHE_MAX_LINE_SIZE_BYTES)));
static uint32_t s_example_hal_adc_dma_loop_seq2_buffer[EXAMPLE_HAL_ADC_DMA_LOOP_CHANNEL_COUNT]
    __attribute__((aligned(IM_CACHE_MAX_LINE_SIZE_BYTES)));

/* Preset result arrays: one row per round, one column per channel rank. */
static uint32_t s_example_hal_adc_dma_loop_seq1_result[EXAMPLE_HAL_ADC_DMA_LOOP_ROUNDS]
                                                      [EXAMPLE_HAL_ADC_DMA_LOOP_CHANNEL_COUNT];
static uint32_t s_example_hal_adc_dma_loop_seq2_result[EXAMPLE_HAL_ADC_DMA_LOOP_ROUNDS]
                                                      [EXAMPLE_HAL_ADC_DMA_LOOP_CHANNEL_COUNT];

static uint8_t s_example_hal_adc_dma_loop_seq1_desc[
    HAL_DMA_DESCRIPTOR_BUFFER_SIZE(EXAMPLE_HAL_ADC_DMA_LOOP_DESCRIPTOR_COUNT)]
    __attribute__((aligned(HAL_DMA_DESCRIPTOR_ALIGN)));
static uint8_t s_example_hal_adc_dma_loop_seq2_desc[
    HAL_DMA_DESCRIPTOR_BUFFER_SIZE(EXAMPLE_HAL_ADC_DMA_LOOP_DESCRIPTOR_COUNT)]
    __attribute__((aligned(HAL_DMA_DESCRIPTOR_ALIGN)));

/*
 * Bounded ring of the most recent soak rounds.
 *
 * The overnight run has an unbounded number of rounds, so the full per-round
 * result array used by example_hal_adc_dma_loop_run() cannot be used here.
 * Keeping only the last few rounds still gives the raw samples that led up to
 * a stall or an error, which is what a post-mortem needs.
 */
#define EXAMPLE_HAL_ADC_DMA_LOOP_SOAK_HISTORY   (8U)

#ifndef EXAMPLE_HAL_ADC_DMA_LOOP_SOAK_LOG_RCNT
#define EXAMPLE_HAL_ADC_DMA_LOOP_SOAK_LOG_RCNT  (0)
#endif

typedef struct {
    /** Round index that produced this slot; UINT32_MAX marks an unused slot. */
    uint32_t round;
    /** Round duration in milliseconds. */
    uint32_t elapsed_ms;
    /** Raw SEQ1 DMA words, packed as channel<<12 | value. */
    uint32_t seq1[EXAMPLE_HAL_ADC_DMA_LOOP_CHANNEL_COUNT];
    /** Raw SEQ2 DMA words, packed as channel<<12 | value. */
    uint32_t seq2[EXAMPLE_HAL_ADC_DMA_LOOP_CHANNEL_COUNT];
} example_hal_adc_dma_loop_soak_round_t;

static example_hal_adc_dma_loop_soak_round_t
    s_example_hal_adc_dma_loop_soak_history[EXAMPLE_HAL_ADC_DMA_LOOP_SOAK_HISTORY];
static uint32_t s_example_hal_adc_dma_loop_soak_history_write;

static uint32_t example_hal_adc_dma_loop_irq_id_get(adc_regs_t *adcx)
{
    return (adcx == ADC0) ? (uint32_t)IRQ_SADC0 : (uint32_t)IRQ_SADC1;
}

static error_code_t example_hal_adc_dma_loop_gpio_init(adc_regs_t *adcx)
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

static void example_hal_adc_dma_loop_irq_handler(uint32_t irq_id, void *arg)
{
    (void)irq_id;

    hal_adc_irq_handler((hal_adc_handle_t *)arg);
}

static error_code_t example_hal_adc_dma_loop_irq_register(hal_adc_handle_t *hadc)
{
    uint32_t irq_id;
    error_code_t ret;

    irq_id = example_hal_adc_dma_loop_irq_id_get(hadc->instance);
    ret = sys_irq_request(irq_id,
                         example_hal_adc_dma_loop_irq_handler,
                         "hal_adc_dma_loop",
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

static void example_hal_adc_dma_loop_irq_unregister(adc_regs_t *adcx)
{
    uint32_t irq_id;

    irq_id = example_hal_adc_dma_loop_irq_id_get(adcx);
    (void)sys_irq_disable(irq_id);
    (void)sys_irq_release(irq_id);
}

static void example_hal_adc_dma_loop_seq1_callback(hal_adc_handle_t *hadc)
{
    (void)hadc;
    s_example_hal_adc_dma_loop_seq1_done = true;
}

static void example_hal_adc_dma_loop_seq2_callback(hal_adc_handle_t *hadc)
{
    (void)hadc;
    s_example_hal_adc_dma_loop_seq2_done = true;
}

static void example_hal_adc_dma_loop_error_callback(hal_adc_handle_t *hadc)
{
    (void)hadc;
    s_example_hal_adc_dma_loop_error = true;
}

static error_code_t example_hal_adc_dma_loop_callbacks_register(hal_adc_handle_t *hadc)
{
    error_code_t ret;

    ret = hal_adc_callback_register(hadc,
                                    HAL_ADC_CALLBACK_SEQ1_DMA_COMPLETE,
                                    example_hal_adc_dma_loop_seq1_callback);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_adc_callback_register(hadc,
                                    HAL_ADC_CALLBACK_SEQ2_DMA_COMPLETE,
                                    example_hal_adc_dma_loop_seq2_callback);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_adc_callback_register(hadc,
                                    HAL_ADC_CALLBACK_ERROR,
                                    example_hal_adc_dma_loop_error_callback);
    return ret;
}

static void example_hal_adc_dma_loop_sequence_config_fill(hal_adc_sequence_config_t *config,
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
    config->channel_count = EXAMPLE_HAL_ADC_DMA_LOOP_CHANNEL_COUNT;
    config->storage_mask = HAL_ADC_SEQ_STORAGE_MASK;
    config->dma_enable = 1U;
    config->dma_buffer = buffer;
    config->dma_len = EXAMPLE_HAL_ADC_DMA_LOOP_CHANNEL_COUNT * HAL_ADC_DMA_UNIT_SIZE;
    config->dma_mode = HAL_ADC_DMA_MODE_CYCLIC;
    config->dma_desc = descriptor;
    config->dma_desc_count = EXAMPLE_HAL_ADC_DMA_LOOP_DESCRIPTOR_COUNT;
    config->continuous_enable = 0U;

    for (i = 0U; i < EXAMPLE_HAL_ADC_DMA_LOOP_CHANNEL_COUNT; i++) {
        config->channel[i] = s_example_hal_adc_dma_loop_channels[i];
        config->delay_count[i] = 0U;
    }
}

static error_code_t example_hal_adc_dma_loop_sequence_config(hal_adc_handle_t *hadc,
                                                             hal_adc_sequence_t sequence,
                                                             uint32_t *buffer,
                                                             uint8_t *descriptor)
{
    hal_adc_sequence_config_t config;

    example_hal_adc_dma_loop_sequence_config_fill(&config, sequence, buffer, descriptor);
    return hal_adc_sequence_config(hadc, &config);
}

static error_code_t example_hal_adc_dma_loop_wait_done(hal_adc_handle_t *hadc)
{
    uint32_t start_ms;

    if (!sys_time_is_initialized()) {
        return IM_ERR_NOT_READY;
    }

    start_ms = sys_time_get_ms();
    while (!s_example_hal_adc_dma_loop_seq1_done || !s_example_hal_adc_dma_loop_seq2_done) {
        if (s_example_hal_adc_dma_loop_error) {
            IM_LOGE("ADC DMA loop example: ADC error_code=0x%08lx",
                    (unsigned long)hal_adc_error_get(hadc));
            return IM_ERR_NOT_READY;
        }
        if ((sys_time_get_ms() - start_ms) >= EXAMPLE_HAL_ADC_DMA_LOOP_TIMEOUT_MS) {
            return IM_ERR_TIMEOUT;
        }
    }

    return IM_OK;
}

static void example_hal_adc_dma_loop_log_buffer(const char *sequence_name,
                                                uint32_t round,
                                                const uint32_t *buffer,
                                                uint32_t sample_count)
{
    uint32_t i;
    uint32_t raw;
    uint32_t channel;
    uint32_t value;

    for (i = 0U; i < sample_count; i++) {
        raw = buffer[i];
        value = raw & EXAMPLE_HAL_ADC_DMA_LOOP_SAMPLE_VALUE_MASK;
        channel = (raw >> EXAMPLE_HAL_ADC_DMA_LOOP_SAMPLE_CHANNEL_SHIFT) &
                  EXAMPLE_HAL_ADC_DMA_LOOP_SAMPLE_CHANNEL_MASK;
        IM_LOGI("ADC DMA loop round=%u %s rank=%u channel=%u "
                "value=0x%03x raw=0x%08lx mv=%lu",
                (unsigned int)round,
                sequence_name,
                (unsigned int)i,
                (unsigned int)channel,
                (unsigned int)value,
                (unsigned long)raw,
                (unsigned long)ADC_RAW_TO_MV(value));
    }
}

static void example_hal_adc_dma_loop_log_results(uint32_t completed_rounds)
{
    uint32_t round;

    if (completed_rounds == 0U) {
        IM_LOGE("ADC DMA loop example: no round completed, nothing to print");
        return;
    }

    IM_LOGI("ADC DMA loop results: completed_rounds=%u channels_per_sequence=%u",
            (unsigned int)completed_rounds,
            (unsigned int)EXAMPLE_HAL_ADC_DMA_LOOP_CHANNEL_COUNT);

    for (round = 0U; round < completed_rounds; round++) {
        example_hal_adc_dma_loop_log_buffer("SEQ1",
                                            round,
                                            s_example_hal_adc_dma_loop_seq1_result[round],
                                            EXAMPLE_HAL_ADC_DMA_LOOP_CHANNEL_COUNT);
        example_hal_adc_dma_loop_log_buffer("SEQ2",
                                            round,
                                            s_example_hal_adc_dma_loop_seq2_result[round],
                                            EXAMPLE_HAL_ADC_DMA_LOOP_CHANNEL_COUNT);
    }
}

/*
 * Initialize the ADC instance, SEQ1/SEQ2 sequences, callbacks and IRQ once.
 * The two flags report partial progress so the caller can clean up on failure.
 */
static error_code_t example_hal_adc_dma_loop_bringup(hal_adc_handle_t *hadc,
                                                     adc_regs_t *adcx,
                                                     bool *adc_initialized,
                                                     bool *irq_registered)
{
    error_code_t ret;

    *adc_initialized = false;
    *irq_registered = false;

    ret = hal_adc_handle_init(hadc, adcx);
    if (ret != IM_OK) {
        return ret;
    }

    hadc->init.adc_clk_div = EXAMPLE_HAL_ADC_DMA_LOOP_CLK_DIV;
    hadc->init.seq1_cont_clk_div = EXAMPLE_HAL_ADC_DMA_LOOP_DELAY_CLK_DIV;
    hadc->init.seq1_delay_clk_div = EXAMPLE_HAL_ADC_DMA_LOOP_DELAY_CLK_DIV;
    hadc->init.seq2_delay_clk_div = EXAMPLE_HAL_ADC_DMA_LOOP_DELAY_CLK_DIV;
    hadc->init.soc_extra_cycle = EXAMPLE_HAL_ADC_DMA_LOOP_SOC_EXTRA_CYCLE;

    ret = example_hal_adc_dma_loop_gpio_init(adcx);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_adc_init(hadc);
    if (ret != IM_OK) {
        return ret;
    }
    *adc_initialized = true;

    ret = example_hal_adc_dma_loop_callbacks_register(hadc);
    if (ret != IM_OK) {
        return ret;
    }

    ret = example_hal_adc_dma_loop_irq_register(hadc);
    if (ret != IM_OK) {
        return ret;
    }
    *irq_registered = true;

    ret = example_hal_adc_dma_loop_sequence_config(hadc,
                                                   HAL_ADC_SEQUENCE_1,
                                                   s_example_hal_adc_dma_loop_seq1_buffer,
                                                   s_example_hal_adc_dma_loop_seq1_desc);
    if (ret != IM_OK) {
        return ret;
    }

    return example_hal_adc_dma_loop_sequence_config(hadc,
                                                    HAL_ADC_SEQUENCE_2,
                                                    s_example_hal_adc_dma_loop_seq2_buffer,
                                                    s_example_hal_adc_dma_loop_seq2_desc);
}

static void example_hal_adc_dma_loop_teardown(adc_regs_t *adcx,
                                              hal_adc_handle_t *hadc,
                                              bool irq_registered,
                                              bool adc_initialized)
{
    if (irq_registered) {
        example_hal_adc_dma_loop_irq_unregister(adcx);
    }

    if (adc_initialized) {
        hal_adc_deinit(hadc);
    }
}

error_code_t example_hal_adc_dma_loop_run(void)
{
    adc_regs_t *adcx = EXAMPLE_HAL_ADC_DMA_LOOP_INSTANCE;
    hal_adc_handle_t hadc;
    bool adc_initialized = false;
    bool irq_registered = false;
    uint32_t round;
    uint32_t completed_rounds = 0U;
    error_code_t ret;

    memset(s_example_hal_adc_dma_loop_seq1_buffer,
           0,
           sizeof(s_example_hal_adc_dma_loop_seq1_buffer));
    memset(s_example_hal_adc_dma_loop_seq2_buffer,
           0,
           sizeof(s_example_hal_adc_dma_loop_seq2_buffer));
    memset(s_example_hal_adc_dma_loop_seq1_result,
           0,
           sizeof(s_example_hal_adc_dma_loop_seq1_result));
    memset(s_example_hal_adc_dma_loop_seq2_result,
           0,
           sizeof(s_example_hal_adc_dma_loop_seq2_result));

    IM_LOGI("ADC DMA loop example begin rounds=%u",
            (unsigned int)EXAMPLE_HAL_ADC_DMA_LOOP_ROUNDS);

    ret = example_hal_adc_dma_loop_bringup(&hadc,
                                           adcx,
                                           &adc_initialized,
                                           &irq_registered);
    if (ret != IM_OK) {
        goto out;
    }

    for (round = 0U; round < EXAMPLE_HAL_ADC_DMA_LOOP_ROUNDS; round++) {
        s_example_hal_adc_dma_loop_seq1_done = false;
        s_example_hal_adc_dma_loop_seq2_done = false;
        s_example_hal_adc_dma_loop_error = false;

        ret = hal_adc_start_multi_it(&hadc, EXAMPLE_HAL_ADC_DMA_LOOP_SEQ_MASK);
        if (ret != IM_OK) {
            IM_LOGE("ADC DMA loop example: round %u start failed ret=%d",
                    (unsigned int)round,
                    (int)ret);
            break;
        }

        ret = example_hal_adc_dma_loop_wait_done(&hadc);
        if (ret != IM_OK) {
            IM_LOGE("ADC DMA loop example: round %u wait failed ret=%d",
                    (unsigned int)round,
                    (int)ret);
            break;
        }

        /* Copy this round's samples into the preset result array. */
        memcpy(s_example_hal_adc_dma_loop_seq1_result[round],
               s_example_hal_adc_dma_loop_seq1_buffer,
               sizeof(s_example_hal_adc_dma_loop_seq1_result[round]));
        memcpy(s_example_hal_adc_dma_loop_seq2_result[round],
               s_example_hal_adc_dma_loop_seq2_buffer,
               sizeof(s_example_hal_adc_dma_loop_seq2_result[round]));

        /*
         * Stop the sequences so the HAL clears its active-sequence/DMA state and
         * the next round can start again. The sequence and DMA configuration
         * (including descriptor storage) is kept for the next start.
         */
        ret = hal_adc_stop_multi_it(&hadc, EXAMPLE_HAL_ADC_DMA_LOOP_SEQ_MASK);
        if (ret != IM_OK) {
            IM_LOGE("ADC DMA loop example: round %u stop failed ret=%d",
                    (unsigned int)round,
                    (int)ret);
            break;
        }

        completed_rounds++;
    }

    example_hal_adc_dma_loop_log_results(completed_rounds);

out:
    example_hal_adc_dma_loop_teardown(adcx, &hadc, irq_registered, adc_initialized);

    if (ret == IM_OK) {
        IM_LOGI("ADC DMA loop example end");
    }

    return ret;
}

/*
 * ============================ Soak mode ==================================
 *
 * The soak mode repeats the sampling task for a long time and makes a stall
 * visible in the log two ways:
 *   1. a per-round timeout logs an explicit hang line (with an ADC/DMA state
 *      snapshot) and keeps counting, so "did it hang?" is answered directly;
 *   2. a periodic heartbeat shows liveness, so a missing heartbeat (or a log
 *      that stops) shows where in time the loop stalled.
 */

static error_code_t example_hal_adc_dma_loop_wait_round(hal_adc_handle_t *hadc,
                                                        uint32_t timeout_ms,
                                                        uint32_t *seq1_done_out,
                                                        uint32_t *seq2_done_out)
{
    uint32_t start_ms = sys_time_get_ms();

    for (;;) {
        if (s_example_hal_adc_dma_loop_seq1_done &&
            s_example_hal_adc_dma_loop_seq2_done) {
            *seq1_done_out = 1U;
            *seq2_done_out = 1U;
            return IM_OK;
        }

        if (s_example_hal_adc_dma_loop_error) {
            *seq1_done_out = s_example_hal_adc_dma_loop_seq1_done ? 1U : 0U;
            *seq2_done_out = s_example_hal_adc_dma_loop_seq2_done ? 1U : 0U;
            IM_LOGE("ADC DMA loop soak: ADC error_code=0x%08lx",
                    (unsigned long)hal_adc_error_get(hadc));
            return IM_ERR_NOT_READY;
        }

        if ((timeout_ms != 0U) &&
            ((sys_time_get_ms() - start_ms) >= timeout_ms)) {
            *seq1_done_out = s_example_hal_adc_dma_loop_seq1_done ? 1U : 0U;
            *seq2_done_out = s_example_hal_adc_dma_loop_seq2_done ? 1U : 0U;
            return IM_ERR_TIMEOUT;
        }
    }
}

static void example_hal_adc_dma_loop_buffer_stats(const uint32_t *buffer,
                                                  uint32_t sample_count,
                                                  uint32_t *nonzero_out,
                                                  uint32_t *checksum_out,
                                                  uint32_t *sum_out)
{
    uint32_t i;
    uint32_t nonzero = 0U;
    uint32_t checksum = 2166136261UL; /* FNV-1a offset basis. */
    uint32_t sum = 0U;

    for (i = 0U; i < sample_count; i++) {
        uint32_t value = buffer[i] & EXAMPLE_HAL_ADC_DMA_LOOP_SAMPLE_VALUE_MASK;

        sum += value;
        if (value != 0U) {
            nonzero++;
        }
        checksum = (checksum ^ value) * 16777619UL;
    }

    *nonzero_out = nonzero;
    *checksum_out = checksum;
    *sum_out = sum;
}

static void example_hal_adc_dma_loop_soak_history_reset(void)
{
    memset(s_example_hal_adc_dma_loop_soak_history,
           0xFF,
           sizeof(s_example_hal_adc_dma_loop_soak_history));
    s_example_hal_adc_dma_loop_soak_history_write = 0U;
}

#if EXAMPLE_HAL_ADC_DMA_LOOP_SOAK_LOG_RCNT
static void example_hal_adc_dma_loop_soak_log_rcnt(
    const char *phase,
    hal_adc_handle_t *hadc,
    uint32_t runtime_ms,
    uint32_t *seq1_last,
    uint32_t *seq2_last)
{
    uint32_t seq1 = 0U;
    uint32_t seq2 = 0U;
    uint32_t seq1_delta;
    uint32_t seq2_delta;

    (void)hal_adc_dma_read_counter_get(hadc,
                                       (uint32_t)HAL_ADC_SEQUENCE_1,
                                       &seq1);
    (void)hal_adc_dma_read_counter_get(hadc,
                                       (uint32_t)HAL_ADC_SEQUENCE_2,
                                       &seq2);
    seq1_delta = (seq1 - *seq1_last) & 0xFFFFU;
    seq2_delta = (seq2 - *seq2_last) & 0xFFFFU;
    IM_LOGI("ADC DMA loop soak: phase=rcnt %s ms=%lu "
            "seq1=0x%08lx seq1_delta=%lu seq2=0x%08lx seq2_delta=%lu",
            phase,
            (unsigned long)runtime_ms,
            (unsigned long)seq1,
            (unsigned long)seq1_delta,
            (unsigned long)seq2,
            (unsigned long)seq2_delta);
    *seq1_last = seq1;
    *seq2_last = seq2;
}
#endif

/*
 * Verify that each DMA word still carries the channel that matches its rank.
 * The sequence is configured with channel_number_enable, so the embedded
 * channel field is deterministic and a mismatch means the buffer no longer
 * holds the data this configuration should have produced.
 */
static uint32_t example_hal_adc_dma_loop_soak_channel_mismatch_count(
    const uint32_t *buffer)
{
    uint32_t index;
    uint32_t mismatches = 0U;

    for (index = 0U; index < EXAMPLE_HAL_ADC_DMA_LOOP_CHANNEL_COUNT; index++) {
        uint32_t channel =
            (buffer[index] >> EXAMPLE_HAL_ADC_DMA_LOOP_SAMPLE_CHANNEL_SHIFT) &
            EXAMPLE_HAL_ADC_DMA_LOOP_SAMPLE_CHANNEL_MASK;

        if (channel != (uint32_t)s_example_hal_adc_dma_loop_channels[index]) {
            mismatches++;
        }
    }

    return mismatches;
}

static void example_hal_adc_dma_loop_soak_history_store(uint32_t round,
                                                        uint32_t elapsed_ms)
{
    example_hal_adc_dma_loop_soak_round_t *entry =
        &s_example_hal_adc_dma_loop_soak_history[
            s_example_hal_adc_dma_loop_soak_history_write];

    entry->round = round;
    entry->elapsed_ms = elapsed_ms;
    memcpy(entry->seq1,
           s_example_hal_adc_dma_loop_seq1_buffer,
           sizeof(entry->seq1));
    memcpy(entry->seq2,
           s_example_hal_adc_dma_loop_seq2_buffer,
           sizeof(entry->seq2));

    s_example_hal_adc_dma_loop_soak_history_write =
        (s_example_hal_adc_dma_loop_soak_history_write + 1U) %
        EXAMPLE_HAL_ADC_DMA_LOOP_SOAK_HISTORY;
}

/*
 * Compare the two most recently stored rounds. Byte-identical results mean the
 * buffer did not change; that is a strong hint that the DMA stopped writing,
 * but a genuinely constant analog input looks the same, so the caller treats
 * this as informational only.
 */
static bool example_hal_adc_dma_loop_soak_history_last_rounds_identical(void)
{
    uint32_t newest =
        (s_example_hal_adc_dma_loop_soak_history_write +
         EXAMPLE_HAL_ADC_DMA_LOOP_SOAK_HISTORY - 1U) %
        EXAMPLE_HAL_ADC_DMA_LOOP_SOAK_HISTORY;
    uint32_t previous =
        (s_example_hal_adc_dma_loop_soak_history_write +
         EXAMPLE_HAL_ADC_DMA_LOOP_SOAK_HISTORY - 2U) %
        EXAMPLE_HAL_ADC_DMA_LOOP_SOAK_HISTORY;
    const example_hal_adc_dma_loop_soak_round_t *newest_entry =
        &s_example_hal_adc_dma_loop_soak_history[newest];
    const example_hal_adc_dma_loop_soak_round_t *previous_entry =
        &s_example_hal_adc_dma_loop_soak_history[previous];

    if ((newest_entry->round == UINT32_MAX) ||
        (previous_entry->round == UINT32_MAX) ||
        (newest_entry->round != (previous_entry->round + 1U))) {
        return false;
    }

    return (memcmp(newest_entry->seq1,
                   previous_entry->seq1,
                   sizeof(newest_entry->seq1)) == 0) &&
           (memcmp(newest_entry->seq2,
                   previous_entry->seq2,
                   sizeof(newest_entry->seq2)) == 0);
}

/* Chronological dump of the stored rounds, oldest first. */
static void example_hal_adc_dma_loop_soak_history_dump(const char *reason)
{
    uint32_t index;

    IM_LOGE("ADC DMA loop soak: phase=history reason=%s slots=%u",
            reason,
            (unsigned int)EXAMPLE_HAL_ADC_DMA_LOOP_SOAK_HISTORY);

    for (index = 0U; index < EXAMPLE_HAL_ADC_DMA_LOOP_SOAK_HISTORY; index++) {
        const example_hal_adc_dma_loop_soak_round_t *entry =
            &s_example_hal_adc_dma_loop_soak_history[
                (s_example_hal_adc_dma_loop_soak_history_write + index) %
                EXAMPLE_HAL_ADC_DMA_LOOP_SOAK_HISTORY];

        if (entry->round == UINT32_MAX) {
            continue;
        }

        IM_LOGI("ADC DMA loop soak: phase=history round=%u elapsed_ms=%u",
                (unsigned int)entry->round,
                (unsigned int)entry->elapsed_ms);
        example_hal_adc_dma_loop_log_buffer("SEQ1",
                                            entry->round,
                                            entry->seq1,
                                            EXAMPLE_HAL_ADC_DMA_LOOP_CHANNEL_COUNT);
        example_hal_adc_dma_loop_log_buffer("SEQ2",
                                            entry->round,
                                            entry->seq2,
                                            EXAMPLE_HAL_ADC_DMA_LOOP_CHANNEL_COUNT);
    }
}

/* One compact line per stored round, for the end-of-run summary. */
static void example_hal_adc_dma_loop_soak_history_summary(void)
{
    uint32_t index;

    for (index = 0U; index < EXAMPLE_HAL_ADC_DMA_LOOP_SOAK_HISTORY; index++) {
        const example_hal_adc_dma_loop_soak_round_t *entry =
            &s_example_hal_adc_dma_loop_soak_history[
                (s_example_hal_adc_dma_loop_soak_history_write + index) %
                EXAMPLE_HAL_ADC_DMA_LOOP_SOAK_HISTORY];
        uint32_t nonzero1 = 0U;
        uint32_t checksum1 = 0U;
        uint32_t sum1 = 0U;
        uint32_t nonzero2 = 0U;
        uint32_t checksum2 = 0U;
        uint32_t sum2 = 0U;

        if (entry->round == UINT32_MAX) {
            continue;
        }

        example_hal_adc_dma_loop_buffer_stats(entry->seq1,
                                              EXAMPLE_HAL_ADC_DMA_LOOP_CHANNEL_COUNT,
                                              &nonzero1,
                                              &checksum1,
                                              &sum1);
        example_hal_adc_dma_loop_buffer_stats(entry->seq2,
                                              EXAMPLE_HAL_ADC_DMA_LOOP_CHANNEL_COUNT,
                                              &nonzero2,
                                              &checksum2,
                                              &sum2);
        IM_LOGI("ADC DMA loop soak: phase=history round=%u elapsed_ms=%u "
                "seq1_nonzero=%lu seq1_checksum=0x%08lx "
                "seq2_nonzero=%lu seq2_checksum=0x%08lx avg_mv=%lu",
                (unsigned int)entry->round,
                (unsigned int)entry->elapsed_ms,
                (unsigned long)nonzero1,
                (unsigned long)checksum1,
                (unsigned long)nonzero2,
                (unsigned long)checksum2,
                (unsigned long)adc_raw_to_mv(
                    (sum1 + sum2) /
                    (2U * EXAMPLE_HAL_ADC_DMA_LOOP_CHANNEL_COUNT),
                    ADC_VREF_MV_DEFAULT));
    }
}

static void example_hal_adc_dma_loop_log_fault(const char *event,
                                               hal_adc_handle_t *hadc,
                                               uint32_t round,
                                               uint32_t elapsed_ms,
                                               uint32_t seq1_done,
                                               uint32_t seq2_done,
                                               int32_t ret)
{
    hal_adc_state_t state = HAL_ADC_STATE_RESET;

    (void)hal_adc_state_get(hadc, &state);

    IM_LOGE("ADC DMA loop soak: phase=run event=%s round=%u elapsed_ms=%u ret=%d "
            "seq1_done=%u seq2_done=%u active_mask=0x%08lx state=%u "
            "error=0x%08lx dma1_active=%u dma2_active=%u dma1_mode=%u dma2_mode=%u",
            event,
            (unsigned int)round,
            (unsigned int)elapsed_ms,
            (int)ret,
            (unsigned int)seq1_done,
            (unsigned int)seq2_done,
            (unsigned long)hal_adc_active_sequence_mask_get(hadc),
            (unsigned int)state,
            (unsigned long)hal_adc_error_get(hadc),
            (unsigned int)hadc->seq1_dma_active,
            (unsigned int)hadc->seq2_dma_active,
            (unsigned int)hadc->seq1_dma_mode,
            (unsigned int)hadc->seq2_dma_mode);
}

error_code_t example_hal_adc_dma_loop_soak_get_default_config(
    example_hal_adc_dma_loop_soak_config_t *config_out)
{
    if (config_out == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    config_out->runtime_seconds = 0U;
    config_out->round_timeout_ms = 1000U;
    config_out->heartbeat_interval_ms = 5000U;
    config_out->max_consecutive_hangs = 0U;
    config_out->recovery_enable = 1U;
    return IM_OK;
}

typedef struct {
    uint32_t round;
    uint32_t ok_rounds;
    uint32_t hang_rounds;
    uint32_t error_rounds;
    uint32_t consecutive_hangs;
    uint32_t last_round_ms;
    uint32_t max_round_ms;
    uint32_t last_nonzero;
    uint32_t last_checksum;
    uint32_t last_avg_mv;
    uint32_t channel_mismatch_rounds;
    uint32_t channel_mismatch_words;
    uint32_t unchanged_rounds;
    bool history_dumped;
    bool channel_mismatch_logged;
    bool unchanged_logged;
#if EXAMPLE_HAL_ADC_DMA_LOOP_SOAK_LOG_RCNT
    uint32_t last_seq1_dma_rcnt;
    uint32_t last_seq2_dma_rcnt;
    bool first_round_rcnt_logged;
#endif
} example_hal_adc_dma_loop_soak_state_t;

/* Summarise and validate the two DMA buffers of one completed round. */
static void example_hal_adc_dma_loop_soak_validate(
    example_hal_adc_dma_loop_soak_state_t *state,
    uint32_t elapsed_ms)
{
    uint32_t nonzero1 = 0U;
    uint32_t checksum1 = 0U;
    uint32_t sum1 = 0U;
    uint32_t nonzero2 = 0U;
    uint32_t checksum2 = 0U;
    uint32_t sum2 = 0U;
    uint32_t mismatches;

    state->last_round_ms = elapsed_ms;
    if (elapsed_ms > state->max_round_ms) {
        state->max_round_ms = elapsed_ms;
    }

    example_hal_adc_dma_loop_buffer_stats(s_example_hal_adc_dma_loop_seq1_buffer,
                                          EXAMPLE_HAL_ADC_DMA_LOOP_CHANNEL_COUNT,
                                          &nonzero1,
                                          &checksum1,
                                          &sum1);
    example_hal_adc_dma_loop_buffer_stats(s_example_hal_adc_dma_loop_seq2_buffer,
                                          EXAMPLE_HAL_ADC_DMA_LOOP_CHANNEL_COUNT,
                                          &nonzero2,
                                          &checksum2,
                                          &sum2);
    state->last_nonzero = nonzero1 + nonzero2;
    state->last_checksum = checksum1 ^ checksum2;
    state->last_avg_mv = adc_raw_to_mv(
        (sum1 + sum2) / (2U * EXAMPLE_HAL_ADC_DMA_LOOP_CHANNEL_COUNT),
        ADC_VREF_MV_DEFAULT);

    /* Keep the raw samples of the most recent rounds. */
    example_hal_adc_dma_loop_soak_history_store(state->round, elapsed_ms);

    /* Online data checks. */
    mismatches =
        example_hal_adc_dma_loop_soak_channel_mismatch_count(
            s_example_hal_adc_dma_loop_seq1_buffer) +
        example_hal_adc_dma_loop_soak_channel_mismatch_count(
            s_example_hal_adc_dma_loop_seq2_buffer);
    if (mismatches != 0U) {
        state->channel_mismatch_rounds++;
        state->channel_mismatch_words += mismatches;
        if (!state->channel_mismatch_logged) {
            state->channel_mismatch_logged = true;
            IM_LOGE("ADC DMA loop soak: phase=run "
                    "event=channel_mismatch round=%u mismatches=%u "
                    "seq1_rank0=0x%08lx seq2_rank0=0x%08lx",
                    (unsigned int)state->round,
                    (unsigned int)mismatches,
                    (unsigned long)s_example_hal_adc_dma_loop_seq1_buffer[0],
                    (unsigned long)s_example_hal_adc_dma_loop_seq2_buffer[0]);
        }
    }
    if (example_hal_adc_dma_loop_soak_history_last_rounds_identical()) {
        state->unchanged_rounds++;
        if (!state->unchanged_logged) {
            state->unchanged_logged = true;
            IM_LOGW("ADC DMA loop soak: phase=run "
                    "event=data_unchanged round=%u "
                    "note=buffer_identical_to_previous_round_"
                    "can_also_mean_dc_input",
                    (unsigned int)state->round);
        }
    }
}

/*
 * Run one soaking round and fold its outcome into @p state.
 *
 * @return true when the caller must stop the loop; @p reason_out then names the
 *         termination reason.
 */
static bool example_hal_adc_dma_loop_soak_round(
    hal_adc_handle_t *hadc,
    const example_hal_adc_dma_loop_soak_config_t *config,
    example_hal_adc_dma_loop_soak_state_t *state,
    const char **reason_out)
{
    uint32_t round_start_ms = sys_time_get_ms();
    uint32_t elapsed_ms;
    uint32_t seq1_done = 0U;
    uint32_t seq2_done = 0U;
    error_code_t ret;

    s_example_hal_adc_dma_loop_seq1_done = false;
    s_example_hal_adc_dma_loop_seq2_done = false;
    s_example_hal_adc_dma_loop_error = false;

    ret = hal_adc_start_multi_it(hadc, EXAMPLE_HAL_ADC_DMA_LOOP_SEQ_MASK);
    if (ret != IM_OK) {
        state->error_rounds++;
        example_hal_adc_dma_loop_log_fault(
            "start_failed",
            hadc,
            state->round,
            (uint32_t)(sys_time_get_ms() - round_start_ms),
            0U,
            0U,
            (int32_t)ret);
        if (!state->history_dumped) {
            state->history_dumped = true;
            example_hal_adc_dma_loop_soak_history_dump("start_failed");
        }
        if (!config->recovery_enable) {
            *reason_out = "start_failed";
            return true;
        }
        (void)hal_adc_stop_multi_it(hadc, EXAMPLE_HAL_ADC_DMA_LOOP_SEQ_MASK);
        sys_time_delay_ms(1U);
        return false;
    }

    ret = example_hal_adc_dma_loop_wait_round(hadc,
                                              config->round_timeout_ms,
                                              &seq1_done,
                                              &seq2_done);
    elapsed_ms = (uint32_t)(sys_time_get_ms() - round_start_ms);

    if (ret == IM_OK) {
        /*
         * Stop the round first so the DMA can no longer touch the buffers
         * while the CPU reads them, then analyse them.
         */
#if EXAMPLE_HAL_ADC_DMA_LOOP_SOAK_LOG_RCNT
        if (!state->first_round_rcnt_logged) {
            state->first_round_rcnt_logged = true;
            example_hal_adc_dma_loop_soak_log_rcnt(
                "first_round",
                hadc,
                elapsed_ms,
                &state->last_seq1_dma_rcnt,
                &state->last_seq2_dma_rcnt);
        }
#endif
        (void)hal_adc_stop_multi_it(hadc, EXAMPLE_HAL_ADC_DMA_LOOP_SEQ_MASK);

        example_hal_adc_dma_loop_soak_validate(state, elapsed_ms);

        state->ok_rounds++;
        state->consecutive_hangs = 0U;
        return false;
    }

    if (ret == IM_ERR_TIMEOUT) {
        state->hang_rounds++;
        state->consecutive_hangs++;
        example_hal_adc_dma_loop_log_fault("hang",
                                           hadc,
                                           state->round,
                                           elapsed_ms,
                                           seq1_done,
                                           seq2_done,
                                           (int32_t)ret);
        if (!state->history_dumped) {
            state->history_dumped = true;
            example_hal_adc_dma_loop_soak_history_dump("hang");
        }
    } else {
        state->error_rounds++;
        example_hal_adc_dma_loop_log_fault("error",
                                           hadc,
                                           state->round,
                                           elapsed_ms,
                                           seq1_done,
                                           seq2_done,
                                           (int32_t)ret);
        if (!state->history_dumped) {
            state->history_dumped = true;
            example_hal_adc_dma_loop_soak_history_dump("error");
        }
    }

    (void)hal_adc_stop_multi_it(hadc, EXAMPLE_HAL_ADC_DMA_LOOP_SEQ_MASK);

    if (!config->recovery_enable) {
        *reason_out = (ret == IM_ERR_TIMEOUT) ? "hang" : "error";
        return true;
    }
    if ((ret == IM_ERR_TIMEOUT) &&
        (config->max_consecutive_hangs != 0U) &&
        (state->consecutive_hangs >= config->max_consecutive_hangs)) {
        *reason_out = "hang_limit";
        return true;
    }
    sys_time_delay_ms(1U);
    return false;
}

/*
 * Print the periodic heartbeat when due and report whether the configured
 * runtime has elapsed. @p runtime_ms_out always receives the current runtime.
 */
static bool example_hal_adc_dma_loop_soak_runtime_elapsed(
    hal_adc_handle_t *hadc,
    const example_hal_adc_dma_loop_soak_config_t *config,
    example_hal_adc_dma_loop_soak_state_t *state,
    uint32_t start_ms,
    uint32_t *heartbeat_ms,
    uint32_t *runtime_ms_out)
{
    uint32_t now_ms = sys_time_get_ms();

    *runtime_ms_out = (uint32_t)(now_ms - start_ms);

    if ((config->heartbeat_interval_ms != 0U) &&
        ((uint32_t)(now_ms - *heartbeat_ms) >= config->heartbeat_interval_ms)) {
        IM_LOGI("ADC DMA loop soak: phase=run heartbeat ms=%lu rounds=%lu "
                "ok=%lu hangs=%lu errors=%lu last_round_ms=%lu max_round_ms=%lu "
                "nonzero=%lu checksum=0x%08lx avg_mv=%lu ch_mismatch_rounds=%lu "
                "ch_mismatch_words=%lu unchanged_rounds=%lu",
                (unsigned long)*runtime_ms_out,
                (unsigned long)state->round,
                (unsigned long)state->ok_rounds,
                (unsigned long)state->hang_rounds,
                (unsigned long)state->error_rounds,
                (unsigned long)state->last_round_ms,
                (unsigned long)state->max_round_ms,
                (unsigned long)state->last_nonzero,
                (unsigned long)state->last_checksum,
                (unsigned long)state->last_avg_mv,
                (unsigned long)state->channel_mismatch_rounds,
                (unsigned long)state->channel_mismatch_words,
                (unsigned long)state->unchanged_rounds);
#if EXAMPLE_HAL_ADC_DMA_LOOP_SOAK_LOG_RCNT
        example_hal_adc_dma_loop_soak_log_rcnt("heartbeat",
                                               hadc,
                                               *runtime_ms_out,
                                               &state->last_seq1_dma_rcnt,
                                               &state->last_seq2_dma_rcnt);
#endif
        *heartbeat_ms = now_ms;
    }

    return (config->runtime_seconds != 0U) &&
           (*runtime_ms_out >= (config->runtime_seconds * 1000U));
}

/* Clear the soak buffers and per-run flags before the first round. */
static void example_hal_adc_dma_loop_soak_reset(void)
{
    memset(s_example_hal_adc_dma_loop_seq1_buffer,
           0,
           sizeof(s_example_hal_adc_dma_loop_seq1_buffer));
    memset(s_example_hal_adc_dma_loop_seq2_buffer,
           0,
           sizeof(s_example_hal_adc_dma_loop_seq2_buffer));
    s_example_hal_adc_dma_loop_seq1_done = false;
    s_example_hal_adc_dma_loop_seq2_done = false;
    s_example_hal_adc_dma_loop_error = false;
    example_hal_adc_dma_loop_soak_history_reset();
}

/* Log the final counters plus the raw history snapshot. */
static void example_hal_adc_dma_loop_soak_log_summary(
    const example_hal_adc_dma_loop_soak_state_t *state,
    const char *termination_reason,
    uint32_t runtime_ms,
    error_code_t ret)
{
    IM_LOGI("ADC DMA loop soak: phase=summary result=%s ret=%d reason=%s "
            "runtime_ms=%lu rounds=%lu ok=%lu hangs=%lu errors=%lu "
            "ch_mismatch_rounds=%lu ch_mismatch_words=%lu unchanged_rounds=%lu "
            "last_round_ms=%lu max_round_ms=%lu nonzero=%lu checksum=0x%08lx "
            "avg_mv=%lu",
            (ret == IM_OK) ? "PASS" : "FAIL",
            (int)ret,
            termination_reason,
            (unsigned long)runtime_ms,
            (unsigned long)state->round,
            (unsigned long)state->ok_rounds,
            (unsigned long)state->hang_rounds,
            (unsigned long)state->error_rounds,
            (unsigned long)state->channel_mismatch_rounds,
            (unsigned long)state->channel_mismatch_words,
            (unsigned long)state->unchanged_rounds,
            (unsigned long)state->last_round_ms,
            (unsigned long)state->max_round_ms,
            (unsigned long)state->last_nonzero,
            (unsigned long)state->last_checksum,
            (unsigned long)state->last_avg_mv);

    example_hal_adc_dma_loop_soak_history_summary();
}

error_code_t example_hal_adc_dma_loop_soak_run(
    const example_hal_adc_dma_loop_soak_config_t *config)
{
    adc_regs_t *adcx = EXAMPLE_HAL_ADC_DMA_LOOP_INSTANCE;
    hal_adc_handle_t hadc;
    bool adc_initialized = false;
    bool irq_registered = false;
    example_hal_adc_dma_loop_soak_state_t state = {0};
    uint32_t start_ms;
    uint32_t heartbeat_ms;
    uint32_t runtime_ms = 0U;
    const char *termination_reason = "startup_failure";
    error_code_t ret;

    if (config == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    if (!sys_time_is_initialized()) {
        return IM_ERR_NOT_READY;
    }

    example_hal_adc_dma_loop_soak_reset();

    IM_LOGI("ADC DMA loop soak: phase=config runtime_seconds=%lu "
            "round_timeout_ms=%lu heartbeat_interval_ms=%lu "
            "max_consecutive_hangs=%lu recovery_enable=%u",
            (unsigned long)config->runtime_seconds,
            (unsigned long)config->round_timeout_ms,
            (unsigned long)config->heartbeat_interval_ms,
            (unsigned long)config->max_consecutive_hangs,
            (unsigned int)config->recovery_enable);

    ret = example_hal_adc_dma_loop_bringup(&hadc,
                                           adcx,
                                           &adc_initialized,
                                           &irq_registered);
    if (ret != IM_OK) {
        IM_LOGE("ADC DMA loop soak: phase=init status=failed ret=%d",
                (int)ret);
        example_hal_adc_dma_loop_teardown(adcx,
                                          &hadc,
                                          irq_registered,
                                          adc_initialized);
        return ret;
    }
    IM_LOGI("ADC DMA loop soak: phase=init status=ready");

    start_ms = sys_time_get_ms();
    heartbeat_ms = start_ms;
    termination_reason = "runtime_active";
    IM_LOGI("ADC DMA loop soak: phase=run status=started");
#if EXAMPLE_HAL_ADC_DMA_LOOP_SOAK_LOG_RCNT
    example_hal_adc_dma_loop_soak_log_rcnt("baseline",
                                           &hadc,
                                           0U,
                                           &state.last_seq1_dma_rcnt,
                                           &state.last_seq2_dma_rcnt);
#endif

    for (;;) {
        if (example_hal_adc_dma_loop_soak_round(&hadc,
                                                config,
                                                &state,
                                                &termination_reason)) {
            break;
        }

        state.round++;

        if (example_hal_adc_dma_loop_soak_runtime_elapsed(&hadc,
                                                          config,
                                                          &state,
                                                          start_ms,
                                                          &heartbeat_ms,
                                                          &runtime_ms)) {
            termination_reason = "runtime_reached";
            break;
        }
    }

#if EXAMPLE_HAL_ADC_DMA_LOOP_SOAK_LOG_RCNT
    if (adc_initialized) {
        example_hal_adc_dma_loop_soak_log_rcnt("final",
                                               &hadc,
                                               runtime_ms,
                                               &state.last_seq1_dma_rcnt,
                                               &state.last_seq2_dma_rcnt);
    }
#endif
    example_hal_adc_dma_loop_teardown(adcx,
                                      &hadc,
                                      irq_registered,
                                      adc_initialized);

    ret = ((state.hang_rounds == 0U) && (state.error_rounds == 0U) &&
           (state.channel_mismatch_rounds == 0U)) ? IM_OK : IM_ERR_HARDWARE;
    example_hal_adc_dma_loop_soak_log_summary(&state,
                                              termination_reason,
                                              runtime_ms,
                                              ret);

    return ret;
}
