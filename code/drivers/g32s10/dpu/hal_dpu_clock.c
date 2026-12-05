/**
 * @file hal_dpu_clock.c
 * @brief DPU (LCD) module clock control for G32S10.
 */
#include "hal_dpu_clock.h"

#include <stddef.h>

#include "hal_cpm.h"
#include "im_check.h"
#include "im_log.h"

typedef struct {
    hal_cpm_id_t module_clock; /* LCD CGU divider: the pixel-clock source. */
    hal_cpm_id_t gate;         /* LCD bus/register gate. */
    hal_cpm_id_t parent;       /* CGU input clock. */
} hal_dpu_clock_resource_t;

static const hal_dpu_clock_resource_t s_hal_dpu_clock = {
    .module_clock = HAL_CPM_ID_CLK_CGU_LCD,
    .gate         = HAL_CPM_ID_GATE_LCD,
    /* CGU_LCD takes SCLK_A, whose source is APLL and selected by the SPL. */
    .parent       = HAL_CPM_ID_CLK_SCLK_A,
};

error_code_t hal_dpu_clock_enable(uint32_t pixel_clock_hz)
{
    error_code_t ret;

    /* Parent, then initial rate, then CGU clock, then the gate. */
    ret = hal_cpm_clk_set_parent(s_hal_dpu_clock.module_clock, s_hal_dpu_clock.parent);
    if (ret != IM_OK) {
        return ret;
    }

    if (pixel_clock_hz != 0U) {
        ret = hal_cpm_clk_set_rate_hz(s_hal_dpu_clock.module_clock, pixel_clock_hz);
        if (ret != IM_OK) {
            return ret;
        }
    }

    ret = hal_cpm_clk_enable(s_hal_dpu_clock.module_clock);
    if (ret != IM_OK) {
        return ret;
    }

    /* Gate last: the divider must already run before the bus is opened. */
    ret = hal_cpm_clk_enable(s_hal_dpu_clock.gate);
    if (ret != IM_OK) {
        /* Same two-step rollback as jpegd/vic: leave nothing open. */
        (void)hal_cpm_clk_disable(s_hal_dpu_clock.module_clock);
        return ret;
    }

    return IM_OK;
}

error_code_t hal_dpu_clock_disable(void)
{
    error_code_t ret;

    /* Reverse order of enable(): gate first, then the CGU clock. */
    ret = hal_cpm_clk_disable(s_hal_dpu_clock.gate);
    if (ret != IM_OK) {
        /* Keep the CGU clock: cutting it while the gate is still open is
         * worse than leaving it.  The caller ignores the return value, so log
         * here rather than leak an always-on module clock silently. */
        IM_LOGW("dpu: LCD gate disable failed (%d), CGU clock kept on", (int)ret);
        return ret;
    }

    return hal_cpm_clk_disable(s_hal_dpu_clock.module_clock);
}

error_code_t hal_dpu_clock_set_rate_hz(uint32_t rate_hz)
{
    IM_HAL_PARAM_CHECK(rate_hz != 0U);

    return hal_cpm_clk_set_rate_hz(s_hal_dpu_clock.module_clock, rate_hz);
}

error_code_t hal_dpu_clock_get_rate_hz(uint32_t *rate_hz_out)
{
    IM_HAL_PARAM_CHECK(rate_hz_out != NULL);

    return hal_cpm_clk_get_rate_hz(s_hal_dpu_clock.module_clock, rate_hz_out);
}

bool hal_dpu_clock_is_enabled(void)
{
    bool cgu_enabled = false;
    bool gate_enabled = false;

    if (hal_cpm_clk_is_enabled(s_hal_dpu_clock.module_clock, &cgu_enabled) != IM_OK) {
        return false;
    }

    if (hal_cpm_clk_is_enabled(s_hal_dpu_clock.gate, &gate_enabled) != IM_OK) {
        return false;
    }

    return cgu_enabled && gate_enabled;
}
