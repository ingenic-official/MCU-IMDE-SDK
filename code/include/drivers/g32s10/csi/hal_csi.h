/**
 * @file hal_csi.h
 * @brief HAL APIs for the G32S10 MIPI CSI-2 host.
 */
#ifndef HAL_CSI_H
#define HAL_CSI_H

#include "im_debug.h"
#include "im_error.h"
#include "im_types.h"
#include "ll_csi.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Default switch for optional CSI debug helper APIs. */
#ifndef CONFIG_CSI_ENABLE_DEBUG_HELPERS
#define CONFIG_CSI_ENABLE_DEBUG_HELPERS (0U)
#endif

/**
 * @brief Number of G32S10 CSI host instances exposed by this HAL.
 * @note Update this count, ll_csi_is_instance(), and the HAL runtime state
 *       together when a chip variant changes the CSI count.
 */
#define HAL_CSI_INSTANCE_COUNT 1U

/** @brief Default delay in microseconds for CSI reset sequencing. */
#define HAL_CSI_DEFAULT_RESET_DELAY_US 10000U

/** @brief CSI error mask type. */
typedef uint32_t hal_csi_error_mask_t;

/**
 * @brief CSI error mask values.
 */
typedef enum {
    HAL_CSI_ERROR_NONE = 0U,                    /**< No CSI error source. */
    HAL_CSI_ERROR_PHY_SOT_SYNC = (1U << 0),     /**< PHY SOT sync error. */
    HAL_CSI_ERROR_FRAME_BOUNDARY = (1U << 1),   /**< Frame boundary error. */
    HAL_CSI_ERROR_FRAME_SEQUENCE = (1U << 2),   /**< Frame sequence error. */
    HAL_CSI_ERROR_FRAME_DATA = (1U << 3),       /**< Frame data error. */
    HAL_CSI_ERROR_LINE_BOUNDARY = (1U << 4),    /**< Line boundary error. */
    HAL_CSI_ERROR_LINE_SEQUENCE = (1U << 5),    /**< Line sequence error. */
    HAL_CSI_ERROR_CRC = (1U << 6),              /**< Packet CRC error. */
    HAL_CSI_ERROR_ECC_DOUBLE = (1U << 7),       /**< Uncorrectable ECC error. */
    HAL_CSI_ERROR_PHY_ESC = (1U << 8),          /**< PHY escape-mode error. */
    HAL_CSI_ERROR_PHY_SOT_HS = (1U << 9),       /**< PHY high-speed SOT error. */
    HAL_CSI_ERROR_ECC_CORRECTED = (1U << 10),   /**< Corrected ECC error. */
    HAL_CSI_ERROR_ID = (1U << 11),              /**< Packet ID error. */
    /** All documented CSI error sources. */
    HAL_CSI_ERROR_ALL = (HAL_CSI_ERROR_PHY_SOT_SYNC |
                         HAL_CSI_ERROR_FRAME_BOUNDARY |
                         HAL_CSI_ERROR_FRAME_SEQUENCE |
                         HAL_CSI_ERROR_FRAME_DATA |
                         HAL_CSI_ERROR_LINE_BOUNDARY |
                         HAL_CSI_ERROR_LINE_SEQUENCE |
                         HAL_CSI_ERROR_CRC |
                         HAL_CSI_ERROR_ECC_DOUBLE |
                         HAL_CSI_ERROR_PHY_ESC |
                         HAL_CSI_ERROR_PHY_SOT_HS |
                         HAL_CSI_ERROR_ECC_CORRECTED |
                         HAL_CSI_ERROR_ID),
} hal_csi_error_t;

/**
 * @brief HAL configuration for one CSI host instance.
 */
typedef struct {
    /** Active data lane count. G32S10 supports CSI_DATA_LANE_COUNT. */
    uint32_t lane_count;
    /** true to check the VERSION register during init. */
    bool check_version;
    /** true to unmask all documented CSI error sources during init. */
    bool unmask_errors;
} hal_csi_config_t;

/**
 * @brief SDK default CSI host configuration initializer.
 * @note Users can edit this initializer to change the default values returned
 *       by hal_csi_struct_init().
 */
#define HAL_CSI_DEFAULT_CONFIG_INIT                                                \
    {                                                                              \
        .lane_count = CSI_DATA_LANE_COUNT, /* Active data lanes. */                \
        .check_version = false, /* Skip VERSION check by default. */               \
        .unmask_errors = false, /* Keep documented CSI errors masked. */           \
    }

/**
 * @brief CSI host runtime state.
 */
typedef struct {
    /** true when VERSION matches CSI_VERSION_VALUE. */
    bool version_supported;
    /** true when D-PHY shutdown control is released. */
    bool phy_enabled;
    /** true when D-PHY reset is deasserted. */
    bool dphy_reset_deasserted;
    /** true when CSI-2 host reset is deasserted. */
    bool host_reset_deasserted;
    /** Active data lane count. */
    uint32_t active_lane_count;
    /** true when the clock lane and data lane 0 report stop state. */
    bool lanes_stopped;
    /** true when the clock lane reports LP11 stop state. */
    bool clock_lane_stopped;
    /** true when data lane 0 reports LP11 stop state. */
    bool data_lanes_stopped;
    /** true when the clock lane reports high-speed active state. */
    bool clock_lane_hs_active;
    /** true when the clock lane is in ULPS. */
    bool clock_lane_in_ulps;
    /** true when data lane 0 is in ULPS. */
    bool data_lanes_in_ulps;
    /** true when pending_errors contains at least one error source. */
    bool has_pending_errors;
    /** Pending CSI error sources as HAL_CSI_ERROR_* bits. */
    hal_csi_error_mask_t pending_errors;
    /** Enabled CSI error interrupt sources as HAL_CSI_ERROR_* bits. */
    hal_csi_error_mask_t enabled_errors;
} hal_csi_state_t;

/**
 * @brief Fill a CSI host configuration payload with SDK default values.
 * @param config_out CSI host configuration payload to fill.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_csi_struct_init(hal_csi_config_t *config_out);

/**
 * @brief Configure and initialize one CSI host instance.
 * @param csix CSI host register base.
 * @param config CSI host configuration payload.
 * @return IM_OK on success, otherwise an error code.
 * @note This API enables the CSI clock gate, resets CSI, programs lane count,
 *       and applies the initial error mask.
 * @note Caller must serialize hal_csi_init()/hal_csi_deinit() calls; this HAL
 *       does not provide internal synchronization for initialization state.
 */
error_code_t hal_csi_init(csi_regs_t *csix, const hal_csi_config_t *config);

/**
 * @brief Deinitialize one CSI host instance.
 * @param csix CSI host register base.
 * @note This API masks CSI errors, asserts resets, shuts down PHY, and disables
 *       the HAL-managed clock gate when it is enabled.
 */
void hal_csi_deinit(csi_regs_t *csix);

/**
 * @brief Wait until CSI lanes report stop state.
 * @param csix CSI host register base.
 * @return IM_OK on success, otherwise an error code.
 * @note This API polls PHY_STATE with an internal fixed timeout.
 */
error_code_t hal_csi_wait_lanes_stop(const csi_regs_t *csix);

/**
 * @brief Read CSI runtime state.
 * @param csix CSI host register base.
 * @param state_out Output runtime state.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_csi_get_status(const csi_regs_t *csix, hal_csi_state_t *state_out);

/**
 * @brief Mask selected CSI error interrupt sources.
 * @param csix CSI host register base.
 * @param errors Error source mask. Use HAL_CSI_ERROR_* values.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_csi_mask_errors(csi_regs_t *csix, hal_csi_error_mask_t errors);

/**
 * @brief Unmask selected CSI error interrupt sources.
 * @param csix CSI host register base.
 * @param errors Error source mask. Use HAL_CSI_ERROR_* values.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_csi_unmask_errors(csi_regs_t *csix, hal_csi_error_mask_t errors);

/**
 * @brief Dump CSI registers with INFO log level.
 * @param csix CSI host register base.
 * @return IM_OK on success, otherwise an error code.
 * @note This API returns IM_ERR_UNSUPPORTED unless CONFIG_SDK_ENABLE_DEBUG_HELPERS
 *       and CONFIG_CSI_ENABLE_DEBUG_HELPERS are both enabled.
 */
error_code_t hal_csi_regs_dump(const csi_regs_t *csix);

#ifdef __cplusplus
}
#endif

#endif /* HAL_CSI_H */
