/**
 * @file hal_dphy_rx.c
 * @brief HAL APIs for the G32S10 MIPI D-PHY RX block.
 */
#include "hal_dphy_rx.h"

#include "im_check.h"
#include "im_log.h"

#define HAL_DPHY_RX_INVALID_SETTLE_TIME ((uint8_t)0xFFU)

#if (CONFIG_SDK_ENABLE_DEBUG_HELPERS) && (CONFIG_CSI_ENABLE_DEBUG_HELPERS)
static void hal_dphy_rx_dump_reg(const char *instance_name, uint32_t offset,
                                 const char *reg_name, uint8_t value)
{
    IM_LOGI("%s[0x%04x] %-24s = 0x%02x", instance_name, (unsigned int)offset,
            reg_name, (unsigned int)value);
}
#endif

static bool hal_dphy_rx_is_instance(const dphy_rx_regs_t *phyx)
{
    return ll_dphy_rx_is_instance(phyx);
}

static bool hal_dphy_rx_settle_range_is_valid(hal_dphy_rx_settle_range_t settle_range)
{
    switch (settle_range) {
    case HAL_DPHY_RX_SETTLE_RANGE_80_110MHZ:
    case HAL_DPHY_RX_SETTLE_RANGE_110_150MHZ:
    case HAL_DPHY_RX_SETTLE_RANGE_150_300MHZ:
    case HAL_DPHY_RX_SETTLE_RANGE_300_400MHZ:
    case HAL_DPHY_RX_SETTLE_RANGE_400_500MHZ:
    case HAL_DPHY_RX_SETTLE_RANGE_500_600MHZ:
    case HAL_DPHY_RX_SETTLE_RANGE_600_700MHZ:
    case HAL_DPHY_RX_SETTLE_RANGE_700_800MHZ:
    case HAL_DPHY_RX_SETTLE_RANGE_800_1000MHZ:
    case HAL_DPHY_RX_SETTLE_RANGE_1000_1200MHZ:
    case HAL_DPHY_RX_SETTLE_RANGE_1200_1400MHZ:
    case HAL_DPHY_RX_SETTLE_RANGE_1400_1600MHZ:
    case HAL_DPHY_RX_SETTLE_RANGE_1600_1800MHZ:
    case HAL_DPHY_RX_SETTLE_RANGE_1800_2000MHZ:
    case HAL_DPHY_RX_SETTLE_RANGE_2000_2200MHZ:
    case HAL_DPHY_RX_SETTLE_RANGE_2200_2400MHZ:
    case HAL_DPHY_RX_SETTLE_RANGE_2400_2500MHZ:
        return true;
    default:
        return false;
    }
}

static bool hal_dphy_rx_ttl_voltage_is_valid(uint8_t voltage)
{
    switch (voltage) {
    case DPHY_RX_TTL_VOL_3V3:
    case DPHY_RX_TTL_VOL_1V8:
        return true;
    default:
        return false;
    }
}

static uint8_t hal_dphy_rx_settle_range_to_ll(hal_dphy_rx_settle_range_t settle_range)
{
    switch (settle_range) {
    case HAL_DPHY_RX_SETTLE_RANGE_80_110MHZ:
        return DPHY_RX_SETTLE_80_110MHZ;
    case HAL_DPHY_RX_SETTLE_RANGE_110_150MHZ:
        return DPHY_RX_SETTLE_110_150MHZ;
    case HAL_DPHY_RX_SETTLE_RANGE_150_300MHZ:
        return DPHY_RX_SETTLE_150_300MHZ;
    case HAL_DPHY_RX_SETTLE_RANGE_300_400MHZ:
        return DPHY_RX_SETTLE_300_400MHZ;
    case HAL_DPHY_RX_SETTLE_RANGE_400_500MHZ:
        return DPHY_RX_SETTLE_400_500MHZ;
    case HAL_DPHY_RX_SETTLE_RANGE_500_600MHZ:
        return DPHY_RX_SETTLE_500_600MHZ;
    case HAL_DPHY_RX_SETTLE_RANGE_600_700MHZ:
        return DPHY_RX_SETTLE_600_700MHZ;
    case HAL_DPHY_RX_SETTLE_RANGE_700_800MHZ:
        return DPHY_RX_SETTLE_700_800MHZ;
    case HAL_DPHY_RX_SETTLE_RANGE_800_1000MHZ:
        return DPHY_RX_SETTLE_800_1000MHZ;
    case HAL_DPHY_RX_SETTLE_RANGE_1000_1200MHZ:
        return DPHY_RX_SETTLE_1000_1200MHZ;
    case HAL_DPHY_RX_SETTLE_RANGE_1200_1400MHZ:
        return DPHY_RX_SETTLE_1200_1400MHZ;
    case HAL_DPHY_RX_SETTLE_RANGE_1400_1600MHZ:
        return DPHY_RX_SETTLE_1400_1600MHZ;
    case HAL_DPHY_RX_SETTLE_RANGE_1600_1800MHZ:
        return DPHY_RX_SETTLE_1600_1800MHZ;
    case HAL_DPHY_RX_SETTLE_RANGE_1800_2000MHZ:
        return DPHY_RX_SETTLE_1800_2000MHZ;
    case HAL_DPHY_RX_SETTLE_RANGE_2000_2200MHZ:
        return DPHY_RX_SETTLE_2000_2200MHZ;
    case HAL_DPHY_RX_SETTLE_RANGE_2200_2400MHZ:
        return DPHY_RX_SETTLE_2200_2400MHZ;
    case HAL_DPHY_RX_SETTLE_RANGE_2400_2500MHZ:
        return DPHY_RX_SETTLE_2400_2500MHZ;
    default:
        IM_UNREACHABLE();
        return HAL_DPHY_RX_INVALID_SETTLE_TIME;
    }
}

static void hal_dphy_rx_ttl_voltage_apply(dphy_rx_regs_t *phyx, uint8_t voltage)
{
    switch (voltage) {
    case DPHY_RX_TTL_VOL_3V3:
        ll_dphy_rx_ttl_voltage_3v3_set(phyx);
        break;
    case DPHY_RX_TTL_VOL_1V8:
        ll_dphy_rx_ttl_voltage_1v8_set(phyx);
        break;
    default:
        IM_UNREACHABLE();
        break;
    }
}

static bool hal_dphy_rx_ttl_config_is_valid(const hal_dphy_rx_ttl_config_t *config)
{
    return (config != NULL) && hal_dphy_rx_ttl_voltage_is_valid(config->voltage);
}

error_code_t hal_dphy_rx_mipi_struct_init(hal_dphy_rx_mipi_config_t *config_out)
{
    static const hal_dphy_rx_mipi_config_t default_config = HAL_DPHY_RX_DEFAULT_MIPI_CONFIG_INIT;

    IM_HAL_PARAM_CHECK(config_out != NULL);

    *config_out = default_config;
    return IM_OK;
}

error_code_t hal_dphy_rx_ttl_struct_init(hal_dphy_rx_ttl_config_t *config_out)
{
    static const hal_dphy_rx_ttl_config_t default_config = HAL_DPHY_RX_DEFAULT_TTL_CONFIG_INIT;

    IM_HAL_PARAM_CHECK(config_out != NULL);

    *config_out = default_config;
    return IM_OK;
}

error_code_t hal_dphy_rx_settle_range_from_lane_rate_hz(uint32_t lane_rate_hz,
    hal_dphy_rx_settle_range_t *settle_range_out)
{
    hal_dphy_rx_settle_range_t settle_range;

    IM_HAL_PARAM_CHECK(settle_range_out != NULL);

    if (lane_rate_hz < 80000000UL) {
        return IM_ERR_UNSUPPORTED;
    } else if (lane_rate_hz < 110000000UL) {
        settle_range = HAL_DPHY_RX_SETTLE_RANGE_80_110MHZ;
    } else if (lane_rate_hz < 150000000UL) {
        settle_range = HAL_DPHY_RX_SETTLE_RANGE_110_150MHZ;
    } else if (lane_rate_hz < 300000000UL) {
        settle_range = HAL_DPHY_RX_SETTLE_RANGE_150_300MHZ;
    } else if (lane_rate_hz < 400000000UL) {
        settle_range = HAL_DPHY_RX_SETTLE_RANGE_300_400MHZ;
    } else if (lane_rate_hz < 500000000UL) {
        settle_range = HAL_DPHY_RX_SETTLE_RANGE_400_500MHZ;
    } else if (lane_rate_hz < 600000000UL) {
        settle_range = HAL_DPHY_RX_SETTLE_RANGE_500_600MHZ;
    } else if (lane_rate_hz < 700000000UL) {
        settle_range = HAL_DPHY_RX_SETTLE_RANGE_600_700MHZ;
    } else if (lane_rate_hz < 800000000UL) {
        settle_range = HAL_DPHY_RX_SETTLE_RANGE_700_800MHZ;
    } else if (lane_rate_hz < 1000000000UL) {
        settle_range = HAL_DPHY_RX_SETTLE_RANGE_800_1000MHZ;
    } else if (lane_rate_hz < 1200000000UL) {
        settle_range = HAL_DPHY_RX_SETTLE_RANGE_1000_1200MHZ;
    } else if (lane_rate_hz < 1400000000UL) {
        settle_range = HAL_DPHY_RX_SETTLE_RANGE_1200_1400MHZ;
    } else if (lane_rate_hz < 1600000000UL) {
        settle_range = HAL_DPHY_RX_SETTLE_RANGE_1400_1600MHZ;
    } else if (lane_rate_hz < 1800000000UL) {
        settle_range = HAL_DPHY_RX_SETTLE_RANGE_1600_1800MHZ;
    } else if (lane_rate_hz < 2000000000UL) {
        settle_range = HAL_DPHY_RX_SETTLE_RANGE_1800_2000MHZ;
    } else if (lane_rate_hz < 2200000000UL) {
        settle_range = HAL_DPHY_RX_SETTLE_RANGE_2000_2200MHZ;
    } else if (lane_rate_hz < 2400000000UL) {
        settle_range = HAL_DPHY_RX_SETTLE_RANGE_2200_2400MHZ;
    } else if (lane_rate_hz <= 2500000000UL) {
        settle_range = HAL_DPHY_RX_SETTLE_RANGE_2400_2500MHZ;
    } else {
        return IM_ERR_UNSUPPORTED;
    }

    *settle_range_out = settle_range;
    return IM_OK;
}

error_code_t hal_dphy_rx_configure_mipi(dphy_rx_regs_t *phyx,
                                        const hal_dphy_rx_mipi_config_t *config)
{
    hal_dphy_rx_settle_range_t settle_range;
    uint8_t settle_time;
    error_code_t ret;

    IM_HAL_PARAM_CHECK(hal_dphy_rx_is_instance(phyx));
    IM_HAL_PARAM_CHECK(config != NULL);

    if (config->use_explicit_settle_range) {
        IM_HAL_PARAM_CHECK(hal_dphy_rx_settle_range_is_valid(config->settle_range));
        settle_range = config->settle_range;
    } else {
        ret = hal_dphy_rx_settle_range_from_lane_rate_hz(config->lane_rate_hz, &settle_range);
        if (ret != IM_OK) {
            return ret;
        }
    }

    settle_time = hal_dphy_rx_settle_range_to_ll(settle_range);

    ll_dphy_rx_enable_lanes(phyx);
    ll_dphy_rx_clock_lane_settle_time_set(phyx, settle_time);
    ll_dphy_rx_data0_lane_settle_time_set(phyx, settle_time);
    ll_dphy_rx_mipi_mode_select(phyx);

    if (config->continuous_clock) {
        ll_dphy_rx_clock_continuous_mode_enable(phyx);
    } else {
        ll_dphy_rx_clock_continuous_mode_disable(phyx);
    }

    if (config->enable_calibration) {
        ll_dphy_rx_clock_lane_calibration_enable(phyx);
        ll_dphy_rx_data0_lane_calibration_enable(phyx);
    } else {
        ll_dphy_rx_clock_lane_calibration_disable(phyx);
        ll_dphy_rx_data0_lane_calibration_disable(phyx);
    }

    if (config->enable_data0_msb) {
        ll_dphy_rx_data0_msb_enable(phyx);
    } else {
        ll_dphy_rx_data0_msb_disable(phyx);
    }

    return IM_OK;
}

error_code_t hal_dphy_rx_configure_ttl(dphy_rx_regs_t *phyx, const hal_dphy_rx_ttl_config_t *config)
{
    IM_HAL_PARAM_CHECK(hal_dphy_rx_is_instance(phyx));
    IM_HAL_PARAM_CHECK(hal_dphy_rx_ttl_config_is_valid(config));

    ll_dphy_rx_enable_lanes(phyx);
    ll_dphy_rx_digital_config_set(phyx, DPHY_RX_DIGITAL_CONFIG_TTL_VALUE);
    ll_dphy_rx_ttl_mode_select(phyx);
    hal_dphy_rx_ttl_voltage_apply(phyx, config->voltage);
    return IM_OK;
}

error_code_t hal_dphy_rx_shutdown(dphy_rx_regs_t *phyx)
{
    IM_HAL_PARAM_CHECK(hal_dphy_rx_is_instance(phyx));

    ll_dphy_rx_lanes_disable(phyx);
    ll_dphy_rx_reset_assert(phyx);

    return IM_OK;
}

error_code_t hal_dphy_rx_get_status(const dphy_rx_regs_t *phyx, hal_dphy_rx_state_t *state_out)
{
    IM_HAL_PARAM_CHECK(hal_dphy_rx_is_instance(phyx));
    IM_HAL_PARAM_CHECK(state_out != NULL);

    state_out->enable = ll_dphy_rx_enable_get(phyx);
    state_out->digital_config = ll_dphy_rx_digital_config_get(phyx);
    state_out->mode = ll_dphy_rx_mode_get(phyx);
    state_out->clock_settle_time = ll_dphy_rx_clock_lane_settle_time_get(phyx);
    state_out->data0_settle_time = ll_dphy_rx_data0_lane_settle_time_get(phyx);
    state_out->ttl_voltage = ll_dphy_rx_ttl_voltage_get(phyx);
    state_out->clock_lane_enabled = ll_dphy_rx_clock_lane_is_enabled(phyx);
    state_out->data0_lane_enabled = ll_dphy_rx_data0_lane_is_enabled(phyx);
    state_out->mipi_mode_selected = ll_dphy_rx_mipi_mode_is_selected(phyx);
    state_out->ttl_mode_selected = ll_dphy_rx_ttl_mode_is_selected(phyx);

    return IM_OK;
}

error_code_t hal_dphy_rx_regs_dump(const dphy_rx_regs_t *phyx)
{
#if (CONFIG_SDK_ENABLE_DEBUG_HELPERS) && (CONFIG_CSI_ENABLE_DEBUG_HELPERS)
    const char *name;

    IM_HAL_PARAM_CHECK(hal_dphy_rx_is_instance(phyx));

    name = (phyx == DPHY_RX0) ? "DPHY_RX0" : "DPHY_RX";
    IM_LOGI("%s register dump begin", name);
    IM_LOGI("%s addr:  0x%08x", name, (unsigned int)(uintptr_t)phyx);

    hal_dphy_rx_dump_reg(name, 0x000U, "PHY_ENABLE", phyx->phy_enable);
    hal_dphy_rx_dump_reg(name, 0x034U, "PHY_SAMPLE_CONFIG0", phyx->phy_sample_config0);
    hal_dphy_rx_dump_reg(name, 0x038U, "PHY_SAMPLE_CONFIG1", phyx->phy_sample_config1);
    hal_dphy_rx_dump_reg(name, 0x03CU, "PHY_SAMPLE_CONFIG2", phyx->phy_sample_config2);
    hal_dphy_rx_dump_reg(name, 0x048U, "PHY_REVERSE_CK", phyx->phy_reverse_ck);
    hal_dphy_rx_dump_reg(name, 0x080U, "PHY_DIGITAL_CONFIG", phyx->phy_digital_config);
    hal_dphy_rx_dump_reg(name, 0x128U, "PHY_CK0_LANE_CONFIG", phyx->phy_ck0_lane_config);
    hal_dphy_rx_dump_reg(name, 0x160U, "PHY_CK0_SETTLE_TIME", phyx->phy_ck0_settle_time);
    hal_dphy_rx_dump_reg(name, 0x168U, "PHY_CK0_CALIBRATION_EN", phyx->phy_ck0_calibration_en);
    hal_dphy_rx_dump_reg(name, 0x1B8U, "PHY_DL0_MSB_EN", phyx->phy_dl0_msb_en);
    hal_dphy_rx_dump_reg(name, 0x1E0U, "PHY_DL0_SETTLE_TIME", phyx->phy_dl0_settle_time);
    hal_dphy_rx_dump_reg(name, 0x1E8U, "PHY_DL0_CALIBRATION_EN", phyx->phy_dl0_calibration_en);
    hal_dphy_rx_dump_reg(name, 0x2CCU, "PHY_MODE_CFG", phyx->phy_mode_cfg);
    hal_dphy_rx_dump_reg(name, 0x2E0U, "PHY_TTL_VOL", phyx->phy_ttl_vol);

    IM_LOGI("%s register dump end", name);
    return IM_OK;
#else
    (void)phyx;
    return IM_ERR_UNSUPPORTED;
#endif
}
