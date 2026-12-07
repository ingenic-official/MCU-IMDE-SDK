#include "im_adc_example.h"

#include "im_log.h"

/* 本例单帧采样的通道数量；需与下方通道数组和输出缓冲区容量保持一致。 */
#define IM_ADC_EXAMPLE_DMA_SINGLE_CHANNEL_COUNT     2U

/* 按顺序采样的 ADC 通道列表，本例依次采集 CH0 和 CH1。 */
static const uint8_t s_im_adc_example_dma_single_channels[] = {0U, 1U};
/* 由调用方提供的单帧 DMA 输出缓冲区；按 MID 要求保持 4 字节对齐。 */
static uint32_t s_im_adc_example_dma_single_samples[IM_ADC_EXAMPLE_DMA_SINGLE_CHANNEL_COUNT] __attribute__((aligned(4)));

error_code_t im_adc_example_dma_single_run(im_adc_instance_t instance)
{
    im_adc_t adc = {0};
    im_adc_config_t config;
    im_adc_request_t request;
    error_code_t ret;
    error_code_t deinit_ret;
    uint32_t index;

    im_adc_config_struct_init(&config);
    config.instance = instance;
    config.run_mode = IM_ADC_RUN_MODE_DMA;
    ret = im_adc_init(&adc, &config);
    if (ret != IM_OK) {
        return ret;
    }

    im_adc_request_struct_init(&request);
    request.mode = IM_ADC_ACQUISITION_SINGLE;
    request.channel_count = IM_ADC_EXAMPLE_DMA_SINGLE_CHANNEL_COUNT;
    for (index = 0U; index < request.channel_count; index++) {
        request.channels[index] = s_im_adc_example_dma_single_channels[index];
    }
    request.sample_buffer_out = s_im_adc_example_dma_single_samples;
    request.sample_capacity = IM_ADC_EXAMPLE_DMA_SINGLE_CHANNEL_COUNT;

    ret = im_adc_start(&adc, &request);
    if (ret == IM_OK) {
        ret = im_adc_wait(&adc, 1000U);
    }
    if (ret == IM_OK) {
        for (index = 0U; index < request.sample_capacity; index++) {
            IM_LOGI("ADC MID DMA SINGLE: sample[%lu] CH%u = %lu (0x%03lx)",
                    (unsigned long)index,
                    (unsigned int)request.channels[index % request.channel_count],
                    (unsigned long)s_im_adc_example_dma_single_samples[index],
                    (unsigned long)s_im_adc_example_dma_single_samples[index]);
        }
    }

    deinit_ret = im_adc_deinit(&adc);
    return (ret != IM_OK) ? ret : deinit_ret;
}
