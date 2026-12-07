#include "im_adc_example.h"
#include "im_adc_example_functional_test.h"
#include "im_log.h"

/*
 * Optional SADC clock bring-up through CPM.
 *
 * IM_ADC_EXAMPLE_USE_CPM=0 (default) leaves the clock exactly as the board or
 * FPGA image left it, so the same example runs unchanged on FPGA.
 * IM_ADC_EXAMPLE_USE_CPM=1 selects the parent below, requests the rate and
 * enables the SADC CGU clock plus module gate before the example starts.
 */
#ifndef IM_ADC_EXAMPLE_USE_CPM
#define IM_ADC_EXAMPLE_USE_CPM          0
#endif
#ifndef IM_ADC_EXAMPLE_SADC_CLK_HZ
#define IM_ADC_EXAMPLE_SADC_CLK_HZ      24000000U
#endif
/* 0 = keep parent, 1 = EXTAL, 2 = SCLK_A, 3 = MPLL. */
#ifndef IM_ADC_EXAMPLE_SADC_CLK_PARENT_SEL
#define IM_ADC_EXAMPLE_SADC_CLK_PARENT_SEL  1
#endif

#if IM_ADC_EXAMPLE_USE_CPM
#include "im_adc_example_cpm.h"
#endif

/*
 * Select an ADC instance and one supported example, then rebuild and run.
 * The selected image configures ADC GPIO pinmux before main() starts.
 */

/* Select the ADC hardware instance. Valid values:
    IM_ADC_INSTANCE_0,
    IM_ADC_INSTANCE_1. */
#define IM_ADC_EXAMPLE_INSTANCE     IM_ADC_INSTANCE_0

/* Select one usage example. Valid values:
    IM_ADC_EXAMPLE_FUNCTIONAL_TEST,
    IM_ADC_EXAMPLE_POLLING_SINGLE,
    IM_ADC_EXAMPLE_POLLING_FINITE,
    IM_ADC_EXAMPLE_IRQ_SINGLE,
    IM_ADC_EXAMPLE_IRQ_FINITE,
    IM_ADC_EXAMPLE_DMA_SINGLE,
    IM_ADC_EXAMPLE_DMA_FINITE,
    IM_ADC_EXAMPLE_DMA_CONTINUOUS,
    IM_ADC_EXAMPLE_DMA_CONTINUOUS_STRESS. */
#define IM_ADC_EXAMPLE_SELECTION    IM_ADC_EXAMPLE_DMA_CONTINUOUS_STRESS

int main(void)
{
    error_code_t ret;

#if IM_ADC_EXAMPLE_USE_CPM
    /* Optional board bring-up; see im_adc_example_cpm.h for the API. */
    ret = im_adc_example_cpm_clock_config(
        (IM_ADC_EXAMPLE_INSTANCE == IM_ADC_INSTANCE_1) ? ADC1 : ADC0,
        "ADC MID example",
        IM_ADC_EXAMPLE_SADC_CLK_PARENT_SEL,
        IM_ADC_EXAMPLE_SADC_CLK_HZ);
    if (ret != IM_OK) {
        IM_LOGE("ADC MID example: SADC clock bring-up failed ret=%d",
                (int)ret);
        return (int)ret;
    }
#endif

    switch (IM_ADC_EXAMPLE_SELECTION) {
    case IM_ADC_EXAMPLE_FUNCTIONAL_TEST:
        IM_LOGI("ADC MID functional test begin");
        ret = im_adc_example_functional_test_run();
        if (ret == IM_OK) {
            IM_LOGI("ADC MID functional test passed");
        } else {
            IM_LOGE("ADC MID functional test failed ret=%d", (int)ret);
        }
        break;
    case IM_ADC_EXAMPLE_POLLING_SINGLE:
        ret = im_adc_example_polling_single_run(IM_ADC_EXAMPLE_INSTANCE);
        break;
    case IM_ADC_EXAMPLE_POLLING_FINITE:
        ret = im_adc_example_polling_finite_run(IM_ADC_EXAMPLE_INSTANCE);
        break;
    case IM_ADC_EXAMPLE_IRQ_SINGLE:
        ret = im_adc_example_irq_single_run(IM_ADC_EXAMPLE_INSTANCE);
        break;
    case IM_ADC_EXAMPLE_IRQ_FINITE:
        ret = im_adc_example_irq_finite_run(IM_ADC_EXAMPLE_INSTANCE);
        break;
    case IM_ADC_EXAMPLE_DMA_SINGLE:
        ret = im_adc_example_dma_single_run(IM_ADC_EXAMPLE_INSTANCE);
        break;
    case IM_ADC_EXAMPLE_DMA_FINITE:
        ret = im_adc_example_dma_finite_run(IM_ADC_EXAMPLE_INSTANCE);
        break;
    case IM_ADC_EXAMPLE_DMA_CONTINUOUS:
        ret = im_adc_example_dma_continuous_run(IM_ADC_EXAMPLE_INSTANCE);
        break;
    case IM_ADC_EXAMPLE_DMA_CONTINUOUS_STRESS:
        ret = im_adc_example_dma_continuous_stress_run(IM_ADC_EXAMPLE_INSTANCE);
        break;
    default:
        ret = IM_ERR_INVALID_PARAM;
        break;
    }

    /* Report the selected example result from the test application. */
    if (ret == IM_OK) {
        IM_LOGI("ADC MID example completed successfully, passed");
    } else {
        IM_LOGE("ADC MID example failed ret=%d", (int)ret);
    }

    return (int)ret;
}
