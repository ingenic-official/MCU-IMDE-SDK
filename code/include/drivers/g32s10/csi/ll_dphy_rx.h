/**
 * @file ll_dphy_rx.h
 * @brief Inline low-level helpers for the G32S10 MIPI D-PHY RX block.
 * @note D-PHY LL APIs control lane enable, settle time, mode selection, and
 *       TTL voltage fields only.
 * @note LL APIs do not validate parameters. The caller must pass a valid
 *       dphy_rx_regs_t instance and register-encoded values within documented
 *       field ranges. Sequencing, clock enable, reset ordering, and logging
 *       belong to HAL or higher layers.
 */
#ifndef LL_DPHY_RX_H
#define LL_DPHY_RX_H

#include "dphy_rx_regs.h"
#include "im_mmio.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Check whether a pointer refers to a supported D-PHY RX instance.
 * @param phyx D-PHY RX register block pointer.
 * @return true when @p phyx is a known D-PHY RX instance, otherwise false.
 */
static inline bool ll_dphy_rx_is_instance(const dphy_rx_regs_t *phyx)
{
    return phyx == DPHY_RX0;
}

/**
 * @brief Set PHY_ENABLE.
 * @param phyx D-PHY RX register block pointer.
 * @param value Raw PHY_ENABLE value.
 */
static inline void ll_dphy_rx_enable_set(dphy_rx_regs_t *phyx, uint32_t value)
{
    im_mmio_write_32((uintptr_t)&phyx->phy_enable, value);
}

/**
 * @brief Get PHY_ENABLE.
 * @param phyx D-PHY RX register block pointer.
 * @return Raw PHY_ENABLE value.
 */
static inline uint32_t ll_dphy_rx_enable_get(const dphy_rx_regs_t *phyx)
{
    return im_mmio_read_32((uintptr_t)&phyx->phy_enable);
}

/**
 * @brief Apply the spec-defined D-PHY enable value.
 * @param phyx D-PHY RX register block pointer.
 * @note Both MIPI and TTL initialization flows specify writing 0x7D to PHY_ENABLE.
 */
static inline void ll_dphy_rx_enable_lanes(dphy_rx_regs_t *phyx)
{
    im_mmio_write_32((uintptr_t)&phyx->phy_enable, DPHY_RX_ENABLE_DPHY_VALUE);
}

/**
 * @brief Enable the D-PHY clock lane.
 * @param phyx D-PHY RX register block pointer.
 */
static inline void ll_dphy_rx_clock_lane_enable(dphy_rx_regs_t *phyx)
{
    im_mmio_set_bits_32((uintptr_t)&phyx->phy_enable, DPHY_RX_ENABLE_CLOCK_LANE_MASK);
}

/**
 * @brief Disable the D-PHY clock lane.
 * @param phyx D-PHY RX register block pointer.
 */
static inline void ll_dphy_rx_clock_lane_disable(dphy_rx_regs_t *phyx)
{
    im_mmio_clear_bits_32((uintptr_t)&phyx->phy_enable, DPHY_RX_ENABLE_CLOCK_LANE_MASK);
}

/**
 * @brief Check whether the D-PHY clock lane is enabled.
 * @param phyx D-PHY RX register block pointer.
 * @return true when PHY_ENABLE.CLE is 1.
 */
static inline bool ll_dphy_rx_clock_lane_is_enabled(const dphy_rx_regs_t *phyx)
{
    return (ll_dphy_rx_enable_get(phyx) & DPHY_RX_ENABLE_CLOCK_LANE_MASK) != 0U;
}

/**
 * @brief Enable D-PHY data lane 0.
 * @param phyx D-PHY RX register block pointer.
 */
static inline void ll_dphy_rx_data0_lane_enable(dphy_rx_regs_t *phyx)
{
    im_mmio_set_bits_32((uintptr_t)&phyx->phy_enable, DPHY_RX_ENABLE_DATA0_LANE_MASK);
}

/**
 * @brief Disable D-PHY data lane 0.
 * @param phyx D-PHY RX register block pointer.
 */
static inline void ll_dphy_rx_data0_lane_disable(dphy_rx_regs_t *phyx)
{
    im_mmio_clear_bits_32((uintptr_t)&phyx->phy_enable, DPHY_RX_ENABLE_DATA0_LANE_MASK);
}

/**
 * @brief Check whether D-PHY data lane 0 is enabled.
 * @param phyx D-PHY RX register block pointer.
 * @return true when PHY_ENABLE.DLE_0 is 1.
 */
static inline bool ll_dphy_rx_data0_lane_is_enabled(const dphy_rx_regs_t *phyx)
{
    return (ll_dphy_rx_enable_get(phyx) & DPHY_RX_ENABLE_DATA0_LANE_MASK) != 0U;
}

/**
 * @brief Disable the clock lane and data lane 0.
 * @param phyx D-PHY RX register block pointer.
 */
static inline void ll_dphy_rx_lanes_disable(dphy_rx_regs_t *phyx)
{
    im_mmio_clear_bits_32((uintptr_t)&phyx->phy_enable,
                          DPHY_RX_ENABLE_CLOCK_LANE_MASK |
                          DPHY_RX_ENABLE_DATA0_LANE_MASK);
}

/**
 * @brief Set digital clock sample phase.
 * @param phyx D-PHY RX register block pointer.
 * @param phase DCP value, 0 through 7.
 */
static inline void ll_dphy_rx_digital_clock_phase_set(dphy_rx_regs_t *phyx, uint8_t phase)
{
    im_mmio_field_write_32((uintptr_t)&phyx->phy_sample_config0,
                           DPHY_RX_SAMPLE_CONFIG0_DCP_MASK,
                           DPHY_RX_SAMPLE_CONFIG0_DCP_SHIFT,
                           phase);
}

/**
 * @brief Get digital clock sample phase.
 * @param phyx D-PHY RX register block pointer.
 * @return DCP value, 0 through 7.
 */
static inline uint32_t ll_dphy_rx_digital_clock_phase_get(const dphy_rx_regs_t *phyx)
{
    return im_mmio_field_read_32((uintptr_t)&phyx->phy_sample_config0,
                                 DPHY_RX_SAMPLE_CONFIG0_DCP_MASK,
                                 DPHY_RX_SAMPLE_CONFIG0_DCP_SHIFT);
}

/**
 * @brief Set clock lane sample phase.
 * @param phyx D-PHY RX register block pointer.
 * @param phase CLP value, 0 through 7.
 */
static inline void ll_dphy_rx_clock_lane_phase_set(dphy_rx_regs_t *phyx, uint8_t phase)
{
    im_mmio_field_write_32((uintptr_t)&phyx->phy_sample_config1,
                           DPHY_RX_SAMPLE_CONFIG1_CLP_MASK,
                           DPHY_RX_SAMPLE_CONFIG1_CLP_SHIFT,
                           phase);
}

/**
 * @brief Get clock lane sample phase.
 * @param phyx D-PHY RX register block pointer.
 * @return CLP value, 0 through 7.
 */
static inline uint32_t ll_dphy_rx_clock_lane_phase_get(const dphy_rx_regs_t *phyx)
{
    return im_mmio_field_read_32((uintptr_t)&phyx->phy_sample_config1,
                                 DPHY_RX_SAMPLE_CONFIG1_CLP_MASK,
                                 DPHY_RX_SAMPLE_CONFIG1_CLP_SHIFT);
}

/**
 * @brief Set data lane 0 sample phase.
 * @param phyx D-PHY RX register block pointer.
 * @param phase DLP_0 value, 0 through 7.
 */
static inline void ll_dphy_rx_data0_lane_phase_set(dphy_rx_regs_t *phyx, uint8_t phase)
{
    im_mmio_field_write_32((uintptr_t)&phyx->phy_sample_config2,
                           DPHY_RX_SAMPLE_CONFIG2_DLP0_MASK,
                           DPHY_RX_SAMPLE_CONFIG2_DLP0_SHIFT,
                           phase);
}

/**
 * @brief Get data lane 0 sample phase.
 * @param phyx D-PHY RX register block pointer.
 * @return DLP_0 value, 0 through 7.
 */
static inline uint32_t ll_dphy_rx_data0_lane_phase_get(const dphy_rx_regs_t *phyx)
{
    return im_mmio_field_read_32((uintptr_t)&phyx->phy_sample_config2,
                                 DPHY_RX_SAMPLE_CONFIG2_DLP0_MASK,
                                 DPHY_RX_SAMPLE_CONFIG2_DLP0_SHIFT);
}

/**
 * @brief Reverse the digital sample clock.
 * @param phyx D-PHY RX register block pointer.
 */
static inline void ll_dphy_rx_reverse_clock_enable(dphy_rx_regs_t *phyx)
{
    im_mmio_set_bits_32((uintptr_t)&phyx->phy_reverse_ck, DPHY_RX_REVERSE_CK_RVDC_MASK);
}

/**
 * @brief Use normal digital sample clock polarity.
 * @param phyx D-PHY RX register block pointer.
 */
static inline void ll_dphy_rx_reverse_clock_disable(dphy_rx_regs_t *phyx)
{
    im_mmio_clear_bits_32((uintptr_t)&phyx->phy_reverse_ck, DPHY_RX_REVERSE_CK_RVDC_MASK);
}

/**
 * @brief Check whether the digital sample clock is reversed.
 * @param phyx D-PHY RX register block pointer.
 * @return true when PHY_REVERSE_CK.RVDC is 1.
 */
static inline bool ll_dphy_rx_reverse_clock_is_enabled(const dphy_rx_regs_t *phyx)
{
    return (im_mmio_read_32((uintptr_t)&phyx->phy_reverse_ck) &
            DPHY_RX_REVERSE_CK_RVDC_MASK) != 0U;
}

/**
 * @brief Set PHY_DIGITAL_CONFIG.
 * @param phyx D-PHY RX register block pointer.
 * @param value Raw PHY_DIGITAL_CONFIG value.
 */
static inline void ll_dphy_rx_digital_config_set(dphy_rx_regs_t *phyx, uint32_t value)
{
    im_mmio_write_32((uintptr_t)&phyx->phy_digital_config, value);
}

/**
 * @brief Get PHY_DIGITAL_CONFIG.
 * @param phyx D-PHY RX register block pointer.
 * @return Raw PHY_DIGITAL_CONFIG value.
 */
static inline uint32_t ll_dphy_rx_digital_config_get(const dphy_rx_regs_t *phyx)
{
    return im_mmio_read_32((uintptr_t)&phyx->phy_digital_config);
}

/**
 * @brief Enable TTL register configuration path.
 * @param phyx D-PHY RX register block pointer.
 */
static inline void ll_dphy_rx_ttl_register_enable(dphy_rx_regs_t *phyx)
{
    im_mmio_set_bits_32((uintptr_t)&phyx->phy_digital_config,
                        DPHY_RX_DIGITAL_CONFIG_TTL_REG_EN_MASK);
}

/**
 * @brief Disable TTL register configuration path.
 * @param phyx D-PHY RX register block pointer.
 */
static inline void ll_dphy_rx_ttl_register_disable(dphy_rx_regs_t *phyx)
{
    im_mmio_clear_bits_32((uintptr_t)&phyx->phy_digital_config,
                          DPHY_RX_DIGITAL_CONFIG_TTL_REG_EN_MASK);
}

/**
 * @brief Assert D-PHY digital reset.
 * @param phyx D-PHY RX register block pointer.
 * @note Clear RST_N to 0. This reset is active low.
 */
static inline void ll_dphy_rx_reset_assert(dphy_rx_regs_t *phyx)
{
    im_mmio_clear_bits_32((uintptr_t)&phyx->phy_digital_config,
                          DPHY_RX_DIGITAL_CONFIG_RST_N_MASK);
}

/**
 * @brief Deassert D-PHY digital reset.
 * @param phyx D-PHY RX register block pointer.
 * @note Set RST_N to 1. This reset is active low.
 */
static inline void ll_dphy_rx_reset_deassert(dphy_rx_regs_t *phyx)
{
    im_mmio_set_bits_32((uintptr_t)&phyx->phy_digital_config,
                        DPHY_RX_DIGITAL_CONFIG_RST_N_MASK);
}

/**
 * @brief Check whether D-PHY digital reset is deasserted.
 * @param phyx D-PHY RX register block pointer.
 * @return true when PHY_DIGITAL_CONFIG.RST_N is 1.
 */
static inline bool ll_dphy_rx_reset_is_deasserted(const dphy_rx_regs_t *phyx)
{
    return (ll_dphy_rx_digital_config_get(phyx) & DPHY_RX_DIGITAL_CONFIG_RST_N_MASK) != 0U;
}

/**
 * @brief Set clock lane 0 continuous-clock mode field.
 * @param phyx D-PHY RX register block pointer.
 * @param mode CK0CM raw value.
 */
static inline void ll_dphy_rx_clock_continuous_mode_set(dphy_rx_regs_t *phyx, uint8_t mode)
{
    im_mmio_field_write_32((uintptr_t)&phyx->phy_ck0_lane_config,
                           DPHY_RX_CK0_LANE_CONFIG_CK0CM_MASK,
                           DPHY_RX_CK0_LANE_CONFIG_CK0CM_SHIFT,
                           mode);
}

/**
 * @brief Get clock lane 0 continuous-clock mode field.
 * @param phyx D-PHY RX register block pointer.
 * @return CK0CM raw value.
 */
static inline uint32_t ll_dphy_rx_clock_continuous_mode_get(const dphy_rx_regs_t *phyx)
{
    return im_mmio_field_read_32((uintptr_t)&phyx->phy_ck0_lane_config,
                                 DPHY_RX_CK0_LANE_CONFIG_CK0CM_MASK,
                                 DPHY_RX_CK0_LANE_CONFIG_CK0CM_SHIFT);
}

/**
 * @brief Enable clock lane 0 continuous-clock mode.
 * @param phyx D-PHY RX register block pointer.
 */
static inline void ll_dphy_rx_clock_continuous_mode_enable(dphy_rx_regs_t *phyx)
{
    ll_dphy_rx_clock_continuous_mode_set(phyx, DPHY_RX_CK0_CONTINUOUS_MODE_ENABLE);
}

/**
 * @brief Disable clock lane 0 continuous-clock mode.
 * @param phyx D-PHY RX register block pointer.
 */
static inline void ll_dphy_rx_clock_continuous_mode_disable(dphy_rx_regs_t *phyx)
{
    ll_dphy_rx_clock_continuous_mode_set(phyx, DPHY_RX_CK0_CONTINUOUS_MODE_DISABLE);
}

/**
 * @brief Set clock lane 0 settle time.
 * @param phyx D-PHY RX register block pointer.
 * @param settle_time CK0_HSST value from the spec table.
 */
static inline void ll_dphy_rx_clock_lane_settle_time_set(dphy_rx_regs_t *phyx, uint8_t settle_time)
{
    im_mmio_write_32((uintptr_t)&phyx->phy_ck0_settle_time, settle_time);
}

/**
 * @brief Get clock lane 0 settle time.
 * @param phyx D-PHY RX register block pointer.
 * @return CK0_HSST value.
 */
static inline uint32_t ll_dphy_rx_clock_lane_settle_time_get(const dphy_rx_regs_t *phyx)
{
    return im_mmio_read_32((uintptr_t)&phyx->phy_ck0_settle_time);
}

/**
 * @brief Set data lane 0 settle time.
 * @param phyx D-PHY RX register block pointer.
 * @param settle_time DL0_HSST value from the spec table.
 */
static inline void ll_dphy_rx_data0_lane_settle_time_set(dphy_rx_regs_t *phyx, uint8_t settle_time)
{
    im_mmio_write_32((uintptr_t)&phyx->phy_dl0_settle_time, settle_time);
}

/**
 * @brief Get data lane 0 settle time.
 * @param phyx D-PHY RX register block pointer.
 * @return DL0_HSST value.
 */
static inline uint32_t ll_dphy_rx_data0_lane_settle_time_get(const dphy_rx_regs_t *phyx)
{
    return im_mmio_read_32((uintptr_t)&phyx->phy_dl0_settle_time);
}

/**
 * @brief Enable clock lane 0 calibration receive.
 * @param phyx D-PHY RX register block pointer.
 */
static inline void ll_dphy_rx_clock_lane_calibration_enable(dphy_rx_regs_t *phyx)
{
    im_mmio_set_bits_32((uintptr_t)&phyx->phy_ck0_calibration_en,
                        DPHY_RX_CK0_CALIBRATION_EN_MASK);
}

/**
 * @brief Disable clock lane 0 calibration receive.
 * @param phyx D-PHY RX register block pointer.
 */
static inline void ll_dphy_rx_clock_lane_calibration_disable(dphy_rx_regs_t *phyx)
{
    im_mmio_clear_bits_32((uintptr_t)&phyx->phy_ck0_calibration_en,
                          DPHY_RX_CK0_CALIBRATION_EN_MASK);
}

/**
 * @brief Check whether clock lane 0 calibration receive is enabled.
 * @param phyx D-PHY RX register block pointer.
 * @return true when PHY_CK0_CALIBRATION_EN.CK0CE is 1.
 */
static inline bool ll_dphy_rx_clock_lane_calibration_is_enabled(const dphy_rx_regs_t *phyx)
{
    return (im_mmio_read_32((uintptr_t)&phyx->phy_ck0_calibration_en) &
            DPHY_RX_CK0_CALIBRATION_EN_MASK) != 0U;
}

/**
 * @brief Enable data lane 0 MSB pin output.
 * @param phyx D-PHY RX register block pointer.
 */
static inline void ll_dphy_rx_data0_msb_enable(dphy_rx_regs_t *phyx)
{
    im_mmio_set_bits_32((uintptr_t)&phyx->phy_dl0_msb_en, DPHY_RX_DL0_MSB_EN_MASK);
}

/**
 * @brief Disable data lane 0 MSB pin output.
 * @param phyx D-PHY RX register block pointer.
 */
static inline void ll_dphy_rx_data0_msb_disable(dphy_rx_regs_t *phyx)
{
    im_mmio_clear_bits_32((uintptr_t)&phyx->phy_dl0_msb_en, DPHY_RX_DL0_MSB_EN_MASK);
}

/**
 * @brief Check whether data lane 0 MSB pin output is enabled.
 * @param phyx D-PHY RX register block pointer.
 * @return true when PHY_DL0_MSB_EN.MSBE is 1.
 */
static inline bool ll_dphy_rx_data0_msb_is_enabled(const dphy_rx_regs_t *phyx)
{
    return (im_mmio_read_32((uintptr_t)&phyx->phy_dl0_msb_en) &
            DPHY_RX_DL0_MSB_EN_MASK) != 0U;
}

/**
 * @brief Enable data lane 0 calibration receive.
 * @param phyx D-PHY RX register block pointer.
 */
static inline void ll_dphy_rx_data0_lane_calibration_enable(dphy_rx_regs_t *phyx)
{
    im_mmio_set_bits_32((uintptr_t)&phyx->phy_dl0_calibration_en,
                        DPHY_RX_DL0_CALIBRATION_EN_MASK);
}

/**
 * @brief Disable data lane 0 calibration receive.
 * @param phyx D-PHY RX register block pointer.
 */
static inline void ll_dphy_rx_data0_lane_calibration_disable(dphy_rx_regs_t *phyx)
{
    im_mmio_clear_bits_32((uintptr_t)&phyx->phy_dl0_calibration_en,
                          DPHY_RX_DL0_CALIBRATION_EN_MASK);
}

/**
 * @brief Check whether data lane 0 calibration receive is enabled.
 * @param phyx D-PHY RX register block pointer.
 * @return true when PHY_DL0_CALIBRATION_EN.DL0CE is 1.
 */
static inline bool ll_dphy_rx_data0_lane_calibration_is_enabled(const dphy_rx_regs_t *phyx)
{
    return (im_mmio_read_32((uintptr_t)&phyx->phy_dl0_calibration_en) &
            DPHY_RX_DL0_CALIBRATION_EN_MASK) != 0U;
}

/**
 * @brief Set PHY_MODE_CFG.
 * @param phyx D-PHY RX register block pointer.
 * @param value Raw PHY_MODE_CFG value.
 */
static inline void ll_dphy_rx_mode_set(dphy_rx_regs_t *phyx, uint32_t value)
{
    im_mmio_write_32((uintptr_t)&phyx->phy_mode_cfg, value);
}

/**
 * @brief Get PHY_MODE_CFG.
 * @param phyx D-PHY RX register block pointer.
 * @return Raw PHY_MODE_CFG value.
 */
static inline uint32_t ll_dphy_rx_mode_get(const dphy_rx_regs_t *phyx)
{
    return im_mmio_read_32((uintptr_t)&phyx->phy_mode_cfg);
}

/**
 * @brief Select MIPI mode.
 * @param phyx D-PHY RX register block pointer.
 */
static inline void ll_dphy_rx_mipi_mode_select(dphy_rx_regs_t *phyx)
{
    ll_dphy_rx_mode_set(phyx, DPHY_RX_MODE_MIPI_VALUE);
}

/**
 * @brief Select TTL mode.
 * @param phyx D-PHY RX register block pointer.
 */
static inline void ll_dphy_rx_ttl_mode_select(dphy_rx_regs_t *phyx)
{
    ll_dphy_rx_mode_set(phyx, DPHY_RX_MODE_TTL_VALUE);
}

/**
 * @brief Check whether MIPI mode is selected.
 * @param phyx D-PHY RX register block pointer.
 * @return true when PHY_MODE_CFG.MIPI_MODE is 1.
 */
static inline bool ll_dphy_rx_mipi_mode_is_selected(const dphy_rx_regs_t *phyx)
{
    return (ll_dphy_rx_mode_get(phyx) & DPHY_RX_MODE_CFG_MIPI_MODE_MASK) != 0U;
}

/**
 * @brief Check whether TTL mode is selected.
 * @param phyx D-PHY RX register block pointer.
 * @return true when PHY_MODE_CFG.TTL_MODE is 1.
 */
static inline bool ll_dphy_rx_ttl_mode_is_selected(const dphy_rx_regs_t *phyx)
{
    return (ll_dphy_rx_mode_get(phyx) & DPHY_RX_MODE_CFG_TTL_MODE_MASK) != 0U;
}

/**
 * @brief Set TTL input voltage selection.
 * @param phyx D-PHY RX register block pointer.
 * @param voltage TTL voltage field value, for example DPHY_RX_TTL_VOL_3V3.
 */
static inline void ll_dphy_rx_ttl_voltage_set(dphy_rx_regs_t *phyx, uint8_t voltage)
{
    im_mmio_field_write_32((uintptr_t)&phyx->phy_ttl_vol,
                           DPHY_RX_TTL_VOL_MASK,
                           DPHY_RX_TTL_VOL_SHIFT,
                           voltage);
}

/**
 * @brief Get TTL input voltage selection.
 * @param phyx D-PHY RX register block pointer.
 * @return TTL voltage field value.
 */
static inline uint32_t ll_dphy_rx_ttl_voltage_get(const dphy_rx_regs_t *phyx)
{
    return im_mmio_field_read_32((uintptr_t)&phyx->phy_ttl_vol,
                                 DPHY_RX_TTL_VOL_MASK,
                                 DPHY_RX_TTL_VOL_SHIFT);
}

/**
 * @brief Select 3.3 V TTL input.
 * @param phyx D-PHY RX register block pointer.
 */
static inline void ll_dphy_rx_ttl_voltage_3v3_set(dphy_rx_regs_t *phyx)
{
    ll_dphy_rx_ttl_voltage_set(phyx, DPHY_RX_TTL_VOL_3V3);
}

/**
 * @brief Select 1.8 V TTL input.
 * @param phyx D-PHY RX register block pointer.
 */
static inline void ll_dphy_rx_ttl_voltage_1v8_set(dphy_rx_regs_t *phyx)
{
    ll_dphy_rx_ttl_voltage_set(phyx, DPHY_RX_TTL_VOL_1V8);
}

#ifdef __cplusplus
}
#endif

#endif /* LL_DPHY_RX_H */
