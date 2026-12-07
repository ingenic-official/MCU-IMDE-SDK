/**
 * @file hal_dphy_rx.h
 * @brief HAL APIs for the G32S10 MIPI D-PHY RX block.
 */
#ifndef HAL_DPHY_RX_H
#define HAL_DPHY_RX_H

#include "im_debug.h"
#include "im_error.h"
#include "im_types.h"
#include "ll_dphy_rx.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Default switch for optional D-PHY RX debug helper APIs. */
#ifndef CONFIG_CSI_ENABLE_DEBUG_HELPERS
#define CONFIG_CSI_ENABLE_DEBUG_HELPERS (0U)
#endif

/**
 * @brief Number of G32S10 D-PHY RX instances exposed by this HAL.
 * @note Update this count, ll_dphy_rx_is_instance(), and the HAL runtime state
 *       together when a chip variant changes the D-PHY RX count.
 */
#define HAL_DPHY_RX_INSTANCE_COUNT 1U

/** @brief Default MIPI D-PHY RX lane rate in Hz. */
#define HAL_DPHY_RX_DEFAULT_LANE_RATE_HZ 742500000UL

/**
 * @brief Supported MIPI D-PHY THS-SETTLE lane-rate ranges.
 */
typedef enum {
    HAL_DPHY_RX_SETTLE_RANGE_80_110MHZ = 0U,
    HAL_DPHY_RX_SETTLE_RANGE_110_150MHZ,
    HAL_DPHY_RX_SETTLE_RANGE_150_300MHZ,
    HAL_DPHY_RX_SETTLE_RANGE_300_400MHZ,
    HAL_DPHY_RX_SETTLE_RANGE_400_500MHZ,
    HAL_DPHY_RX_SETTLE_RANGE_500_600MHZ,
    HAL_DPHY_RX_SETTLE_RANGE_600_700MHZ,
    HAL_DPHY_RX_SETTLE_RANGE_700_800MHZ,
    HAL_DPHY_RX_SETTLE_RANGE_800_1000MHZ,
    HAL_DPHY_RX_SETTLE_RANGE_1000_1200MHZ,
    HAL_DPHY_RX_SETTLE_RANGE_1200_1400MHZ,
    HAL_DPHY_RX_SETTLE_RANGE_1400_1600MHZ,
    HAL_DPHY_RX_SETTLE_RANGE_1600_1800MHZ,
    HAL_DPHY_RX_SETTLE_RANGE_1800_2000MHZ,
    HAL_DPHY_RX_SETTLE_RANGE_2000_2200MHZ,
    HAL_DPHY_RX_SETTLE_RANGE_2200_2400MHZ,
    HAL_DPHY_RX_SETTLE_RANGE_2400_2500MHZ,
} hal_dphy_rx_settle_range_t;

/**
 * @brief MIPI D-PHY RX configuration.
 */
typedef struct {
    /** MIPI lane rate in Hz. */
    uint32_t lane_rate_hz;
    /** Explicit THS-SETTLE range. */
    hal_dphy_rx_settle_range_t settle_range;
    /** true to use settle_range instead of deriving it from lane_rate_hz. */
    bool use_explicit_settle_range;
    /** true to enable clock-lane continuous mode. */
    bool continuous_clock;
    /** true to enable clock-lane and data lane 0 calibration. */
    bool enable_calibration;
    /** true to enable data lane 0 MSB output. */
    bool enable_data0_msb;
} hal_dphy_rx_mipi_config_t;

/**
 * @brief SDK default MIPI D-PHY RX configuration initializer.
 * @note Users can edit this initializer to change the default values returned
 *       by hal_dphy_rx_mipi_struct_init().
 */
#define HAL_DPHY_RX_DEFAULT_MIPI_CONFIG_INIT                                         \
    {                                                                              \
        .lane_rate_hz = HAL_DPHY_RX_DEFAULT_LANE_RATE_HZ, /* Default lane rate. */   \
        .settle_range = HAL_DPHY_RX_SETTLE_RANGE_700_800MHZ, /* Safe default. */     \
        .use_explicit_settle_range = false, /* Derive settle range from rate. */   \
        .continuous_clock = true, /* Keep the clock lane continuous by default. */ \
        .enable_calibration = false, /* Leave calibration disabled by default. */  \
        .enable_data0_msb = false, /* Leave data0 MSB mode disabled. */            \
    }

/**
 * @brief TTL D-PHY RX configuration.
 */
typedef struct {
    /** TTL voltage field value. Use DPHY_RX_TTL_VOL_1V8 or DPHY_RX_TTL_VOL_3V3. */
    uint8_t voltage;
} hal_dphy_rx_ttl_config_t;

/**
 * @brief SDK default TTL D-PHY RX configuration initializer.
 * @note Users can edit this initializer to change the default values returned
 *       by hal_dphy_rx_ttl_struct_init().
 */
#define HAL_DPHY_RX_DEFAULT_TTL_CONFIG_INIT                                          \
    {                                                                              \
        .voltage = DPHY_RX_TTL_VOL_1V8, /* Default TTL voltage. */                   \
    }

/**
 * @brief D-PHY RX runtime state snapshot.
 */
typedef struct {
    uint8_t enable;
    uint8_t digital_config;
    uint8_t mode;
    uint8_t clock_settle_time;
    uint8_t data0_settle_time;
    uint8_t ttl_voltage;
    bool clock_lane_enabled;
    bool data0_lane_enabled;
    bool mipi_mode_selected;
    bool ttl_mode_selected;
} hal_dphy_rx_state_t;

/**
 * @brief Fill a MIPI D-PHY RX config with default values.
 * @param config_out MIPI D-PHY RX configuration payload to fill.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_dphy_rx_mipi_struct_init(hal_dphy_rx_mipi_config_t *config_out);

/**
 * @brief Fill a TTL D-PHY RX config with default values.
 * @param config_out TTL D-PHY RX configuration payload to fill.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_dphy_rx_ttl_struct_init(hal_dphy_rx_ttl_config_t *config_out);

/**
 * @brief Convert a MIPI lane rate to a supported settle range.
 * @param lane_rate_hz MIPI lane rate in Hz.
 * @param settle_range_out Output settle range.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_dphy_rx_settle_range_from_lane_rate_hz(uint32_t lane_rate_hz,
    hal_dphy_rx_settle_range_t *settle_range_out);

/**
 * @brief Configure D-PHY RX for MIPI CSI-2 input.
 * @param phyx D-PHY RX register base.
 * @param config MIPI D-PHY RX configuration payload.
 * @return IM_OK on success, otherwise an error code.
 * @note This API programs lane enable, settle time, mode, clock, calibration,
 *       and data lane 0 MSB fields.
 */
error_code_t hal_dphy_rx_configure_mipi(dphy_rx_regs_t *phyx,
                                        const hal_dphy_rx_mipi_config_t *config);

/**
 * @brief Configure D-PHY RX for TTL input.
 * @param phyx D-PHY RX register base.
 * @param config TTL D-PHY RX configuration payload.
 * @return IM_OK on success, otherwise an error code.
 * @note This API programs lane enable, digital config, mode, and TTL voltage fields.
 */
error_code_t hal_dphy_rx_configure_ttl(dphy_rx_regs_t *phyx,
                                       const hal_dphy_rx_ttl_config_t *config);

/**
 * @brief Disable D-PHY RX lanes and assert reset.
 * @param phyx D-PHY RX register base.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_dphy_rx_shutdown(dphy_rx_regs_t *phyx);

/**
 * @brief Read D-PHY RX runtime state.
 * @param phyx D-PHY RX register base.
 * @param state_out Output runtime state snapshot.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_dphy_rx_get_status(const dphy_rx_regs_t *phyx,
                                    hal_dphy_rx_state_t *state_out);

/**
 * @brief Dump D-PHY RX registers with INFO log level.
 * @param phyx D-PHY RX register base.
 * @return IM_OK on success, otherwise an error code.
 * @note This API returns IM_ERR_UNSUPPORTED unless CONFIG_SDK_ENABLE_DEBUG_HELPERS
 *       and CONFIG_CSI_ENABLE_DEBUG_HELPERS are both enabled.
 */
error_code_t hal_dphy_rx_regs_dump(const dphy_rx_regs_t *phyx);

#ifdef __cplusplus
}
#endif

#endif /* HAL_DPHY_RX_H */
