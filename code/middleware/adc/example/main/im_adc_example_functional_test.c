#include "im_adc.h"
#include "hal_gpio.h"
#include "im_log.h"
#include "os/os.h"

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

/* ADC0 CH0 and CH1 are routed to GPIOC0 and GPIOC1 on the FPGA board. */
#define IM_ADC_EXAMPLE_TEST_CHANNEL_COUNT           2U
#define IM_ADC_EXAMPLE_TEST_SINGLE_CAPACITY         4U
#define IM_ADC_EXAMPLE_TEST_FINITE_CAPACITY         8U
#define IM_ADC_EXAMPLE_TEST_CONTINUOUS_CAPACITY     256U
#define IM_ADC_EXAMPLE_TEST_WAIT_TIMEOUT_MS         1000U
#define IM_ADC_EXAMPLE_TEST_SAMPLE_VALUE_MASK       0x0FFFU

typedef struct {
    volatile uint32_t complete_count;
    volatile uint32_t frame_ready_count;
    volatile uint32_t stopped_count;
    volatile uint32_t monitor_low_count;
    volatile uint32_t monitor_high_count;
    volatile uint32_t error_count;
    volatile uint32_t last_sample_count;
    volatile uint32_t last_error_flags;
    volatile uint32_t last_monitor_low_flags;
    volatile uint32_t last_monitor_high_flags;
} im_adc_example_test_event_context_t;

static const uint8_t s_im_adc_example_test_channels[IM_ADC_EXAMPLE_TEST_CHANNEL_COUNT] = {
    0U,
    1U,
};

static uint32_t s_im_adc_example_test_single_buffer[IM_ADC_EXAMPLE_TEST_SINGLE_CAPACITY]
    __attribute__((aligned(4)));
static uint32_t s_im_adc_example_test_finite_buffer[IM_ADC_EXAMPLE_TEST_FINITE_CAPACITY]
    __attribute__((aligned(4)));
static uint32_t s_im_adc_example_test_continuous_buffer[IM_ADC_EXAMPLE_TEST_CONTINUOUS_CAPACITY]
    __attribute__((aligned(4)));

static void im_adc_example_test_dma_seq1_snapshot(const im_adc_t *dev,
                                           const char *stage)
{
    const adc_regs_t *adcx;
    const hal_dma_handle_t *dma;
    const dma_regs_t *pdma;

    if ((dev == NULL) || (stage == NULL)) {
        return;
    }

    adcx = dev->hal_handle.instance;
    if (adcx == NULL) {
        return;
    }

    dma = &dev->hal_handle.seq1_dma;
    IM_LOGI("ADC MID test: SEQ1 DMA %s cr=0x%08lx cnr0=0x%08lx "
            "dcr=0x%08lx cont0=0x%08lx",
            stage,
            (unsigned long)adcx->seq1_cr,
            (unsigned long)adcx->seq1_cnr0,
            (unsigned long)adcx->seq1_dcr,
            (unsigned long)adcx->seq1_cont_cr[0]);
    IM_LOGI("ADC MID test: SEQ1 DMA %s sr=0x%08lx ir=0x%08lx "
            "rcnt=0x%08lx dma_rcnt=0x%08lx hal_error=0x%08lx",
            stage,
            (unsigned long)adcx->sr,
            (unsigned long)adcx->ir,
            (unsigned long)adcx->seq1_rcnt,
            (unsigned long)adcx->seq1_dma_rcnt,
            (unsigned long)hal_adc_error_get(&dev->hal_handle));
    IM_LOGI("ADC MID test: SEQ1 DMA %s state=%u active=%u controller=%lu "
            "channel=%lu desc=%lu/%lu src=0x%08lx dst=0x%08lx",
            stage,
            (unsigned int)dma->state,
            (unsigned int)dev->hal_handle.seq1_dma_active,
            (unsigned long)dma->controller_id,
            (unsigned long)dma->channel_id,
            (unsigned long)dma->descriptor_count,
            (unsigned long)dma->descriptor_capacity,
            (unsigned long)dma->src_start,
            (unsigned long)dma->dst_start);

    if ((dma->controller_id > 1U) ||
        (dma->channel_id >= HAL_DMA_CHANNEL_COUNT)) {
        return;
    }

    pdma = (dma->controller_id == 0U) ? PDMA0 : PDMA1;
    IM_LOGI("ADC MID test: SEQ1 DMA %s pdma_dmac=0x%08lx dsa=0x%08lx "
            "dta=0x%08lx dtc=0x%08lx drt=0x%08lx dcs=0x%08lx dcm=0x%08lx",
            stage,
            (unsigned long)pdma->dmac,
            (unsigned long)pdma->channel[dma->channel_id].dsa,
            (unsigned long)pdma->channel[dma->channel_id].dta,
            (unsigned long)pdma->channel[dma->channel_id].dtc,
            (unsigned long)pdma->channel[dma->channel_id].drt,
            (unsigned long)pdma->channel[dma->channel_id].dcs,
            (unsigned long)pdma->channel[dma->channel_id].dcm);
}

static void im_adc_example_test_event_callback(im_adc_t *dev,
                                        im_adc_event_t event,
                                        const im_adc_event_info_t *info,
                                        void *user_ctx)
{
    im_adc_example_test_event_context_t *context =
        (im_adc_example_test_event_context_t *)user_ctx;

    (void)dev;
    if ((context == NULL) || (info == NULL)) {
        return;
    }

    context->last_sample_count = info->sample_count;
    context->last_error_flags = info->error_flags;
    context->last_monitor_low_flags = info->monitor_low_flags;
    context->last_monitor_high_flags = info->monitor_high_flags;

    switch (event) {
    case IM_ADC_EVENT_COMPLETE:
        context->complete_count++;
        break;
    case IM_ADC_EVENT_FRAME_READY:
        context->frame_ready_count++;
        break;
    case IM_ADC_EVENT_STOPPED:
        context->stopped_count++;
        break;
    case IM_ADC_EVENT_MONITOR_LOW:
        context->monitor_low_count++;
        break;
    case IM_ADC_EVENT_MONITOR_HIGH:
        context->monitor_high_count++;
        break;
    case IM_ADC_EVENT_ERROR:
        context->error_count++;
        break;
    default:
        break;
    }
}

static error_code_t im_adc_example_test_expect_status(const char *step,
                                                error_code_t actual,
                                                error_code_t expected)
{
    if (actual != expected) {
        IM_LOGE("ADC MID test: %s expected=%d actual=%d",
                step,
                (int)expected,
                (int)actual);
        return IM_ERR_UNKNOWN;
    }

    return IM_OK;
}

static error_code_t im_adc_example_test_expect_true(const char *step, bool condition)
{
    if (!condition) {
        IM_LOGE("ADC MID test: %s failed", step);
        return IM_ERR_UNKNOWN;
    }

    return IM_OK;
}

static void im_adc_example_test_state_pair_log(const char *stage,
                                               const im_adc_t *dev)
{
    hal_adc_state_t hal_state;
    error_code_t ret;
    uint32_t active_mask;

    if ((stage == NULL) || (dev == NULL)) {
        return;
    }

    ret = hal_adc_state_get(&dev->hal_handle, &hal_state);
    active_mask = hal_adc_active_sequence_mask_get(&dev->hal_handle);
    if (ret != IM_OK) {
        IM_LOGE("ADC MID test: %s MID state=%u status=%d errors=0x%08lx; "
                "HAL state read failed ret=%d",
                stage,
                (unsigned int)im_adc_get_state(dev),
                (int)im_adc_get_last_status(dev),
                (unsigned long)im_adc_get_error(dev),
                (int)ret);
        return;
    }

    IM_LOGE("ADC MID test: %s MID state=%u status=%d errors=0x%08lx; "
            "HAL state=%u active=0x%lx errors=0x%08lx",
            stage,
            (unsigned int)im_adc_get_state(dev),
            (int)im_adc_get_last_status(dev),
            (unsigned long)im_adc_get_error(dev),
            (unsigned int)hal_state,
            (unsigned long)active_mask,
            (unsigned long)hal_adc_error_get(&dev->hal_handle));
}

static error_code_t im_adc_example_test_state_pair_check(
    const char *step,
    const im_adc_t *dev,
    im_adc_state_t expected_mid_state,
    hal_adc_state_t expected_hal_state,
    uint32_t expected_active_mask)
{
    hal_adc_state_t hal_state;
    error_code_t ret;
    uint32_t active_mask;
    im_adc_state_t mid_state;

    if ((step == NULL) || (dev == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }

    ret = hal_adc_state_get(&dev->hal_handle, &hal_state);
    if (ret != IM_OK) {
        IM_LOGE("ADC MID test: %s HAL state read failed ret=%d",
                step, (int)ret);
        return ret;
    }

    mid_state = im_adc_get_state(dev);
    active_mask = hal_adc_active_sequence_mask_get(&dev->hal_handle);
    if ((mid_state != expected_mid_state) ||
        (hal_state != expected_hal_state) ||
        (active_mask != expected_active_mask)) {
        IM_LOGE("ADC MID test: %s state mismatch: MID expected=%u actual=%u; "
                "HAL expected=%u actual=%u; active expected=0x%lx actual=0x%lx",
                step,
                (unsigned int)expected_mid_state,
                (unsigned int)mid_state,
                (unsigned int)expected_hal_state,
                (unsigned int)hal_state,
                (unsigned long)expected_active_mask,
                (unsigned long)active_mask);
        im_adc_example_test_state_pair_log(step, dev);
        return IM_ERR_UNKNOWN;
    }

    return IM_OK;
}

/* Capture the ADC/DMA state after a continuous-mode failure before teardown. */
static void im_adc_example_test_dma_continuous_dump(const im_adc_t *dev,
                                             const im_adc_example_test_event_context_t *context)
{
    const adc_regs_t *adcx;
    hal_dma_event_info_t dma_event;

    if ((dev == NULL) || (context == NULL)) {
        return;
    }

    im_adc_example_test_state_pair_log("DMA continuous failure", dev);
    adcx = dev->hal_handle.instance;
    if (adcx == NULL) {
        return;
    }

    IM_LOGE("ADC MID test: DMA continuous callback samples=%lu errors=0x%08lx",
            (unsigned long)context->last_sample_count,
            (unsigned long)context->last_error_flags);
    IM_LOGE("ADC MID test: SEQ1 cr=0x%08lx dcr=0x%08lx fifo_count=%lu",
            (unsigned long)adcx->seq1_cr,
            (unsigned long)adcx->seq1_dcr,
            (unsigned long)(adcx->seq1_dcr & ADC_SEQ1_DCR_FIFO_CNT_MASK));
    IM_LOGE("ADC MID test: SEQ1 rcnt=0x%08lx dma_rcnt=0x%08lx "
            "dma_state=%u dma_active=%u dma_controller=%lu dma_channel=%lu",
            (unsigned long)adcx->seq1_rcnt,
            (unsigned long)adcx->seq1_dma_rcnt,
            (unsigned int)dev->hal_handle.seq1_dma.state,
            (unsigned int)dev->hal_handle.seq1_dma_active,
            (unsigned long)dev->hal_handle.seq1_dma.controller_id,
            (unsigned long)dev->hal_handle.seq1_dma.channel_id);
    if (hal_dma_get_last_event(&dev->hal_handle.seq1_dma, &dma_event) == IM_OK) {
        IM_LOGE("ADC MID test: SEQ1 DMA event type=%u index=%lu advance=%lu "
                "index_valid=%u coalesced=%u normal_pending=%u desc_pending=%u",
                (unsigned int)dma_event.type,
                (unsigned long)dma_event.descriptor_index,
                (unsigned long)dma_event.descriptor_advance,
                dma_event.descriptor_index_valid ? 1U : 0U,
                dma_event.descriptor_events_coalesced ? 1U : 0U,
                dma_event.normal_irq_pending ? 1U : 0U,
                dma_event.descriptor_irq_pending ? 1U : 0U);
    }
    im_adc_example_test_dma_seq1_snapshot(dev, "after error cleanup");
}

/* Capture SEQ2/DMA state when a one-frame DMA request does not complete. */
static void im_adc_example_test_dma_seq2_dump(const im_adc_t *dev,
                                       const im_adc_example_test_event_context_t *context)
{
    const adc_regs_t *adcx;

    if ((dev == NULL) || (context == NULL)) {
        return;
    }

    im_adc_example_test_state_pair_log("DMA SEQ2 failure", dev);
    adcx = dev->hal_handle.instance;
    if (adcx == NULL) {
        return;
    }

    IM_LOGE("ADC MID test: DMA SEQ2 callback samples=%lu errors=0x%08lx",
            (unsigned long)context->last_sample_count,
            (unsigned long)context->last_error_flags);
    IM_LOGE("ADC MID test: SEQ2 cr=0x%08lx dcr=0x%08lx fifo_count=%lu",
            (unsigned long)adcx->seq2_cr,
            (unsigned long)adcx->seq2_dcr,
            (unsigned long)(adcx->seq2_dcr & ADC_SEQ2_DCR_FIFO_CNT_MASK));
    IM_LOGE("ADC MID test: SEQ2 rcnt=0x%08lx dma_rcnt=0x%08lx "
            "dma_state=%u dma_active=%u dma_controller=%lu dma_channel=%lu",
            (unsigned long)adcx->seq2_rcnt,
            (unsigned long)adcx->seq2_dma_rcnt,
            (unsigned int)dev->hal_handle.seq2_dma.state,
            (unsigned int)dev->hal_handle.seq2_dma_active,
            (unsigned long)dev->hal_handle.seq2_dma.controller_id,
            (unsigned long)dev->hal_handle.seq2_dma.channel_id);
}

/* Print thread-context diagnostics for a multi-frame IRQ FINITE timeout.
 * The terminal ERROR callback has already captured its event snapshot when
 * this helper runs, so no logging or extra work is performed in the ISR. */
static void im_adc_example_test_irq_finite_timeout_dump(
    const im_adc_t *dev,
    const im_adc_example_test_event_context_t *context,
    error_code_t wait_ret)
{
    const adc_regs_t *adcx;

    if ((dev == NULL) || (context == NULL)) {
        return;
    }

    im_adc_example_test_state_pair_log("IRQ finite failure", dev);
    IM_LOGE("ADC MID test: IRQ finite wait ret=%d state=%u status=%d "
            "errors=0x%08lx samples=%lu complete_events=%lu "
            "error_events=%lu callback_samples=%lu callback_errors=0x%08lx",
            (int)wait_ret,
            (unsigned int)im_adc_get_state(dev),
            (int)im_adc_get_last_status(dev),
            (unsigned long)im_adc_get_error(dev),
            (unsigned long)im_adc_get_sample_count(dev),
            (unsigned long)context->complete_count,
            (unsigned long)context->error_count,
            (unsigned long)context->last_sample_count,
            (unsigned long)context->last_error_flags);

    adcx = dev->hal_handle.instance;
    if (adcx == NULL) {
        return;
    }
    IM_LOGE("ADC MID test: IRQ finite SEQ2 cr=0x%08lx dcr=0x%08lx "
            "sr=0x%08lx ir=0x%08lx rcnt=0x%08lx",
            (unsigned long)adcx->seq2_cr,
            (unsigned long)adcx->seq2_dcr,
            (unsigned long)adcx->sr,
            (unsigned long)adcx->ir,
            (unsigned long)adcx->seq2_rcnt);
}

static error_code_t im_adc_example_test_samples_check(const char *step,
                                                const uint32_t *samples,
                                                uint32_t sample_count)
{
    uint32_t index;

    for (index = 0U; index < sample_count; index++) {
        if ((samples[index] & ~IM_ADC_EXAMPLE_TEST_SAMPLE_VALUE_MASK) != 0U) {
            IM_LOGE("ADC MID test: %s sample[%u]=0x%08lx is not 12-bit",
                    step,
                    (unsigned int)index,
                    (unsigned long)samples[index]);
            return IM_ERR_UNKNOWN;
        }
    }

    return IM_OK;
}

static error_code_t im_adc_example_test_channel_activity_check(const char *step,
                                                        const uint32_t *samples,
                                                        uint32_t sample_count,
                                                        uint32_t channel_count)
{
    uint32_t channel_index;

    if ((step == NULL) || (samples == NULL) || (channel_count == 0U)) {
        return IM_ERR_INVALID_PARAM;
    }

    for (channel_index = 0U; channel_index < channel_count; channel_index++) {
        bool has_nonzero = false;
        uint32_t sample_index;

        for (sample_index = channel_index;
             sample_index < sample_count;
             sample_index += channel_count) {
            if (samples[sample_index] != 0U) {
                has_nonzero = true;
                break;
            }
        }
        if (!has_nonzero) {
            IM_LOGE("ADC MID test: %s channel[%u] has no nonzero samples",
                    step,
                    (unsigned int)channel_index);
            return IM_ERR_UNKNOWN;
        }
    }

    return IM_OK;
}

/* Print samples in bounded log lines so the example can verify the delivered
 * prefix and the 12-bit value format without logging from an ISR callback. */
static void im_adc_example_test_samples_dump(const char *step,
                                      const uint32_t *samples,
                                      uint32_t sample_count)
{
    uint32_t index = 0U;

    if ((step == NULL) || (samples == NULL)) {
        return;
    }

    while (index < sample_count) {
        uint32_t remaining = sample_count - index;

        if (remaining >= 8U) {
            IM_LOGI("ADC MID test: %s samples[%u..%u] "
                    "0x%08lx 0x%08lx 0x%08lx 0x%08lx "
                    "0x%08lx 0x%08lx 0x%08lx 0x%08lx",
                    step,
                    (unsigned int)index,
                    (unsigned int)(index + 7U),
                    (unsigned long)samples[index],
                    (unsigned long)samples[index + 1U],
                    (unsigned long)samples[index + 2U],
                    (unsigned long)samples[index + 3U],
                    (unsigned long)samples[index + 4U],
                    (unsigned long)samples[index + 5U],
                    (unsigned long)samples[index + 6U],
                    (unsigned long)samples[index + 7U]);
            index += 8U;
        } else if (remaining >= 4U) {
            IM_LOGI("ADC MID test: %s samples[%u..%u] "
                    "0x%08lx 0x%08lx 0x%08lx 0x%08lx",
                    step,
                    (unsigned int)index,
                    (unsigned int)(index + 3U),
                    (unsigned long)samples[index],
                    (unsigned long)samples[index + 1U],
                    (unsigned long)samples[index + 2U],
                    (unsigned long)samples[index + 3U]);
            index += 4U;
        } else if (remaining == 3U) {
            IM_LOGI("ADC MID test: %s samples[%u..%u] "
                    "0x%08lx 0x%08lx 0x%08lx",
                    step,
                    (unsigned int)index,
                    (unsigned int)(index + 2U),
                    (unsigned long)samples[index],
                    (unsigned long)samples[index + 1U],
                    (unsigned long)samples[index + 2U]);
            index += 3U;
        } else if (remaining == 2U) {
            IM_LOGI("ADC MID test: %s samples[%u..%u] "
                    "0x%08lx 0x%08lx",
                    step,
                    (unsigned int)index,
                    (unsigned int)(index + 1U),
                    (unsigned long)samples[index],
                    (unsigned long)samples[index + 1U]);
            index += 2U;
        } else {
            IM_LOGI("ADC MID test: %s samples[%u] 0x%08lx",
                    step,
                    (unsigned int)index,
                    (unsigned long)samples[index]);
            index++;
        }
    }
}

static void im_adc_example_test_request_fill(im_adc_request_t *request,
                                      im_adc_acquisition_mode_t mode,
                                      uint32_t *buffer,
                                      uint32_t capacity)
{
    im_adc_request_struct_init(request);
    request->mode = mode;
    request->channel_count = IM_ADC_EXAMPLE_TEST_CHANNEL_COUNT;
    memcpy(request->channels,
           s_im_adc_example_test_channels,
           sizeof(s_im_adc_example_test_channels));
    request->sample_buffer_out = buffer;
    request->sample_capacity = capacity;
}

static error_code_t im_adc_example_test_gpio_init(void)
{
    hal_gpio_init_t config;

    hal_gpio_struct_init(&config);
    config.gpiox = GPIOC;
    config.mode = HAL_GPIO_FUNCTION_0;
    config.pin_mask = GPIO_PIN_0 | GPIO_PIN_1;
    return hal_gpio_init(&config);
}

static error_code_t im_adc_example_test_contract_helpers(void)
{
    im_adc_config_t config;
    im_adc_request_t request;
    im_adc_monitor_config_t monitor;
    error_code_t ret;

    im_adc_config_struct_init(&config);
    ret = im_adc_example_test_expect_true("config_struct_init defaults",
                                   (config.instance == IM_ADC_INSTANCE_0) &&
                                   (config.run_mode == IM_ADC_RUN_MODE_POLLING) &&
                                   (config.event_callback == NULL) &&
                                   (config.user_ctx == NULL));
    if (ret != IM_OK) {
        return ret;
    }

    im_adc_request_struct_init(&request);
    ret = im_adc_example_test_expect_true("request_init defaults",
                                   (request.mode == IM_ADC_ACQUISITION_SINGLE) &&
                                   (request.trigger == IM_ADC_TRIGGER_SOFTWARE) &&
                                   (request.channel_count == 1U) &&
                                   (request.channels[0] == 0U) &&
                                   (request.sample_buffer_out == NULL) &&
                                   (request.sample_capacity == 0U));
    if (ret != IM_OK) {
        return ret;
    }

    im_adc_monitor_config_struct_init(&monitor);
    ret = im_adc_example_test_expect_true("monitor_config_struct_init defaults",
                                   (monitor.channel == 0U) &&
                                   (monitor.low_threshold == 0U) &&
                                   (monitor.high_threshold == 0x0FFFU) &&
                                   !monitor.low_threshold_enable &&
                                   !monitor.high_threshold_enable &&
                                   !monitor.fail_enable);
    if (ret != IM_OK) {
        return ret;
    }

    ret = im_adc_example_test_expect_true("get_state NULL",
                                   im_adc_get_state(NULL) == IM_ADC_STATE_RESET);
    if (ret != IM_OK) {
        return ret;
    }
    ret = im_adc_example_test_expect_status("get_last_status NULL",
                                     im_adc_get_last_status(NULL),
                                     IM_ERR_INVALID_PARAM);
    if (ret != IM_OK) {
        return ret;
    }
    ret = im_adc_example_test_expect_true("get_error NULL",
                                   im_adc_get_error(NULL) == IM_ADC_ERROR_INTERNAL);
    if (ret != IM_OK) {
        return ret;
    }
    ret = im_adc_example_test_expect_true("get_sample_count NULL",
                                   im_adc_get_sample_count(NULL) == 0U);
    if (ret != IM_OK) {
        return ret;
    }

    ret = im_adc_example_test_expect_status("init NULL device",
                                     im_adc_init(NULL, &config),
                                     IM_ERR_INVALID_PARAM);
    if (ret != IM_OK) {
        return ret;
    }
    return im_adc_example_test_expect_status("deinit NULL device",
                                      im_adc_deinit(NULL),
                                      IM_ERR_INVALID_PARAM);
}

/**
 * @brief 按指定运行模式初始化 ADC MID 测试对象。
 *
 * 使用默认配置初始化配置结构体，固定绑定 ADC0，并设置本轮测试的
 * Polling、IRQ 或 DMA 运行模式。同时注册测试事件回调及其上下文。
 *
 * @param dev 待初始化的 ADC MID 对象。
 * @param run_mode 本轮测试使用的运行模式。
 * @param context 测试事件回调使用的上下文。
 * @return ADC MID 初始化结果。
 */
static error_code_t im_adc_example_test_open(im_adc_t *dev,
                                      im_adc_run_mode_t run_mode,
                                      im_adc_example_test_event_context_t *context)
{
    im_adc_config_t config;

    im_adc_config_struct_init(&config);
    config.instance = IM_ADC_INSTANCE_0;
    config.run_mode = run_mode;
    config.event_callback = im_adc_example_test_event_callback;
    config.user_ctx = context;
    return im_adc_init(dev, &config);
}

static error_code_t im_adc_example_test_monitor_configure(im_adc_t *dev)
{
    im_adc_monitor_config_t monitor;

    im_adc_monitor_config_struct_init(&monitor);
    monitor.channel = s_im_adc_example_test_channels[0];
    monitor.low_threshold_enable = true;
    monitor.high_threshold_enable = true;
    return im_adc_monitor_config(dev, &monitor);
}

static error_code_t im_adc_example_test_completion_check(const char *step,
                                                   const im_adc_t *dev,
                                                   const uint32_t *buffer,
                                                   uint32_t expected_count,
                                                   uint32_t complete_count_before,
                                                   const im_adc_example_test_event_context_t *context)
{
    error_code_t ret;

    ret = im_adc_example_test_state_pair_check(step,
                                               dev,
                                               IM_ADC_STATE_READY,
                                               HAL_ADC_STATE_READY,
                                               0U);
    if (ret != IM_OK) {
        return ret;
    }
    ret = im_adc_example_test_expect_status(step, im_adc_get_last_status(dev), IM_OK);
    if (ret != IM_OK) {
        return ret;
    }
    ret = im_adc_example_test_expect_true(step,
                                   (im_adc_get_error(dev) == IM_ADC_ERROR_NONE) &&
                                   (im_adc_get_sample_count(dev) == expected_count) &&
                                   (context->complete_count > complete_count_before) &&
                                   (context->error_count == 0U));
    if (ret != IM_OK) {
        return ret;
    }

    ret = im_adc_example_test_samples_check(step, buffer, expected_count);
    if (ret == IM_OK) {
        im_adc_example_test_samples_dump(step, buffer, expected_count);
    }
    return ret;
}

static error_code_t im_adc_example_test_close(im_adc_t *dev, bool initialized)
{
    error_code_t ret;

    if (!initialized) {
        return IM_OK;
    }

    ret = im_adc_deinit(dev);
    if (ret != IM_OK) {
        IM_LOGE("ADC MID test: deinit failed ret=%d", (int)ret);
        return ret;
    }

    ret = im_adc_example_test_expect_true("state after deinit",
                                   im_adc_get_state(dev) == IM_ADC_STATE_RESET);
    if (ret != IM_OK) {
        return ret;
    }
    ret = im_adc_example_test_expect_status("last_status after deinit",
                                     im_adc_get_last_status(dev),
                                     IM_ERR_INVALID_PARAM);
    if (ret != IM_OK) {
        return ret;
    }
    ret = im_adc_example_test_expect_true("error after deinit",
                                   (im_adc_get_error(dev) == IM_ADC_ERROR_INTERNAL) &&
                                   (im_adc_get_sample_count(dev) == 0U));
    if (ret == IM_OK) {
        IM_LOGI("ADC MID test: deinit checks complete");
    }
    return ret;
}

static error_code_t im_adc_example_test_polling(void)
{
    /* 回调计数和最近一次事件快照必须从零开始，避免受到其他用例影响。 */
    im_adc_example_test_event_context_t context = {0};
    /* MID 对象由调用方提供存储；整个 init 至 deinit 生命周期内地址保持不变。 */
    im_adc_t dev = {0};
    im_adc_monitor_config_t invalid_monitor;
    im_adc_request_t request;
    error_code_t ret;
    error_code_t close_ret;
    /* 保存启动采样前的 COMPLETE 计数，用于确认本轮采样实际触发了完成回调。 */
    uint32_t complete_count;
    /* 仅在初始化成功后执行 deinit，保证所有失败路径都能安全汇合到 out。 */
    bool initialized = false;

    IM_LOGI("ADC MID test: polling begin");

    /*
     * 使用 Polling 模式初始化 ADC0。虽然采样由当前线程同步推进，仍注册回调，
     * 以验证完成事件能被正确上报并更新 context 中的快照和计数。
     */
    ret = im_adc_example_test_open(&dev, IM_ADC_RUN_MODE_POLLING, &context);
    if (ret != IM_OK) {
        goto out;
    }
    initialized = true;
    IM_LOGI("ADC MID test: polling init complete");

    ret = im_adc_example_test_state_pair_check("polling state pair after init",
                                               &dev,
                                               IM_ADC_STATE_READY,
                                               HAL_ADC_STATE_READY,
                                               0U);
    if (ret != IM_OK) {
        goto out;
    }

    /*
     * 初始化完成后对象应处于 READY；成功状态会记录为 IM_OK，尚未采样时没有
     * 运行期错误，也不应报告已交付的样本。
     */
    ret = im_adc_example_test_expect_true("polling state after init",
                                   (im_adc_get_state(&dev) == IM_ADC_STATE_READY) &&
                                   (im_adc_get_last_status(&dev) == IM_OK) &&
                                   (im_adc_get_error(&dev) == IM_ADC_ERROR_NONE) &&
                                   (im_adc_get_sample_count(&dev) == 0U));
    if (ret != IM_OK) {
        goto out;
    }
    IM_LOGI("ADC MID test: polling contract checks complete");

    /* 同一硬件实例已经被 dev 绑定，再次 init 必须拒绝，防止重复占用 ADC0。 */
    ret = im_adc_example_test_expect_status("duplicate init",
                                     im_adc_example_test_open(&dev,
                                                       IM_ADC_RUN_MODE_POLLING,
                                                       &context),
                                     IM_ERR_ALREADY_EXISTS);
    if (ret != IM_OK) {
        goto out;
    }
    IM_LOGI("ADC MID test: duplicate init check complete");

    /* 先配置通道 0 的高、低阈值监控，确认正常监控配置在 READY 状态可接受。 */
    ret = im_adc_example_test_monitor_configure(&dev);
    if (ret != IM_OK) {
        goto out;
    }

    /* 空配置指针属于调用参数错误，MID 应返回 INVALID_PARAM。 */
    ret = im_adc_example_test_expect_status("monitor_config NULL",
                                     im_adc_monitor_config(&dev, NULL),
                                     IM_ERR_INVALID_PARAM);
    if (ret != IM_OK) {
        goto out;
    }

    /*
     * 低阈值大于高阈值没有有效的比较区间。这里基于默认配置仅构造该错误，
     * 验证参数校验会拒绝无效阈值组合。
     */
    im_adc_monitor_config_struct_init(&invalid_monitor);
    invalid_monitor.low_threshold = 2U;
    invalid_monitor.high_threshold = 1U;
    ret = im_adc_example_test_expect_status("monitor_config invalid thresholds",
                                     im_adc_monitor_config(&dev, &invalid_monitor),
                                     IM_ERR_INVALID_PARAM);
    if (ret != IM_OK) {
        goto out;
    }
    IM_LOGI("ADC MID test: polling monitor checks complete");

    /*
     * SINGLE 只按 channels 的顺序采集一帧，即两个通道对应两个有效样本。
     * 测试缓冲区容量虽为 4，但本轮只应写入 channel_count 项；记录回调计数
     * 后调用 start，以便随后确认同步采样已经产生一个新的 COMPLETE 事件。
     */
    im_adc_example_test_request_fill(&request,
                              IM_ADC_ACQUISITION_SINGLE,
                              s_im_adc_example_test_single_buffer,
                              IM_ADC_EXAMPLE_TEST_SINGLE_CAPACITY);
    complete_count = context.complete_count;
    IM_LOGI("ADC MID test: polling single start");
    ret = im_adc_start(&dev, &request);
    if (ret != IM_OK) {
        goto out;
    }
    IM_LOGI("ADC MID test: polling single complete");

    /*
     * 在 Polling 模式下 start 返回时采样已完成。统一检查函数会验证：状态恢复
     * READY、最后状态为成功、无运行期错误、有效样本数为一帧、完成回调递增，
     * 并逐项确认输出样本未超出 ADC 的 12 位范围。
     */
    ret = im_adc_example_test_completion_check("polling single",
                                        &dev,
                                        s_im_adc_example_test_single_buffer,
                                        IM_ADC_EXAMPLE_TEST_CHANNEL_COUNT,
                                        complete_count,
                                        &context);
    if (ret != IM_OK) {
        goto out;
    }
    IM_LOGI("ADC MID test: polling single checks complete");

    /* 已经完成的 Polling 请求再次 wait 不应阻塞，也应立即返回成功。 */
    ret = im_adc_example_test_expect_status("polling wait after completion",
                                     im_adc_wait(&dev, IM_ADC_EXAMPLE_TEST_WAIT_TIMEOUT_MS),
                                     IM_OK);
    if (ret != IM_OK) {
        goto out;
    }
    IM_LOGI("ADC MID test: polling wait-after-completion verified");

    /*
     * FINITE 模式需要填满整个缓冲区才完成。本例容量为 8，且可被两个通道整除，
     * 因此预期交付 8 个样本。im_adc_read 封装 start 与等待完成的同步流程。
     */
    im_adc_example_test_request_fill(&request,
                              IM_ADC_ACQUISITION_FINITE,
                              s_im_adc_example_test_finite_buffer,
                              IM_ADC_EXAMPLE_TEST_FINITE_CAPACITY);
    complete_count = context.complete_count;
    IM_LOGI("ADC MID test: polling finite read");
    ret = im_adc_read(&dev, &request, IM_ADC_EXAMPLE_TEST_WAIT_TIMEOUT_MS);
    if (ret != IM_OK) {
        goto out;
    }
    IM_LOGI("ADC MID test: polling finite complete");
    ret = im_adc_example_test_completion_check("polling finite read",
                                        &dev,
                                        s_im_adc_example_test_finite_buffer,
                                        IM_ADC_EXAMPLE_TEST_FINITE_CAPACITY,
                                        complete_count,
                                        &context);
    if (ret != IM_OK) {
        goto out;
    }
    IM_LOGI("ADC MID test: polling finite checks complete");

    /*
     * 当前 MID 仅支持软件触发；将已完成的请求改为 TCU 触发后，start 应明确
     * 返回 UNSUPPORTED。该类参数/能力错误不能写入运行期 error_flags。
     */
    request.trigger = IM_ADC_TRIGGER_TCU;
    ret = im_adc_example_test_expect_status("external trigger rejected",
                                     im_adc_start(&dev, &request),
                                     IM_ERR_UNSUPPORTED);
    if (ret != IM_OK) {
        goto out;
    }

    /* 验证被拒绝的 start 没有污染上一轮成功采样留下的运行期错误状态。 */
    ret = im_adc_example_test_expect_true("rejected request keeps errors clear",
                                   im_adc_get_error(&dev) == IM_ADC_ERROR_NONE);
    if (ret != IM_OK) {
        goto out;
    }
    IM_LOGI("ADC MID test: polling trigger rejection checks complete");

    /* READY 状态没有活动采样；stop 在这种情况下应是可安全调用的空操作。 */
    IM_LOGI("ADC MID test: polling stop READY");
    ret = im_adc_example_test_expect_status("stop READY device", im_adc_stop(&dev), IM_OK);
    if (ret == IM_OK) {
        IM_LOGI("ADC MID test: polling stop checks complete");
    }

out:
    /*
     * 所有提前退出路径均在此释放已初始化对象。优先返回测试步骤的失败原因；
     * 只有前面的步骤成功时，才将关闭阶段的错误作为函数返回值。
     */
    close_ret = im_adc_example_test_close(&dev, initialized);
    return (ret != IM_OK) ? ret : close_ret;
}

static error_code_t im_adc_example_test_irq(void)
{
    im_adc_example_test_event_context_t context = {0};
    im_adc_t dev = {0};
    im_adc_request_t request;
    error_code_t ret;
    error_code_t close_ret;
    uint32_t complete_count;
    bool initialized = false;

    IM_LOGI("ADC MID test: IRQ begin");
    ret = im_adc_example_test_open(&dev, IM_ADC_RUN_MODE_IRQ, &context);
    if (ret != IM_OK) {
        goto out;
    }
    initialized = true;
    IM_LOGI("ADC MID test: IRQ init complete");

    ret = im_adc_example_test_state_pair_check("IRQ state pair after init",
                                               &dev,
                                               IM_ADC_STATE_READY,
                                               HAL_ADC_STATE_READY,
                                               0U);
    if (ret != IM_OK) {
        goto out;
    }
    IM_LOGI("ADC MID test: IRQ init state checks complete");

    ret = im_adc_example_test_monitor_configure(&dev);
    if (ret != IM_OK) {
        goto out;
    }
    im_adc_example_test_request_fill(&request,
                              IM_ADC_ACQUISITION_SINGLE,
                              s_im_adc_example_test_single_buffer,
                              IM_ADC_EXAMPLE_TEST_CHANNEL_COUNT);
    complete_count = context.complete_count;
    IM_LOGI("ADC MID test: IRQ single start");
    ret = im_adc_start(&dev, &request);
    if (ret != IM_OK) {
        goto out;
    }
    IM_LOGI("ADC MID test: IRQ single wait");
    ret = im_adc_wait(&dev, IM_ADC_EXAMPLE_TEST_WAIT_TIMEOUT_MS);
    if (ret != IM_OK) {
        goto out;
    }
    IM_LOGI("ADC MID test: IRQ single complete");
    ret = im_adc_example_test_completion_check("IRQ single",
                                        &dev,
                                        s_im_adc_example_test_single_buffer,
                                        IM_ADC_EXAMPLE_TEST_CHANNEL_COUNT,
                                        complete_count,
                                        &context);
    if (ret != IM_OK) {
        goto out;
    }
    IM_LOGI("ADC MID test: IRQ single checks complete");

    /*
     * FINITE 请求需要在每帧中断完成后重新启动下一帧，直到填满整个缓冲区。
     * 该用例验证 IRQ 模式下的多帧累计、最终完成通知和输出样本有效性。
     */
    im_adc_example_test_request_fill(&request,
                              IM_ADC_ACQUISITION_FINITE,
                              s_im_adc_example_test_finite_buffer,
                              IM_ADC_EXAMPLE_TEST_FINITE_CAPACITY);
    complete_count = context.complete_count;
    IM_LOGI("ADC MID test: IRQ finite start");
    ret = im_adc_start(&dev, &request);
    if (ret != IM_OK) {
        goto out;
    }
    IM_LOGI("ADC MID test: IRQ finite wait");
    ret = im_adc_wait(&dev, IM_ADC_EXAMPLE_TEST_WAIT_TIMEOUT_MS);
    if (ret != IM_OK) {
        im_adc_example_test_irq_finite_timeout_dump(&dev, &context, ret);
        goto out;
    }
    IM_LOGI("ADC MID test: IRQ finite complete");
    ret = im_adc_example_test_completion_check("IRQ finite",
                                        &dev,
                                        s_im_adc_example_test_finite_buffer,
                                        IM_ADC_EXAMPLE_TEST_FINITE_CAPACITY,
                                        complete_count,
                                        &context);
    if (ret == IM_OK) {
        IM_LOGI("ADC MID test: IRQ finite checks complete");
    }

out:
    close_ret = im_adc_example_test_close(&dev, initialized);
    return (ret != IM_OK) ? ret : close_ret;
}

static error_code_t im_adc_example_test_wait_for_frame(
    const im_adc_example_test_event_context_t *context,
    uint32_t frame_count_before)
{
    uint32_t elapsed_ms = 0U;

    while (context->frame_ready_count == frame_count_before) {
        if (elapsed_ms >= IM_ADC_EXAMPLE_TEST_WAIT_TIMEOUT_MS) {
            return IM_ERR_TIMEOUT;
        }
        os_msleep(1U);
        elapsed_ms++;
    }

    return IM_OK;
}

static error_code_t im_adc_example_test_dma(void)
{
    im_adc_example_test_event_context_t context = {0};
    im_adc_t dev = {0};
    im_adc_request_t request;
    error_code_t ret;
    error_code_t close_ret;
    error_code_t stop_ret;
    uint32_t complete_count;
    uint32_t frame_ready_count;
    uint32_t stopped_count;
    bool initialized = false;
    bool continuous_started = false;

    IM_LOGI("ADC MID test: DMA begin");
    ret = im_adc_example_test_open(&dev, IM_ADC_RUN_MODE_DMA, &context);
    if (ret != IM_OK) {
        goto out;
    }
    initialized = true;
    IM_LOGI("ADC MID test: DMA init complete");

    ret = im_adc_example_test_state_pair_check("DMA state pair after init",
                                               &dev,
                                               IM_ADC_STATE_READY,
                                               HAL_ADC_STATE_READY,
                                               0U);
    if (ret != IM_OK) {
        goto out;
    }
    IM_LOGI("ADC MID test: DMA init state checks complete");

    ret = im_adc_example_test_monitor_configure(&dev);
    if (ret != IM_OK) {
        goto out;
    }
    im_adc_example_test_request_fill(&request,
                              IM_ADC_ACQUISITION_SINGLE,
                              s_im_adc_example_test_single_buffer,
                              IM_ADC_EXAMPLE_TEST_SINGLE_CAPACITY);
    complete_count = context.complete_count;
    IM_LOGI("ADC MID test: DMA single start");
    ret = im_adc_start(&dev, &request);
    if (ret != IM_OK) {
        goto out;
    }
    IM_LOGI("ADC MID test: DMA single wait");
    ret = im_adc_wait(&dev, IM_ADC_EXAMPLE_TEST_WAIT_TIMEOUT_MS);
    if (ret != IM_OK) {
        IM_LOGE("ADC MID test: DMA single wait ret=%d state=%u status=%d "
                "errors=0x%08lx samples=%lu error_events=%lu",
                (int)ret,
                (unsigned int)im_adc_get_state(&dev),
                (int)im_adc_get_last_status(&dev),
                (unsigned long)im_adc_get_error(&dev),
                (unsigned long)im_adc_get_sample_count(&dev),
                (unsigned long)context.error_count);
        im_adc_example_test_dma_seq2_dump(&dev, &context);
        goto out;
    }
    IM_LOGI("ADC MID test: DMA single complete");
    ret = im_adc_example_test_completion_check("DMA single",
                                        &dev,
                                        s_im_adc_example_test_single_buffer,
                                        IM_ADC_EXAMPLE_TEST_CHANNEL_COUNT,
                                        complete_count,
                                        &context);
    if (ret != IM_OK) {
        goto out;
    }
    IM_LOGI("ADC MID test: DMA single checks complete");

    im_adc_example_test_request_fill(&request,
                              IM_ADC_ACQUISITION_FINITE,
                              s_im_adc_example_test_finite_buffer,
                              IM_ADC_EXAMPLE_TEST_FINITE_CAPACITY);
    complete_count = context.complete_count;
    IM_LOGI("ADC MID test: DMA finite start");
    ret = im_adc_start(&dev, &request);
    if (ret != IM_OK) {
        goto out;
    }
    IM_LOGI("ADC MID test: DMA finite wait");
    ret = im_adc_wait(&dev, IM_ADC_EXAMPLE_TEST_WAIT_TIMEOUT_MS);
    if (ret != IM_OK) {
        IM_LOGE("ADC MID test: DMA finite wait ret=%d state=%u status=%d "
                "errors=0x%08lx samples=%lu error_events=%lu",
                (int)ret,
                (unsigned int)im_adc_get_state(&dev),
                (int)im_adc_get_last_status(&dev),
                (unsigned long)im_adc_get_error(&dev),
                (unsigned long)im_adc_get_sample_count(&dev),
                (unsigned long)context.error_count);
        im_adc_example_test_dma_seq2_dump(&dev, &context);
        goto out;
    }
    IM_LOGI("ADC MID test: DMA finite complete");
    ret = im_adc_example_test_completion_check("DMA finite",
                                        &dev,
                                        s_im_adc_example_test_finite_buffer,
                                        IM_ADC_EXAMPLE_TEST_FINITE_CAPACITY,
                                        complete_count,
                                        &context);
    if (ret != IM_OK) {
        goto out;
    }
    IM_LOGI("ADC MID test: DMA finite checks complete");

    im_adc_example_test_request_fill(&request,
                              IM_ADC_ACQUISITION_CONTINUOUS,
                              s_im_adc_example_test_continuous_buffer,
                              IM_ADC_EXAMPLE_TEST_CONTINUOUS_CAPACITY);
    ret = im_adc_example_test_expect_status("read continuous rejected",
                                     im_adc_read(&dev,
                                                 &request,
                                                 IM_ADC_EXAMPLE_TEST_WAIT_TIMEOUT_MS),
                                     IM_ERR_UNSUPPORTED);
    if (ret != IM_OK) {
        goto out;
    }
    IM_LOGI("ADC MID test: DMA continuous read rejection check complete");

    frame_ready_count = context.frame_ready_count;
    stopped_count = context.stopped_count;
    /* A value outside the public 12-bit range exposes any buffer entries that
     * were not delivered before the first FRAME_READY notification. */
    memset(s_im_adc_example_test_continuous_buffer,
           0xFF,
           sizeof(s_im_adc_example_test_continuous_buffer));
    IM_LOGI("ADC MID test: DMA continuous start");
    /* Diagnostic snapshot retained for future investigation:
     * im_adc_example_test_dma_seq1_snapshot(&dev, "continuous before start"); */
    ret = im_adc_start(&dev, &request);
    IM_LOGI("ADC MID test: DMA continuous start returned ret=%d state=%u "
            "status=%d errors=0x%08lx samples=%lu error_events=%lu",
            (int)ret,
            (unsigned int)im_adc_get_state(&dev),
            (int)im_adc_get_last_status(&dev),
            (unsigned long)im_adc_get_error(&dev),
            (unsigned long)im_adc_get_sample_count(&dev),
            (unsigned long)context.error_count);
    if (ret != IM_OK) {
        goto out;
    }
    continuous_started = true;
    /* Diagnostic snapshot retained for future investigation:
     * im_adc_example_test_dma_seq1_snapshot(&dev, "continuous after start"); */
    ret = im_adc_example_test_state_pair_check(
        "DMA continuous state pair after start",
        &dev,
        IM_ADC_STATE_BUSY,
        HAL_ADC_STATE_BUSY,
        1UL << (uint32_t)HAL_ADC_SEQUENCE_1);
    if (ret != IM_OK) {
        im_adc_example_test_dma_continuous_dump(&dev, &context);
        goto out;
    }
    IM_LOGI("ADC MID test: DMA continuous start state checks complete");
    os_msleep(1U);
    /* Diagnostic snapshot retained for future investigation:
     * im_adc_example_test_dma_seq1_snapshot(&dev, "continuous after 1ms"); */
    IM_LOGI("ADC MID test: DMA continuous wait frame");
    ret = im_adc_example_test_wait_for_frame(&context, frame_ready_count);
    if (ret != IM_OK) {
        IM_LOGE("ADC MID test: DMA continuous frame wait ret=%d state=%u "
                "status=%d errors=0x%08lx samples=%lu error_events=%lu",
                (int)ret,
                (unsigned int)im_adc_get_state(&dev),
                (int)im_adc_get_last_status(&dev),
                (unsigned long)im_adc_get_error(&dev),
                (unsigned long)im_adc_get_sample_count(&dev),
                (unsigned long)context.error_count);
        im_adc_example_test_dma_continuous_dump(&dev, &context);
        goto out;
    }
    IM_LOGI("ADC MID test: DMA continuous frame ready");
    ret = im_adc_example_test_state_pair_check(
        "DMA continuous state pair after frame",
        &dev,
        IM_ADC_STATE_BUSY,
        HAL_ADC_STATE_BUSY,
        1UL << (uint32_t)HAL_ADC_SEQUENCE_1);
    if (ret != IM_OK) {
        im_adc_example_test_dma_continuous_dump(&dev, &context);
        goto out;
    }
    ret = im_adc_example_test_expect_true("DMA continuous sample count",
                                   im_adc_get_sample_count(&dev) >=
                                   IM_ADC_EXAMPLE_TEST_CONTINUOUS_CAPACITY);
    if (ret != IM_OK) {
        goto out;
    }
    IM_LOGI("ADC MID test: DMA continuous frame/state checks complete");

    IM_LOGI("ADC MID test: DMA continuous stop requested");
    stop_ret = im_adc_stop(&dev);
    continuous_started = false;
    if (stop_ret != IM_OK) {
        ret = stop_ret;
        goto out;
    }
    ret = im_adc_example_test_state_pair_check("DMA continuous state pair after stop",
                                               &dev,
                                               IM_ADC_STATE_READY,
                                               HAL_ADC_STATE_READY,
                                               0U);
    if (ret != IM_OK) {
        goto out;
    }
    ret = im_adc_example_test_expect_true("DMA continuous stop status",
                                   (im_adc_get_last_status(&dev) == IM_ERR_NOT_READY) &&
                                   (im_adc_get_error(&dev) == IM_ADC_ERROR_NONE) &&
                                   (context.stopped_count > stopped_count));
    if (ret != IM_OK) {
        goto out;
    }
    IM_LOGI("ADC MID test: DMA continuous stop/state checks complete");
    IM_LOGI("ADC MID test: DMA continuous stop complete");
    ret = im_adc_example_test_samples_check("DMA continuous",
                                     s_im_adc_example_test_continuous_buffer,
                                     IM_ADC_EXAMPLE_TEST_CONTINUOUS_CAPACITY);
    if (ret == IM_OK) {
        ret = im_adc_example_test_channel_activity_check(
            "DMA continuous",
            s_im_adc_example_test_continuous_buffer,
            IM_ADC_EXAMPLE_TEST_CONTINUOUS_CAPACITY,
            IM_ADC_EXAMPLE_TEST_CHANNEL_COUNT);
    }
    if (ret == IM_OK) {
        im_adc_example_test_samples_dump("DMA continuous",
                                  s_im_adc_example_test_continuous_buffer,
                                  IM_ADC_EXAMPLE_TEST_CONTINUOUS_CAPACITY);
    }

out:
    if (continuous_started) {
        stop_ret = im_adc_stop(&dev);
        if ((ret == IM_OK) && (stop_ret != IM_OK)) {
            ret = stop_ret;
        }
    }
    close_ret = im_adc_example_test_close(&dev, initialized);
    return (ret != IM_OK) ? ret : close_ret;
}

error_code_t im_adc_example_functional_test_run(void)
{
    error_code_t ret;

    ret = im_adc_example_test_contract_helpers();
    if (ret != IM_OK) {
        return ret;
    }
    IM_LOGI("ADC MID test: contract helper checks complete");

    ret = im_adc_example_test_gpio_init();
    if (ret != IM_OK) {
        IM_LOGE("ADC MID test: GPIO setup failed ret=%d", (int)ret);
        return ret;
    }
    IM_LOGI("ADC MID test: GPIO setup checks complete");

    ret = im_adc_example_test_polling();
    if (ret != IM_OK) {
        return ret;
    }
    IM_LOGI("ADC MID test: polling test complete");
    ret = im_adc_example_test_irq();
    if (ret != IM_OK) {
        return ret;
    }
    IM_LOGI("ADC MID test: IRQ test complete");
    ret = im_adc_example_test_dma();
    if (ret == IM_OK) {
        IM_LOGI("ADC MID test: DMA test complete");
    }
    return ret;
}
