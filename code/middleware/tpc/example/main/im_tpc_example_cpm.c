#include "im_tpc_example_cpm.h"

#include <stdbool.h>
#include <stddef.h>

#include "hal_cpm.h"
#include "im_log.h"

static const char *im_tpc_example_cpm_parent_name(hal_cpm_id_t id)
{
    switch (id) {
    case HAL_CPM_ID_CLK_SCLK_A:
        return "SCLK_A";
    case HAL_CPM_ID_CLK_MPLL:
        return "MPLL";
    default:
        return "UNKNOWN";
    }
}

error_code_t im_tpc_example_cpm_clock_config(const char *tag,
                                             uint32_t parent_sel,
                                             uint32_t requested_hz)
{
    hal_cpm_id_t parent_after = HAL_CPM_ID_INVALID;
    uint32_t parent_rate_hz = 0U;
    uint32_t rate_hz = 0U;
    bool cgu_enabled = false;
    bool gate_enabled = false;
    error_code_t ret;

    if ((tag == NULL) || (requested_hz == 0U) || (parent_sel > 2U)) {
        return IM_ERR_INVALID_PARAM;
    }

    switch (parent_sel) {
    case 1U:
        ret = hal_cpm_clk_set_parent(HAL_CPM_ID_CLK_CGU_TPC,
                                     HAL_CPM_ID_CLK_SCLK_A);
        break;
    case 2U:
        ret = hal_cpm_clk_set_parent(HAL_CPM_ID_CLK_CGU_TPC,
                                     HAL_CPM_ID_CLK_MPLL);
        break;
    default:
        ret = IM_OK;
        break;
    }
    if (ret != IM_OK) {
        IM_LOGE("%s: TPC clock parent select failed ret=%d", tag, (int)ret);
        return ret;
    }

    ret = hal_cpm_clk_set_rate_hz(HAL_CPM_ID_CLK_CGU_TPC, requested_hz);
    if (ret != IM_OK) {
        IM_LOGE("%s: TPC clock set_rate(%lu) failed ret=%d",
                tag, (unsigned long)requested_hz, (int)ret);
        return ret;
    }
    ret = hal_cpm_clk_enable(HAL_CPM_ID_CLK_CGU_TPC);
    if (ret != IM_OK) {
        IM_LOGE("%s: TPC CGU enable failed ret=%d", tag, (int)ret);
        return ret;
    }
    ret = hal_cpm_clk_enable(HAL_CPM_ID_GATE_TPC);
    if (ret != IM_OK) {
        IM_LOGE("%s: TPC gate enable failed ret=%d", tag, (int)ret);
        return ret;
    }

    ret = hal_cpm_clk_get_parent(HAL_CPM_ID_CLK_CGU_TPC, &parent_after);
    if (ret == IM_OK) {
        ret = hal_cpm_clk_get_rate_hz(parent_after, &parent_rate_hz);
    }
    if (ret == IM_OK) {
        ret = hal_cpm_clk_get_rate_hz(HAL_CPM_ID_CLK_CGU_TPC, &rate_hz);
    }
    if (ret == IM_OK) {
        ret = hal_cpm_clk_is_enabled(HAL_CPM_ID_CLK_CGU_TPC, &cgu_enabled);
    }
    if (ret == IM_OK) {
        ret = hal_cpm_clk_is_enabled(HAL_CPM_ID_GATE_TPC, &gate_enabled);
    }
    if (ret != IM_OK) {
        IM_LOGE("%s: TPC clock readback failed ret=%d", tag, (int)ret);
        return ret;
    }

    IM_LOGI("%s: tpc clk parent=%s(%lu Hz) requested=%lu "
            "achieved=%lu cgu=%u gate=%u",
            tag,
            im_tpc_example_cpm_parent_name(parent_after),
            (unsigned long)parent_rate_hz,
            (unsigned long)requested_hz,
            (unsigned long)rate_hz,
            cgu_enabled ? 1U : 0U,
            gate_enabled ? 1U : 0U);
    if ((rate_hz != requested_hz) || !cgu_enabled || !gate_enabled) {
        IM_LOGE("%s: TPC clock mismatch requested=%lu achieved=%lu "
                "cgu=%u gate=%u",
                tag,
                (unsigned long)requested_hz,
                (unsigned long)rate_hz,
                cgu_enabled ? 1U : 0U,
                gate_enabled ? 1U : 0U);
        return IM_ERR_UNSUPPORTED;
    }
    return IM_OK;
}
