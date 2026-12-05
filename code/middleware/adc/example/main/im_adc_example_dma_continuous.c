#include "im_adc_example.h"

#include "im_cache.h"
#include "im_log.h"
#include "os/os.h"

#include <string.h>

/* 每帧采样的通道数量；需与下方通道数组保持一致。 */
#define IM_ADC_EXAMPLE_DMA_CONTINUOUS_CHANNEL_COUNT     2U
/* 一帧循环 DMA 写入调用方缓冲区的样本数，必须为通道数量的整数倍。 */
#define IM_ADC_EXAMPLE_DMA_CONTINUOUS_CAPACITY          256U
/* 等待首个完整缓冲区触发 FRAME_READY 的最长时间，单位为毫秒。 */
#define IM_ADC_EXAMPLE_DMA_CONTINUOUS_TIMEOUT_MS        1000U

/* 回调记录每次 FRAME_READY、最近的样本计数和运行期错误；线程上下文
 * 随后停止采样并读取缓冲区。 */
typedef struct {
    volatile uint32_t frame_ready_count;
    volatile uint32_t callback_sample_count;
    volatile uint32_t error_flags;
} im_adc_example_dma_continuous_context_t;

/* 按顺序循环采样的 ADC 通道列表，本例每帧依次采集 CH0 和 CH1。 */
static const uint8_t s_im_adc_example_dma_continuous_channels[] = {0U, 1U};
/* 由调用方提供的循环 DMA 输出缓冲区，满足 MID 的 4 字节对齐要求。 */
static uint32_t s_im_adc_example_dma_continuous_samples[
    IM_ADC_EXAMPLE_DMA_CONTINUOUS_CAPACITY] __attribute__((aligned(IM_CACHE_MAX_LINE_SIZE_BYTES)));


static void im_adc_example_dma_continuous_callback(
    im_adc_t *dev,
    im_adc_event_t event,
    const im_adc_event_info_t *info,
    void *user_ctx)
{
    im_adc_example_dma_continuous_context_t *context =
        (im_adc_example_dma_continuous_context_t *)user_ctx;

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
    }
}

error_code_t im_adc_example_dma_continuous_run(im_adc_instance_t instance)
{
    im_adc_example_dma_continuous_context_t context = {0};
    im_adc_t adc = {0};
    im_adc_config_t config;
    im_adc_request_t request;
    error_code_t ret;
    error_code_t stop_ret;
    error_code_t deinit_ret;
    uint32_t elapsed_ms;
    uint32_t index;
    bool started = false;


    IM_LOGI("ADC MID DMA CONTINUOUS: begin instance=%u capacity=%u",
            (unsigned int)instance,
            (unsigned int)IM_ADC_EXAMPLE_DMA_CONTINUOUS_CAPACITY);


    im_adc_config_struct_init(&config);

    config.instance = instance;
    config.run_mode = IM_ADC_RUN_MODE_DMA;
    config.event_callback = im_adc_example_dma_continuous_callback;
    config.user_ctx = &context;

    ret = im_adc_init(&adc, &config);

    IM_LOGI("ADC MID DMA CONTINUOUS: init ret=%d state=%u",
            (int)ret,
            (unsigned int)im_adc_get_state(&adc));
    if (ret != IM_OK) {
        return ret;
    }



    memset(s_im_adc_example_dma_continuous_samples,
           0,
           sizeof(s_im_adc_example_dma_continuous_samples));
    im_adc_request_struct_init(&request);
    request.mode = IM_ADC_ACQUISITION_CONTINUOUS;
    request.channel_count = IM_ADC_EXAMPLE_DMA_CONTINUOUS_CHANNEL_COUNT;
    for (index = 0U; index < request.channel_count; index++) {
        request.channels[index] = s_im_adc_example_dma_continuous_channels[index];
    }
    request.sample_buffer_out = s_im_adc_example_dma_continuous_samples;
    request.sample_capacity = IM_ADC_EXAMPLE_DMA_CONTINUOUS_CAPACITY;



    IM_LOGI("ADC MID DMA CONTINUOUS: start");
    ret = im_adc_start(&adc, &request);
    IM_LOGI("ADC MID DMA CONTINUOUS: start returned ret=%d state=%u status=%d errors=0x%08lx",
            (int)ret,
            (unsigned int)im_adc_get_state(&adc),
            (int)im_adc_get_last_status(&adc),
            (unsigned long)im_adc_get_error(&adc));
    if (ret == IM_OK) {
        started = true;
        IM_LOGI("ADC MID DMA CONTINUOUS: wait FRAME_READY");
        for (elapsed_ms = 0U;
             elapsed_ms < IM_ADC_EXAMPLE_DMA_CONTINUOUS_TIMEOUT_MS;
             elapsed_ms++) {
            if (__atomic_load_n(&context.frame_ready_count,
                                __ATOMIC_ACQUIRE) != 0U) {
                break;
            }
            if (__atomic_load_n(&context.error_flags, __ATOMIC_ACQUIRE) != 0U) {
                ret = IM_ERR_UNKNOWN;
                break;
            }
            os_msleep(1U);
        }
        if ((ret == IM_OK) &&
            (__atomic_load_n(&context.frame_ready_count, __ATOMIC_ACQUIRE) == 0U)) {
            ret = IM_ERR_TIMEOUT;
        }
        IM_LOGI("ADC MID DMA CONTINUOUS: wait finished ret=%d frames=%lu callback_samples=%lu state=%u status=%d errors=0x%08lx samples=%lu",
                (int)ret,
                (unsigned long)__atomic_load_n(&context.frame_ready_count, __ATOMIC_ACQUIRE),
                (unsigned long)__atomic_load_n(&context.callback_sample_count, __ATOMIC_ACQUIRE),
                (unsigned int)im_adc_get_state(&adc),
                (int)im_adc_get_last_status(&adc),
                (unsigned long)im_adc_get_error(&adc),
                (unsigned long)im_adc_get_sample_count(&adc));
        if ((ret == IM_OK) &&
            ((__atomic_load_n(&context.callback_sample_count, __ATOMIC_ACQUIRE) <
              request.sample_capacity) ||
             (im_adc_get_sample_count(&adc) < request.sample_capacity))) {
            ret = IM_ERR_IO;
            IM_LOGE("ADC MID DMA CONTINUOUS: frame accounting mismatch");
        }
    }

    if (started) {
        IM_LOGI("ADC MID DMA CONTINUOUS: stop");
        stop_ret = im_adc_stop(&adc);
        IM_LOGI("ADC MID DMA CONTINUOUS: stop returned ret=%d state=%u status=%d errors=0x%08lx",
                (int)stop_ret,
                (unsigned int)im_adc_get_state(&adc),
                (int)im_adc_get_last_status(&adc),
                (unsigned long)im_adc_get_error(&adc));
        started = false;
        if ((ret == IM_OK) && (stop_ret != IM_OK)) {
            ret = stop_ret;
        }
    }

    if (ret == IM_OK) {
        /* HAL owns cache maintenance; the public buffer already contains
         * value-only 12-bit samples after im_adc_stop() returns. */
        for (index = 0U; index < request.sample_capacity; index++) {
            uint8_t channel = request.channels[index % request.channel_count];

            IM_LOGI("ADC MID DMA CONTINUOUS: sample[%lu] CH%u = %lu (0x%03lx)",
                    (unsigned long)index,
                    (unsigned int)channel,
                    (unsigned long)s_im_adc_example_dma_continuous_samples[index],
                    (unsigned long)s_im_adc_example_dma_continuous_samples[index]);
        }
    }
    IM_LOGI("ADC MID DMA CONTINUOUS: deinit");
    deinit_ret = im_adc_deinit(&adc);
    IM_LOGI("ADC MID DMA CONTINUOUS: deinit returned ret=%d", (int)deinit_ret);
    return (ret != IM_OK) ? ret : deinit_ret;
}
