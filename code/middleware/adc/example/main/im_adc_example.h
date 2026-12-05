/**
 * @file im_adc_example.h
 * @brief Selectable ADC middleware usage examples.
 */
#ifndef IM_ADC_EXAMPLE_H
#define IM_ADC_EXAMPLE_H

#include "im_adc.h"

/** Application example selected by main.c. */
typedef enum {
    IM_ADC_EXAMPLE_FUNCTIONAL_TEST = 0,     /**< Run the complete MID API regression test. */
    IM_ADC_EXAMPLE_POLLING_SINGLE,          /**< Run one synchronous Polling frame. */
    IM_ADC_EXAMPLE_POLLING_FINITE,          /**< Fill a finite buffer synchronously by Polling. */
    IM_ADC_EXAMPLE_IRQ_SINGLE,              /**< Run one interrupt-driven sampling frame. */
    IM_ADC_EXAMPLE_IRQ_FINITE,              /**< Fill a finite buffer through ADC IRQs. */
    IM_ADC_EXAMPLE_DMA_SINGLE,              /**< Transfer one sampling frame through DMA. */
    IM_ADC_EXAMPLE_DMA_FINITE,              /**< Fill a finite buffer through DMA. */
    IM_ADC_EXAMPLE_DMA_CONTINUOUS,          /**< Run cyclic DMA until the example stops it. */
    IM_ADC_EXAMPLE_DMA_CONTINUOUS_STRESS,   /**< Run a long-running cyclic DMA stress test. */
    IM_ADC_EXAMPLE_COUNT,                   /**< Number of selectable example identifiers. */
} im_adc_example_id_t;

/**
 * @brief Run the ADC MID polling single-frame example.
 * @param instance ADC hardware instance to use.
 * @return IM_OK on success, otherwise an SDK error code.
 * @note Call from thread context. The example performs one synchronous
 *       conversion frame and then releases the ADC middleware object.
 */
error_code_t im_adc_example_polling_single_run(im_adc_instance_t instance);

/**
 * @brief Run the ADC MID polling finite-acquisition example.
 * @param instance ADC hardware instance to use.
 * @return IM_OK on success, otherwise an SDK error code.
 * @note Call from thread context. The example synchronously fills a finite
 *       caller-owned sample buffer before releasing the ADC object.
 */
error_code_t im_adc_example_polling_finite_run(im_adc_instance_t instance);

/**
 * @brief Run the ADC MID interrupt-driven single-frame example.
 * @param instance ADC hardware instance to use.
 * @return IM_OK on success, otherwise an SDK error code.
 * @note Call from thread context. ADC completion is delivered through the
 *       registered callback and the example waits for the result before
 *       releasing the ADC middleware object.
 */
error_code_t im_adc_example_irq_single_run(im_adc_instance_t instance);

/**
 * @brief Run the ADC MID interrupt-driven finite-acquisition example.
 * @param instance ADC hardware instance to use.
 * @return IM_OK on success, otherwise an SDK error code.
 * @note Call from thread context. The example uses ADC IRQ callbacks to
 *       complete a finite request and must not be started from an ISR.
 */
error_code_t im_adc_example_irq_finite_run(im_adc_instance_t instance);

/**
 * @brief Run the ADC MID DMA single-frame example.
 * @param instance ADC hardware instance to use.
 * @return IM_OK on success, otherwise an SDK error code.
 * @note Call from thread context. DMA completion is reported asynchronously
 *       and the example waits for completion before releasing the ADC object.
 */
error_code_t im_adc_example_dma_single_run(im_adc_instance_t instance);

/**
 * @brief Run the ADC MID DMA finite-acquisition example.
 * @param instance ADC hardware instance to use.
 * @return IM_OK on success, otherwise an SDK error code.
 * @note Call from thread context. The example waits for the finite DMA
 *       transfer to complete before releasing the ADC middleware object.
 */
error_code_t im_adc_example_dma_finite_run(im_adc_instance_t instance);

/**
 * @brief Run the ADC MID continuous cyclic-DMA example.
 * @param instance ADC hardware instance to use.
 * @return IM_OK on success, otherwise an SDK error code.
 * @note Call from thread context. The ADC and DMA continue running after
 *       startup until the example calls im_adc_stop(); stopping must be
 *       performed by thread context and must not be called from an ADC or
 *       DMA event callback.
 */
error_code_t im_adc_example_dma_continuous_run(im_adc_instance_t instance);

/**
 * @brief Run the ADC MID continuous cyclic-DMA stress example.
 * @param instance ADC hardware instance to use.
 * @return IM_OK on success, otherwise an SDK error code.
 * @note Call from thread context. The stress loop keeps ADC/DMA active until
 *       its runtime condition ends, then calls im_adc_stop() from thread
 *       context; do not stop the device from an ADC or DMA event callback.
 */
error_code_t im_adc_example_dma_continuous_stress_run(im_adc_instance_t instance);

#endif
