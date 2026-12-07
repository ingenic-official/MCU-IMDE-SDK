#include "im_clk.h"

#include "im_check.h"
#include "hal_cpm.h"

error_code_t im_clk_summary(im_clk_summary_cb_t callback, void *user_ctx)
{
    hal_cpm_clk_info_t hal_info;
    im_clk_summary_t summary;
    uint32_t count;
    uint32_t id;
    error_code_t ret;

    IM_PARAM_CHECK(callback != NULL);

    ret = hal_cpm_clk_get_count(&count);
    if (ret != IM_OK) {
        return ret;
    }
    for (id = 0U; id < count; id++) {
        ret = hal_cpm_clk_get_info(id, &hal_info);
        if (ret != IM_OK) {
            return ret;
        }
        summary.id = hal_info.id;
        summary.name = hal_info.name;
        summary.parent = hal_info.parent;
        summary.enabled = hal_info.enabled;
        summary.gate_present = hal_info.gate_present;
        summary.gate_enabled = hal_info.gate_enabled;
        summary.busy = hal_info.busy;
        summary.enable_count = hal_info.enable_count;
        summary.rate_hz = hal_info.rate_hz;
        summary.div_num = hal_info.div_num;
        summary.div_den = hal_info.div_den;
        callback(&summary, user_ctx);
    }
    return IM_OK;
}

error_code_t im_clk_get_gate_reg_count(uint32_t *count_out)
{
    IM_PARAM_CHECK(count_out != NULL);

    return hal_cpm_clk_get_gate_reg_count(count_out);
}

error_code_t im_clk_get_gate_reg_info(uint32_t index,
                                      im_clk_gate_reg_t *info_out)
{
    hal_cpm_gate_reg_info_t hal_info;
    error_code_t ret;

    IM_PARAM_CHECK(info_out != NULL);

    ret = hal_cpm_clk_get_gate_reg_info(index, &hal_info);
    if (ret != IM_OK) {
        return ret;
    }

    info_out->name = hal_info.name;
    info_out->address = hal_info.address;
    info_out->value = hal_info.value;
    return IM_OK;
}
