/**
 * @file dtrng_ll_example.c
 * @brief DTRNG LL example: direct configuration and polling read.
 */

#include <stdbool.h>
#include <stdint.h>

#include "hal_cpm.h"
#include "im_error.h"
#include "im_log.h"
#include "im_time.h"
#include "ll_dtrng.h"

#define DTRNG_LL_SAMPLE_COUNT   (8U)
#define DTRNG_LL_TIMEOUT_US     (10000U)

static bool dtrng_ll_has_multiple_values(const uint32_t *samples,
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

static error_code_t dtrng_ll_read_word(uint32_t *word_out)
{
    const uint64_t deadline_us =
        sys_time_get_us() + (uint64_t)DTRNG_LL_TIMEOUT_US;

    ll_dtrng_enable(DTRNG);
    ll_dtrng_ready_clear(DTRNG);

    while (!ll_dtrng_random_ready(DTRNG)) {
        if (sys_time_get_us() >= deadline_us) {
            ll_dtrng_disable(DTRNG);
            return IM_ERR_TIMEOUT;
        }
    }
    *word_out = ll_dtrng_random_get(DTRNG);
    ll_dtrng_ready_clear(DTRNG);
    return IM_OK;
}

error_code_t dtrng_ll_example_run(void)
{
    uint32_t samples[DTRNG_LL_SAMPLE_COUNT];
    uint32_t index;
    bool clock_enabled = false;
    error_code_t cleanup_ret;
    error_code_t ret;

    if (!sys_time_is_initialized()) {
        return IM_ERR_NOT_READY;
    }

    ret = hal_cpm_clk_enable(HAL_CPM_ID_GATE_DTRNG);
    if (ret != IM_OK) {
        return ret;
    }
    clock_enabled = true;

    ll_dtrng_disable(DTRNG);
    ll_dtrng_reset_release(DTRNG);
    ll_dtrng_line_enable_set(DTRNG, DTRNG_LINE_ENABLE_ALL);
    ll_dtrng_div_num_set(DTRNG, 0U);
    ll_dtrng_interrupt_mask(DTRNG);
    ll_dtrng_ready_clear(DTRNG);

    if ((ll_dtrng_line_enable_get(DTRNG) != DTRNG_LINE_ENABLE_ALL) ||
        (ll_dtrng_div_num_get(DTRNG) != 0U)) {
        ret = IM_ERR_IO;
        goto out;
    }

    ret = IM_OK;
    for (index = 0U; (ret == IM_OK) && (index < DTRNG_LL_SAMPLE_COUNT);
         index++) {
        ret = dtrng_ll_read_word(&samples[index]);
    }
    if ((ret == IM_OK) &&
        !dtrng_ll_has_multiple_values(samples, DTRNG_LL_SAMPLE_COUNT)) {
        ret = IM_ERR_IO;
    }

out:
    ll_dtrng_disable(DTRNG);
    ll_dtrng_ready_clear(DTRNG);
    ll_dtrng_interrupt_mask(DTRNG);
    ll_dtrng_reset_assert(DTRNG);
    if (clock_enabled) {
        cleanup_ret = hal_cpm_clk_disable(HAL_CPM_ID_GATE_DTRNG);
        if ((ret == IM_OK) && (cleanup_ret != IM_OK)) {
            ret = cleanup_ret;
        }
    }
    if (ret == IM_OK) {
        IM_LOGI("DTRNG LL example: %u random words PASS",
                (unsigned int)DTRNG_LL_SAMPLE_COUNT);
        IM_LOGI("DTRNG LL example: PASS");
    } else {
        IM_LOGE("DTRNG LL example: FAIL ret=%d", (int)ret);
    }
    return ret;
}
