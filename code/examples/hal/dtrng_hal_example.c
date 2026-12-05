/**
 * @file dtrng_hal_example.c
 * @brief DTRNG HAL example: initialization, configuration, and random words.
 */

#include <stdbool.h>
#include <stdint.h>

#include "hal_cpm.h"
#include "hal_dtrng.h"
#include "im_error.h"
#include "im_log.h"

#define DTRNG_HAL_SAMPLE_COUNT  (8U)

static bool dtrng_hal_has_multiple_values(const uint32_t *samples,
                                          uint32_t count)
{
    uint32_t index;

    for (index = 1U; index < count; index++) {
        if (samples[index] != samples[0]) {
            return true;
        }
    }
    return false;
}

error_code_t dtrng_hal_example_run(void)
{
    hal_dtrng_init_t init;
    uint32_t samples[DTRNG_HAL_SAMPLE_COUNT];
    uint32_t line_enable = 0U;
    uint32_t div_num = 0U;
    uint32_t index;
    bool clock_enabled = false;
    bool initialized = false;
    error_code_t cleanup_ret;
    error_code_t ret;

    ret = hal_dtrng_init_config_default(&init);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_cpm_clk_enable(HAL_CPM_ID_GATE_DTRNG);
    if (ret != IM_OK) {
        return ret;
    }
    clock_enabled = true;

    ret = hal_dtrng_init(DTRNG, &init);
    if (ret != IM_OK) {
        goto out;
    }
    initialized = true;

    ret = hal_dtrng_line_enable_get(DTRNG, &line_enable);
    if (ret == IM_OK) {
        ret = hal_dtrng_div_num_get(DTRNG, &div_num);
    }
    if ((ret == IM_OK) &&
        ((line_enable != init.line_enable) || (div_num != init.div_num))) {
        IM_LOGE("DTRNG HAL example: config mismatch line=%u/%u div=%u/%u",
                (unsigned int)line_enable,
                (unsigned int)init.line_enable,
                (unsigned int)div_num,
                (unsigned int)init.div_num);
        ret = IM_ERR_IO;
    }

    for (index = 0U; (ret == IM_OK) && (index < DTRNG_HAL_SAMPLE_COUNT);
         index++) {
        ret = hal_dtrng_random_get(DTRNG, &samples[index]);
    }
    if ((ret == IM_OK) &&
        !dtrng_hal_has_multiple_values(samples, DTRNG_HAL_SAMPLE_COUNT)) {
        ret = IM_ERR_IO;
    }

out:
    if (initialized) {
        cleanup_ret = hal_dtrng_deinit(DTRNG);
        if ((ret == IM_OK) && (cleanup_ret != IM_OK)) {
            ret = cleanup_ret;
        }
    }
    if (clock_enabled) {
        cleanup_ret = hal_cpm_clk_disable(HAL_CPM_ID_GATE_DTRNG);
        if ((ret == IM_OK) && (cleanup_ret != IM_OK)) {
            ret = cleanup_ret;
        }
    }
    if (ret == IM_OK) {
        IM_LOGI("DTRNG HAL example: %u random words PASS",
                (unsigned int)DTRNG_HAL_SAMPLE_COUNT);
        IM_LOGI("DTRNG HAL example: PASS");
    } else {
        IM_LOGE("DTRNG HAL example: FAIL ret=%d", (int)ret);
    }
    return ret;
}
