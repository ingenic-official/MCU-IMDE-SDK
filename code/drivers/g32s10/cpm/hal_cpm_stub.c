#include "hal_cpm.h"
#include "im_check.h"

error_code_t hal_cpm_init(void)
{
    return IM_OK;
}

error_code_t hal_cpm_clk_enable(hal_cpm_id_t id)
{
    (void)id;

    return IM_OK;
}

error_code_t hal_cpm_clk_disable(hal_cpm_id_t id)
{
    (void)id;

    return IM_OK;
}

error_code_t hal_cpm_clk_is_enabled(hal_cpm_id_t id, bool *is_enabled_out)
{
    (void)id;

    if (is_enabled_out != NULL) {
        *is_enabled_out = false;
    }

    return IM_OK;
}

error_code_t hal_cpm_clk_get_rate_hz(hal_cpm_id_t id, uint32_t *rate_hz_out)
{
    (void)id;

    if (rate_hz_out != NULL) {
        *rate_hz_out = 0U;
    }

    return IM_OK;
}

error_code_t hal_cpm_clk_set_rate_hz(hal_cpm_id_t id, uint32_t rate_hz)
{
    (void)id;
    (void)rate_hz;

    return IM_OK;
}

error_code_t hal_cpm_clk_get_parent(hal_cpm_id_t id,
                                    hal_cpm_id_t *parent_id_out)
{
    (void)id;

    if (parent_id_out != NULL) {
        *parent_id_out = HAL_CPM_ID_INVALID;
    }

    return IM_OK;
}

error_code_t hal_cpm_clk_set_parent(hal_cpm_id_t id, hal_cpm_id_t parent_id)
{
    (void)id;
    (void)parent_id;

    return IM_OK;
}

error_code_t hal_cpm_rosc2_trim(void)
{
    return IM_OK;
}

error_code_t hal_cpm_clk_get_count(uint32_t *count_out)
{
    IM_HAL_PARAM_CHECK(count_out != NULL);

    return IM_ERR_UNSUPPORTED;
}

error_code_t hal_cpm_clk_get_info(uint32_t id, hal_cpm_clk_info_t *info_out)
{
    IM_HAL_PARAM_CHECK(info_out != NULL);
    (void)id;

    return IM_ERR_UNSUPPORTED;
}

error_code_t hal_cpm_clk_get_gate_reg_count(uint32_t *count_out)
{
    IM_HAL_PARAM_CHECK(count_out != NULL);

    return IM_ERR_UNSUPPORTED;
}

error_code_t hal_cpm_clk_get_gate_reg_info(uint32_t index,
                                           hal_cpm_gate_reg_info_t *info_out)
{
    IM_HAL_PARAM_CHECK(info_out != NULL);
    (void)index;

    return IM_ERR_UNSUPPORTED;
}
