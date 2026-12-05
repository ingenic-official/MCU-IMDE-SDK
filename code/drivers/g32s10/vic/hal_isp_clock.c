/**
 * @file hal_isp_clock.c
 * @brief HAL APIs for the G32S10 ISP module clock.
 */
#include "hal_isp_clock.h"

#include "hal_cpm.h"
#include "im_check.h"

/**
 * @brief ISP clock resource; unlike JPEG/MSCALER there is no gate bit, so the
 *        CGU divider is the whole enable path (ISP is absent from the HP1 gates).
 */
typedef struct {
    hal_cpm_id_t module_clock;
    hal_cpm_id_t parent;
    uint32_t default_freq_hz;
} hal_isp_clock_resource_t;

static const hal_isp_clock_resource_t s_hal_isp_clock = {
    .module_clock = HAL_CPM_ID_CLK_CGU_ISPM,
    /* SCLK_A is the CGU's reset source for ISPM, so this pins down the parent
     * the divider below is computed against. */
    .parent = HAL_CPM_ID_CLK_SCLK_A,
    .default_freq_hz = HAL_ISP_CLOCK_DEFAULT_HZ,
};

error_code_t hal_isp_clock_enable(void)
{
    error_code_t ret;

    ret = hal_cpm_clk_set_parent(s_hal_isp_clock.module_clock, s_hal_isp_clock.parent);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_cpm_clk_set_rate_hz(s_hal_isp_clock.module_clock,
                                  s_hal_isp_clock.default_freq_hz);
    if (ret != IM_OK) {
        return ret;
    }

    return hal_cpm_clk_enable(s_hal_isp_clock.module_clock);
}

error_code_t hal_isp_clock_disable(void)
{
    return hal_cpm_clk_disable(s_hal_isp_clock.module_clock);
}

error_code_t hal_isp_clock_set_rate_hz(uint32_t rate_hz)
{
    IM_HAL_PARAM_CHECK(rate_hz != 0U);

    return hal_cpm_clk_set_rate_hz(s_hal_isp_clock.module_clock, rate_hz);
}

error_code_t hal_isp_clock_get_rate_hz(uint32_t *rate_hz_out)
{
    IM_HAL_PARAM_CHECK(rate_hz_out != NULL);

    return hal_cpm_clk_get_rate_hz(s_hal_isp_clock.module_clock, rate_hz_out);
}
