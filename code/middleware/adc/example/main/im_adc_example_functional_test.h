/**
 * @file im_adc_example_functional_test.h
 * @brief Full ADC MID API regression test entry point.
 */
#ifndef IM_ADC_EXAMPLE_FUNCTIONAL_TEST_H
#define IM_ADC_EXAMPLE_FUNCTIONAL_TEST_H

#include "im_error.h"

/**
 * @brief Run the full ADC MID API and hardware-path regression test.
 * @return IM_OK when every test case passes, otherwise the first SDK error
 *         detected by the test sequence.
 * @note Call from thread context. The test owns ADC0 for its duration and
 *       exercises Polling, IRQ, DMA, and continuous DMA paths.
 */
error_code_t im_adc_example_functional_test_run(void);

#endif
