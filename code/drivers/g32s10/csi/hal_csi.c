/**
 * @file hal_csi.c
 * @brief HAL APIs for the G32S10 MIPI CSI-2 host.
 */
#include <inttypes.h>

#include "hal_csi.h"

#include "hal_cpm.h"
#include "im_check.h"
#include "im_log.h"
#include "im_time.h"

#define HAL_CSI_STOP_STATE_RETRY_COUNT       30U
#define HAL_CSI_STOP_STATE_RETRY_DELAY_US    2U
#define HAL_CSI_VC_FRAME_NUM_COUNT           4U

static bool s_hal_csi_is_initialized = false;

#if (CONFIG_SDK_ENABLE_DEBUG_HELPERS) && (CONFIG_CSI_ENABLE_DEBUG_HELPERS)
static void hal_csi_dump_reg(const char *instance_name, uint32_t offset,
                             const char *reg_name, uint32_t value)
{
    IM_LOGI("%s[0x%04x] %-24s = 0x%08x", instance_name, (unsigned int)offset,
            reg_name, (unsigned int)value);
}

static void hal_csi_dump_indexed_reg(const char *instance_name, uint32_t offset,
                                     const char *reg_name, uint32_t index,
                                     uint32_t value)
{
    IM_LOGI("%s[0x%04x] %-20s[%u] = 0x%08x", instance_name, (unsigned int)offset,
            reg_name, (unsigned int)index, (unsigned int)value);
}
#endif

static bool hal_csi_is_instance(const csi_regs_t *csix)
{
    return ll_csi_is_instance(csix);
}

static bool hal_csi_lane_count_is_valid(uint32_t lane_count)
{
    return lane_count == CSI_DATA_LANE_COUNT;
}

static bool hal_csi_error_mask_is_valid(hal_csi_error_mask_t errors)
{
    return (errors & ~HAL_CSI_ERROR_ALL) == 0U;
}

static void hal_csi_error_mask_to_registers(hal_csi_error_mask_t errors, uint32_t *mask1_out,
                                            uint32_t *mask2_out)
{
    uint32_t mask1 = 0U;
    uint32_t mask2 = 0U;

    if ((errors & HAL_CSI_ERROR_PHY_SOT_SYNC) != 0U) {
        mask1 |= CSI_ERR1_PHY_ERRSOTSYNCHS0_MASK;
    }
    if ((errors & HAL_CSI_ERROR_FRAME_BOUNDARY) != 0U) {
        mask1 |= CSI_ERR1_FRAME_BOUNDARY_MATCH_VC_MASK;
    }
    if ((errors & HAL_CSI_ERROR_FRAME_SEQUENCE) != 0U) {
        mask1 |= CSI_ERR1_FRAME_SEQUENCE_VC_MASK;
    }
    if ((errors & HAL_CSI_ERROR_FRAME_DATA) != 0U) {
        mask1 |= CSI_ERR1_FRAME_DATA_VC_MASK;
    }
    if ((errors & HAL_CSI_ERROR_LINE_BOUNDARY) != 0U) {
        mask1 |= CSI_ERR1_LINE_BOUNDARY_MATCH_DI0_3_MASK;
        mask2 |= CSI_ERR2_LINE_BOUNDARY_MATCH_DI4_7_MASK;
    }
    if ((errors & HAL_CSI_ERROR_LINE_SEQUENCE) != 0U) {
        mask1 |= CSI_ERR1_LINE_SEQUENCE_DI0_3_MASK;
        mask2 |= CSI_ERR2_LINE_SEQUENCE_DI4_7_MASK;
    }
    if ((errors & HAL_CSI_ERROR_CRC) != 0U) {
        mask1 |= CSI_ERR1_CRC_VC_MASK;
    }
    if ((errors & HAL_CSI_ERROR_ECC_DOUBLE) != 0U) {
        mask1 |= CSI_ERR1_ECC_DOUBLE_MASK;
    }
    if ((errors & HAL_CSI_ERROR_PHY_ESC) != 0U) {
        mask2 |= CSI_ERR2_PHY_ERRESC0_MASK;
    }
    if ((errors & HAL_CSI_ERROR_PHY_SOT_HS) != 0U) {
        mask2 |= CSI_ERR2_PHY_ERRSOTHS0_MASK;
    }
    if ((errors & HAL_CSI_ERROR_ECC_CORRECTED) != 0U) {
        mask2 |= CSI_ERR2_ECC_CORRECTED_VC_MASK;
    }
    if ((errors & HAL_CSI_ERROR_ID) != 0U) {
        mask2 |= CSI_ERR2_ID_VC_MASK;
    }

    *mask1_out = mask1;
    *mask2_out = mask2;
}

static hal_csi_error_mask_t hal_csi_error_registers_to_mask(uint32_t error1, uint32_t error2)
{
    hal_csi_error_mask_t errors = HAL_CSI_ERROR_NONE;

    if ((error1 & CSI_ERR1_PHY_ERRSOTSYNCHS0_MASK) != 0U) {
        errors |= HAL_CSI_ERROR_PHY_SOT_SYNC;
    }
    if ((error1 & CSI_ERR1_FRAME_BOUNDARY_MATCH_VC_MASK) != 0U) {
        errors |= HAL_CSI_ERROR_FRAME_BOUNDARY;
    }
    if ((error1 & CSI_ERR1_FRAME_SEQUENCE_VC_MASK) != 0U) {
        errors |= HAL_CSI_ERROR_FRAME_SEQUENCE;
    }
    if ((error1 & CSI_ERR1_FRAME_DATA_VC_MASK) != 0U) {
        errors |= HAL_CSI_ERROR_FRAME_DATA;
    }
    if (((error1 & CSI_ERR1_LINE_BOUNDARY_MATCH_DI0_3_MASK) != 0U) ||
        ((error2 & CSI_ERR2_LINE_BOUNDARY_MATCH_DI4_7_MASK) != 0U)) {
        errors |= HAL_CSI_ERROR_LINE_BOUNDARY;
    }
    if (((error1 & CSI_ERR1_LINE_SEQUENCE_DI0_3_MASK) != 0U) ||
        ((error2 & CSI_ERR2_LINE_SEQUENCE_DI4_7_MASK) != 0U)) {
        errors |= HAL_CSI_ERROR_LINE_SEQUENCE;
    }
    if ((error1 & CSI_ERR1_CRC_VC_MASK) != 0U) {
        errors |= HAL_CSI_ERROR_CRC;
    }
    if ((error1 & CSI_ERR1_ECC_DOUBLE_MASK) != 0U) {
        errors |= HAL_CSI_ERROR_ECC_DOUBLE;
    }
    if ((error2 & CSI_ERR2_PHY_ERRESC0_MASK) != 0U) {
        errors |= HAL_CSI_ERROR_PHY_ESC;
    }
    if ((error2 & CSI_ERR2_PHY_ERRSOTHS0_MASK) != 0U) {
        errors |= HAL_CSI_ERROR_PHY_SOT_HS;
    }
    if ((error2 & CSI_ERR2_ECC_CORRECTED_VC_MASK) != 0U) {
        errors |= HAL_CSI_ERROR_ECC_CORRECTED;
    }
    if ((error2 & CSI_ERR2_ID_VC_MASK) != 0U) {
        errors |= HAL_CSI_ERROR_ID;
    }

    return errors;
}

static hal_csi_error_mask_t hal_csi_error_masks_to_enabled_mask(uint32_t mask1, uint32_t mask2)
{
    uint32_t enabled1 = (~mask1) & CSI_ERR1_VALID_MASK;
    uint32_t enabled2 = (~mask2) & CSI_ERR2_VALID_MASK;

    return hal_csi_error_registers_to_mask(enabled1, enabled2);
}

static bool hal_csi_config_is_valid(const hal_csi_config_t *config)
{
    if (config == NULL) {
        return false;
    }

    /* ll_csi_lane_count_set() stores lane_count - 1U, so zero is never valid. */
    if (config->lane_count < 1U) {
        return false;
    }

    if (!hal_csi_lane_count_is_valid(config->lane_count)) {
        return false;
    }

    return true;
}

error_code_t hal_csi_struct_init(hal_csi_config_t *config_out)
{
    static const hal_csi_config_t default_config = HAL_CSI_DEFAULT_CONFIG_INIT;

    IM_HAL_PARAM_CHECK(config_out != NULL);

    *config_out = default_config;
    return IM_OK;
}

error_code_t hal_csi_init(csi_regs_t *csix, const hal_csi_config_t *config)
{
    error_code_t ret;

    IM_HAL_PARAM_CHECK(hal_csi_is_instance(csix));
    IM_HAL_PARAM_CHECK(hal_csi_config_is_valid(config));

    if (s_hal_csi_is_initialized) {
        return IM_ERR_BUSY;
    }

    ret = hal_cpm_clk_enable(HAL_CPM_ID_GATE_MIPI_CSI);
    if (ret != IM_OK) {
        return ret;
    }

    if (config->check_version) {
        uint32_t version = ll_csi_version_get(csix);

        if (version != CSI_VERSION_VALUE) {
            IM_LOGE("CSI0: unexpected version 0x%08" PRIx32, version);
            (void)hal_cpm_clk_disable(HAL_CPM_ID_GATE_MIPI_CSI);
            return IM_ERR_NOT_READY;
        }
    }

    ll_csi_phy_shutdown(csix);
    ll_csi_dphy_reset_assert(csix);
    ll_csi_host_reset_assert(csix);
    sys_time_delay_us(HAL_CSI_DEFAULT_RESET_DELAY_US);

    ll_csi_phy_enable(csix);
    ll_csi_dphy_reset_deassert(csix);
    ll_csi_host_reset_deassert(csix);
    sys_time_delay_us(HAL_CSI_DEFAULT_RESET_DELAY_US);

    ll_csi_phy_test_clear_assert(csix);
    sys_time_delay_us(HAL_CSI_DEFAULT_RESET_DELAY_US);
    ll_csi_lane_count_set(csix, config->lane_count);

    if (config->unmask_errors) {
        ll_csi_error_unmask_all(csix);
    } else {
        ll_csi_error_mask_all(csix);
    }

    s_hal_csi_is_initialized = true;
    return IM_OK;
}

void hal_csi_deinit(csi_regs_t *csix)
{
    error_code_t ret;

    IM_HAL_PARAM_CHECK_RETURN_VOID(hal_csi_is_instance(csix));

    if (!s_hal_csi_is_initialized) {
        return;
    }

    ll_csi_error_mask_all(csix);
    ll_csi_host_reset_assert(csix);
    ll_csi_dphy_reset_assert(csix);
    ll_csi_phy_shutdown(csix);
    ret = hal_cpm_clk_disable(HAL_CPM_ID_GATE_MIPI_CSI);
    if (ret != IM_OK) {
        IM_LOGE("CSI0: clock disable failed ret=%d", (int)ret);
        return;
    }
    s_hal_csi_is_initialized = false;
}

error_code_t hal_csi_wait_lanes_stop(const csi_regs_t *csix)
{
    uint32_t retry;

    IM_HAL_PARAM_CHECK(hal_csi_is_instance(csix));

    for (retry = 0U; retry < HAL_CSI_STOP_STATE_RETRY_COUNT; ++retry) {
        if (ll_csi_phy_lanes_are_stopped(csix)) {
            return IM_OK;
        }
        sys_time_delay_us(HAL_CSI_STOP_STATE_RETRY_DELAY_US);
    }

    return IM_ERR_TIMEOUT;
}

error_code_t hal_csi_get_status(const csi_regs_t *csix, hal_csi_state_t *state_out)
{
    uint32_t error1;
    uint32_t error2;
    hal_csi_error_mask_t pending_errors;

    IM_HAL_PARAM_CHECK(hal_csi_is_instance(csix));
    IM_HAL_PARAM_CHECK(state_out != NULL);

    error1 = ll_csi_error1_get(csix);
    error2 = ll_csi_error2_get(csix);
    pending_errors = hal_csi_error_registers_to_mask(error1, error2);

    state_out->version_supported = ll_csi_version_get(csix) == CSI_VERSION_VALUE;
    state_out->phy_enabled = ll_csi_phy_is_enabled(csix);
    state_out->dphy_reset_deasserted = ll_csi_dphy_reset_is_deasserted(csix);
    state_out->host_reset_deasserted = ll_csi_host_reset_is_deasserted(csix);
    state_out->active_lane_count = ll_csi_lane_count_get(csix);
    state_out->lanes_stopped = ll_csi_phy_lanes_are_stopped(csix);
    state_out->clock_lane_stopped = ll_csi_phy_clk_lane_is_stopped(csix);
    state_out->data_lanes_stopped = ll_csi_phy_data0_lane_is_stopped(csix);
    state_out->clock_lane_hs_active = ll_csi_phy_clk_lane_is_hs_active(csix);
    state_out->clock_lane_in_ulps = !ll_csi_phy_clk_lane_is_not_ulps(csix);
    state_out->data_lanes_in_ulps = ll_csi_phy_data0_lane_is_ulps(csix);
    state_out->has_pending_errors = pending_errors != HAL_CSI_ERROR_NONE;
    state_out->pending_errors = pending_errors;
    state_out->enabled_errors = hal_csi_error_masks_to_enabled_mask(
        ll_csi_error_mask1_get(csix), ll_csi_error_mask2_get(csix));

    return IM_OK;
}

error_code_t hal_csi_mask_errors(csi_regs_t *csix, hal_csi_error_mask_t errors)
{
    uint32_t mask1;
    uint32_t mask2;

    IM_HAL_PARAM_CHECK(hal_csi_is_instance(csix));
    IM_HAL_PARAM_CHECK(hal_csi_error_mask_is_valid(errors));

    hal_csi_error_mask_to_registers(errors, &mask1, &mask2);
    ll_csi_error1_mask(csix, mask1);
    ll_csi_error2_mask(csix, mask2);
    return IM_OK;
}

error_code_t hal_csi_unmask_errors(csi_regs_t *csix, hal_csi_error_mask_t errors)
{
    uint32_t mask1;
    uint32_t mask2;

    IM_HAL_PARAM_CHECK(hal_csi_is_instance(csix));
    IM_HAL_PARAM_CHECK(hal_csi_error_mask_is_valid(errors));

    hal_csi_error_mask_to_registers(errors, &mask1, &mask2);
    ll_csi_error1_unmask(csix, mask1);
    ll_csi_error2_unmask(csix, mask2);
    return IM_OK;
}

error_code_t hal_csi_regs_dump(const csi_regs_t *csix)
{
#if (CONFIG_SDK_ENABLE_DEBUG_HELPERS) && (CONFIG_CSI_ENABLE_DEBUG_HELPERS)
    const char *name;
    uint32_t index;

    IM_HAL_PARAM_CHECK(hal_csi_is_instance(csix));

    name = (csix == CSI0) ? "CSI0" : "CSI";
    IM_LOGI("%s register dump begin", name);
    IM_LOGI("%s addr:       0x%08x", name, (unsigned int)(uintptr_t)csix);

    hal_csi_dump_reg(name, 0x000U, "VERSION", csix->version);
    hal_csi_dump_reg(name, 0x004U, "N_LANES", csix->n_lanes);
    hal_csi_dump_reg(name, 0x008U, "PHY_SHUTDOWNZ", csix->phy_shutdownz);
    hal_csi_dump_reg(name, 0x00CU, "DPHY_RSTZ", csix->dphy_rstz);
    hal_csi_dump_reg(name, 0x010U, "CSI2_RESETN", csix->csi2_resetn);
    hal_csi_dump_reg(name, 0x014U, "PHY_STATE", csix->phy_state);
    hal_csi_dump_reg(name, 0x018U, "DATA_IDS_1", csix->data_ids_1);
    hal_csi_dump_reg(name, 0x01CU, "DATA_IDS_2", csix->data_ids_2);
    hal_csi_dump_reg(name, 0x020U, "ERR1", csix->err1);
    hal_csi_dump_reg(name, 0x024U, "ERR2", csix->err2);
    hal_csi_dump_reg(name, 0x028U, "MASK1", csix->mask1);
    hal_csi_dump_reg(name, 0x02CU, "MASK2", csix->mask2);
    hal_csi_dump_reg(name, 0x030U, "PHY_TST_CTRL0", csix->phy_tst_ctrl0);
    hal_csi_dump_reg(name, 0x034U, "PHY_TST_CTRL1", csix->phy_tst_ctrl1);

    for (index = 0U; index < HAL_CSI_VC_FRAME_NUM_COUNT; ++index) {
        hal_csi_dump_indexed_reg(name, 0x040U + (index * 4U),
                                 "VC_FRAME_NUM", index, csix->vc_frame_num[index]);
    }

    IM_LOGI("%s register dump end", name);
    return IM_OK;
#else
    (void)csix;
    return IM_ERR_UNSUPPORTED;
#endif
}
