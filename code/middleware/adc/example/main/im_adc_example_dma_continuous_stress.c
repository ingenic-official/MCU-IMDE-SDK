#include "im_adc_example.h"

#include "im_log.h"
#include "os/os.h"

#include <string.h>

/* 压测固定使用两个通道；通道数组顺序决定输出缓冲区中的交错顺序。 */
#define IM_ADC_EXAMPLE_DMA_CONTINUOUS_STRESS_CHANNEL_COUNT        2U
/* 连续 DMA 循环覆盖的调用方缓冲区容量，必须为通道数量的整数倍。 */
#define IM_ADC_EXAMPLE_DMA_CONTINUOUS_STRESS_CAPACITY             256U
/* 线程输出一次累计统计的周期，单位为毫秒。 */
#define IM_ADC_EXAMPLE_DMA_CONTINUOUS_STRESS_REPORT_INTERVAL_MS   10000U
/* 超过该时间未观察到新的 FRAME_READY 时记录异常并退出压测。 */
#define IM_ADC_EXAMPLE_DMA_CONTINUOUS_STRESS_NO_FRAME_TIMEOUT_MS  2000U
/* 最大运行时间；设置为 0U 表示持续运行，适合通宵压测。 */
#define IM_ADC_EXAMPLE_DMA_CONTINUOUS_STRESS_MAX_RUNTIME_MS       0U

typedef struct {
    volatile uint32_t frame_ready_count;
    volatile uint32_t error_flags;
    volatile uint32_t callback_sample_count;
    volatile uint32_t error_event_count;
} im_adc_example_dma_continuous_stress_context_t;

/* 按顺序循环采样的通道列表，本例每帧依次采集 CH0 和 CH1。 */
static const uint8_t s_im_adc_example_dma_continuous_stress_channels[] = {
    0U,
    1U,
};
/* 由调用方提供的循环 DMA 输出缓冲区，必须保持 4 字节对齐。 */
static uint32_t s_im_adc_example_dma_continuous_stress_samples[
    IM_ADC_EXAMPLE_DMA_CONTINUOUS_STRESS_CAPACITY]
    __attribute__((aligned(4)));

static void im_adc_example_dma_continuous_stress_callback(
    im_adc_t *dev,
    im_adc_event_t event,
    const im_adc_event_info_t *info,
    void *user_ctx)
{
    im_adc_example_dma_continuous_stress_context_t *context =
        (im_adc_example_dma_continuous_stress_context_t *)user_ctx;

    (void)dev;
    if ((context == NULL) || (info == NULL)) {
        return;
    }

    if (event == IM_ADC_EVENT_FRAME_READY) {
        __atomic_store_n(&context->callback_sample_count,
                         info->sample_count,
                         __ATOMIC_RELEASE);
        __atomic_add_fetch(&context->frame_ready_count,
                           1U,
                           __ATOMIC_RELEASE);
    } else if (event == IM_ADC_EVENT_ERROR) {
        __atomic_store_n(&context->error_flags,
                         info->error_flags,
                         __ATOMIC_RELEASE);
        __atomic_add_fetch(&context->error_event_count,
                           1U,
                           __ATOMIC_RELEASE);
    }
}

static error_code_t im_adc_example_dma_continuous_stress_samples_check(
    uint32_t sample_count)
{
    uint32_t index;

    if (sample_count == 0U) {
        return IM_OK;
    }

    for (index = 0U;
         index < IM_ADC_EXAMPLE_DMA_CONTINUOUS_STRESS_CAPACITY;
         index++) {
        if (s_im_adc_example_dma_continuous_stress_samples[index] > 0x0FFFU) {
            IM_LOGE("ADC MID DMA CONTINUOUS STRESS: sample[%lu]=0x%08lx "
                    "exceeds 12-bit range",
                    (unsigned long)index,
                    (unsigned long)
                        s_im_adc_example_dma_continuous_stress_samples[index]);
            return IM_ERR_IO;
        }
    }

    IM_LOGI("ADC MID DMA CONTINUOUS STRESS: final buffer check passed "
            "after sample_count=%lu",
            (unsigned long)sample_count);
    return IM_OK;
}

error_code_t im_adc_example_dma_continuous_stress_run(
    im_adc_instance_t instance)
{
    im_adc_example_dma_continuous_stress_context_t context = {0};
    im_adc_t adc = {0};
    im_adc_config_t config;
    im_adc_request_t request;
    error_code_t ret;
    error_code_t stop_ret;
    error_code_t deinit_ret;
    uint32_t elapsed_ms = 0U;
    uint32_t report_elapsed_ms = 0U;
    uint32_t no_frame_elapsed_ms = 0U;
    uint32_t last_frame_ready_count = 0U;
    uint32_t frame_ready_count;
    uint32_t callback_sample_count;
    uint32_t error_flags;
    uint32_t sample_count;
    bool started = false;

    IM_LOGI("ADC MID DMA CONTINUOUS STRESS: begin instance=%u capacity=%u",
            (unsigned int)instance,
            (unsigned int)IM_ADC_EXAMPLE_DMA_CONTINUOUS_STRESS_CAPACITY);

    im_adc_config_struct_init(&config);
    config.instance = instance;
    config.run_mode = IM_ADC_RUN_MODE_DMA;
    config.event_callback = im_adc_example_dma_continuous_stress_callback;
    config.user_ctx = &context;
    ret = im_adc_init(&adc, &config);
    if (ret != IM_OK) {
        IM_LOGE("ADC MID DMA CONTINUOUS STRESS: init failed ret=%d",
                (int)ret);
        return ret;
    }

    memset(s_im_adc_example_dma_continuous_stress_samples,
           0,
           sizeof(s_im_adc_example_dma_continuous_stress_samples));
    im_adc_request_struct_init(&request);
    request.mode = IM_ADC_ACQUISITION_CONTINUOUS;
    request.channel_count =
        IM_ADC_EXAMPLE_DMA_CONTINUOUS_STRESS_CHANNEL_COUNT;
    memcpy(request.channels,
           s_im_adc_example_dma_continuous_stress_channels,
           sizeof(s_im_adc_example_dma_continuous_stress_channels));
    request.sample_buffer_out =
        s_im_adc_example_dma_continuous_stress_samples;
    request.sample_capacity =
        IM_ADC_EXAMPLE_DMA_CONTINUOUS_STRESS_CAPACITY;

    ret = im_adc_start(&adc, &request);
    if (ret != IM_OK) {
        IM_LOGE("ADC MID DMA CONTINUOUS STRESS: start failed ret=%d",
                (int)ret);
        goto out;
    }
    started = true;

    for (;;) {
        os_msleep(1U);
        elapsed_ms++;
        report_elapsed_ms++;
        no_frame_elapsed_ms++;

        frame_ready_count = __atomic_load_n(&context.frame_ready_count,
                                            __ATOMIC_ACQUIRE);
        if (frame_ready_count != last_frame_ready_count) {
            last_frame_ready_count = frame_ready_count;
            no_frame_elapsed_ms = 0U;
        }

        error_flags = __atomic_load_n(&context.error_flags, __ATOMIC_ACQUIRE) |
                      im_adc_get_error(&adc);
        if (error_flags != IM_ADC_ERROR_NONE) {
            IM_LOGE("ADC MID DMA CONTINUOUS STRESS: runtime error "
                    "flags=0x%08lx frames=%lu",
                    (unsigned long)error_flags,
                    (unsigned long)frame_ready_count);
            ret = IM_ERR_HARDWARE;
            break;
        }

        if (im_adc_get_state(&adc) != IM_ADC_STATE_BUSY) {
            IM_LOGE("ADC MID DMA CONTINUOUS STRESS: unexpected state=%u "
                    "status=%d frames=%lu samples=%lu",
                    (unsigned int)im_adc_get_state(&adc),
                    (int)im_adc_get_last_status(&adc),
                    (unsigned long)frame_ready_count,
                    (unsigned long)im_adc_get_sample_count(&adc));
            ret = (im_adc_get_last_status(&adc) != IM_OK) ?
                im_adc_get_last_status(&adc) : IM_ERR_UNKNOWN;
            break;
        }

        if (no_frame_elapsed_ms >=
            IM_ADC_EXAMPLE_DMA_CONTINUOUS_STRESS_NO_FRAME_TIMEOUT_MS) {
            IM_LOGE("ADC MID DMA CONTINUOUS STRESS: no FRAME_READY for "
                    "%lu ms frames=%lu",
                    (unsigned long)no_frame_elapsed_ms,
                    (unsigned long)frame_ready_count);
            ret = IM_ERR_TIMEOUT;
            break;
        }

        if (report_elapsed_ms >=
            IM_ADC_EXAMPLE_DMA_CONTINUOUS_STRESS_REPORT_INTERVAL_MS) {
            callback_sample_count =
                __atomic_load_n(&context.callback_sample_count,
                                __ATOMIC_ACQUIRE);
            sample_count = im_adc_get_sample_count(&adc);
            IM_LOGI("ADC MID DMA CONTINUOUS STRESS: uptime_ms=%lu "
                    "frames=%lu samples=%lu callback_samples=%lu "
                    "state=%u",
                    (unsigned long)elapsed_ms,
                    (unsigned long)frame_ready_count,
                    (unsigned long)sample_count,
                    (unsigned long)callback_sample_count,
                    (unsigned int)im_adc_get_state(&adc));
            report_elapsed_ms = 0U;
        }

#if IM_ADC_EXAMPLE_DMA_CONTINUOUS_STRESS_MAX_RUNTIME_MS != 0U
        if (elapsed_ms >=
            IM_ADC_EXAMPLE_DMA_CONTINUOUS_STRESS_MAX_RUNTIME_MS) {
            IM_LOGI("ADC MID DMA CONTINUOUS STRESS: configured runtime "
                    "reached");
            ret = IM_OK;
            break;
        }
#endif
    }

out:
    if (started) {
        stop_ret = im_adc_stop(&adc);
        started = false;
        if ((ret == IM_OK) && (stop_ret != IM_OK)) {
            ret = stop_ret;
        }
    }

    frame_ready_count = __atomic_load_n(&context.frame_ready_count,
                                        __ATOMIC_ACQUIRE);
    sample_count = im_adc_get_sample_count(&adc);
    error_flags = __atomic_load_n(&context.error_flags, __ATOMIC_ACQUIRE) |
                  im_adc_get_error(&adc);
    IM_LOGI("ADC MID DMA CONTINUOUS STRESS: end ret=%d frames=%lu "
            "samples=%lu callback_errors=%lu errors=0x%08lx",
            (int)ret,
            (unsigned long)frame_ready_count,
            (unsigned long)sample_count,
            (unsigned long)__atomic_load_n(&context.error_event_count,
                                           __ATOMIC_ACQUIRE),
            (unsigned long)error_flags);

    if ((ret == IM_OK) && (frame_ready_count != 0U)) {
        ret = im_adc_example_dma_continuous_stress_samples_check(sample_count);
    }

    deinit_ret = im_adc_deinit(&adc);
    return (ret != IM_OK) ? ret : deinit_ret;
}
