#include "im_adc_example_cpm.h"

#include <stddef.h>

#include "hal_cpm.h"
#include "im_log.h"

static const char *im_adc_example_cpm_parent_name(hal_cpm_id_t id)
{
    switch (id) {
    case HAL_CPM_ID_CLK_EXTAL:
        return "EXTAL";
    case HAL_CPM_ID_CLK_SCLK_A:
        return "SCLK_A";
    case HAL_CPM_ID_CLK_MPLL:
        return "MPLL";
    case HAL_CPM_ID_CLK_APLL_DIV8:
        return "APLL_DIV8";
    default:
        return "UNKNOWN";
    }
}

error_code_t im_adc_example_cpm_clock_config(adc_regs_t *adcx,
                                             const char *tag,
                                             uint32_t parent_sel,
                                             uint32_t requested_hz)
{
    hal_cpm_id_t cgu_id;
    hal_cpm_id_t gate_id;
    hal_cpm_id_t parent_after = HAL_CPM_ID_INVALID;
    uint32_t parent_rate_hz = 0U;
    uint32_t rate_hz = 0U;
    error_code_t ret;

    if ((adcx == NULL) || (tag == NULL) || (requested_hz == 0U)) {
        return IM_ERR_INVALID_PARAM;
    }

    cgu_id = (adcx == ADC0) ? HAL_CPM_ID_CLK_CGU_SADC0 :
                              HAL_CPM_ID_CLK_CGU_SADC1;
    gate_id = (adcx == ADC0) ? HAL_CPM_ID_GATE_SADC0 :
                               HAL_CPM_ID_GATE_SADC1;

    switch (parent_sel) {
    case 1:
        ret = hal_cpm_clk_set_parent(cgu_id, HAL_CPM_ID_CLK_EXTAL);
        break;
    case 2:
        ret = hal_cpm_clk_set_parent(cgu_id, HAL_CPM_ID_CLK_SCLK_A);
        break;
    case 3:
        ret = hal_cpm_clk_set_parent(cgu_id, HAL_CPM_ID_CLK_MPLL);
        break;
    default:
        ret = IM_OK;
        break;
    }
    if (ret != IM_OK) {
        IM_LOGE("%s: SADC clock parent select failed ret=%d", tag, (int)ret);
        return ret;
    }

    ret = hal_cpm_clk_set_rate_hz(cgu_id, requested_hz);
    if (ret != IM_OK) {
        IM_LOGE("%s: SADC clock set_rate(%lu) failed ret=%d",
                tag,
                (unsigned long)requested_hz,
                (int)ret);
        return ret;
    }
    ret = hal_cpm_clk_enable(cgu_id);
    if (ret != IM_OK) {
        IM_LOGE("%s: SADC CGU enable failed ret=%d", tag, (int)ret);
        return ret;
    }
    ret = hal_cpm_clk_enable(gate_id);
    if (ret != IM_OK) {
        IM_LOGE("%s: SADC gate enable failed ret=%d", tag, (int)ret);
        return ret;
    }

    (void)hal_cpm_clk_get_parent(cgu_id, &parent_after);
    (void)hal_cpm_clk_get_rate_hz(parent_after, &parent_rate_hz);
    (void)hal_cpm_clk_get_rate_hz(cgu_id, &rate_hz);
    IM_LOGI("%s: sadc clk instance=%s parent=%s(%lu Hz) "
            "requested=%lu achieved=%lu",
            tag,
            (adcx == ADC0) ? "ADC0" : "ADC1",
            im_adc_example_cpm_parent_name(parent_after),
            (unsigned long)parent_rate_hz,
            (unsigned long)requested_hz,
            (unsigned long)rate_hz);
    if (rate_hz != requested_hz) {
        IM_LOGW("%s: WARNING: SADC clock is %lu Hz, requested %lu Hz",
                tag,
                (unsigned long)rate_hz,
                (unsigned long)requested_hz);
    }
    return IM_OK;
}
