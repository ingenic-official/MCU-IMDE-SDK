/**
 * @file hal_nemc.h
 * @brief HAL APIs for G32S10 NEMC static-memory control.
 */
#ifndef HAL_NEMC_H
#define HAL_NEMC_H

#include <stdint.h>

#include "im_error.h"
#include "im_config.h"
#include "ll_nemc.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Check whether a NEMC instance pointer is supported.
 * @param INSTANCE NEMC register block pointer.
 */
#define IS_NEMC_ALL_INSTANCE(INSTANCE)          ll_nemc_is_instance(INSTANCE)

/** @brief Maximum value accepted by NEMC 4-bit timing fields. */
#define HAL_NEMC_TIMING_4BIT_MAX                (0xFU)
/** @brief Maximum value accepted by SMC1R.STRV. */
#define HAL_NEMC_STRV_CYCLE_MAX                 NEMC_SMC1_STRV_CYCLE_MAX
/** @brief SMC1R.STRV reset default field value. */
#define HAL_NEMC_STRV_CYCLE_DEFAULT             NEMC_SMC1_STRV_CYCLE_DEFAULT
/** @brief Maximum value accepted by SMC1R.STRV. */
#define HAL_NEMC_STRV_MAX                       HAL_NEMC_STRV_CYCLE_MAX
/** @brief Maximum value accepted by SACR.BASE and SACR.MASK. */
#define HAL_NEMC_SACR_FIELD_MAX                 NEMC_SACR_FIELD_MAX
/** @brief Fixed static-memory window base address exposed by the chip mapping. */
#define HAL_NEMC_STATIC_MEMORY_BASE             NEMC_STATIC_MEMORY_BASE
/** @brief Maximum accessible size of the fixed static-memory window. */
#define HAL_NEMC_STATIC_MEMORY_MAX_SIZE         NEMC_STATIC_MEMORY_MAX_SIZE
/** @brief Software reset done status flag. */
#define HAL_NEMC_SOFT_RESET_DONE_FLAG           NEMC_SWRST_FLAG

/** @brief HAL NEMC TCH timing values, encoded linearly from 0 through 15 cycles. */
typedef enum {
    HAL_NEMC_TCH_CYCLE_0 = 0x0U,
    HAL_NEMC_TCH_CYCLE_1 = 0x1U,
    HAL_NEMC_TCH_CYCLE_2 = 0x2U,
    HAL_NEMC_TCH_CYCLE_3 = 0x3U,
    HAL_NEMC_TCH_CYCLE_4 = 0x4U,
    HAL_NEMC_TCH_CYCLE_5 = 0x5U,
    HAL_NEMC_TCH_CYCLE_6 = 0x6U,
    HAL_NEMC_TCH_CYCLE_7 = 0x7U,
    HAL_NEMC_TCH_CYCLE_8 = 0x8U,
    HAL_NEMC_TCH_CYCLE_9 = 0x9U,
    HAL_NEMC_TCH_CYCLE_10 = 0xAU,
    HAL_NEMC_TCH_CYCLE_11 = 0xBU,
    HAL_NEMC_TCH_CYCLE_12 = 0xCU,
    HAL_NEMC_TCH_CYCLE_13 = 0xDU,
    HAL_NEMC_TCH_CYCLE_14 = 0xEU,
    HAL_NEMC_TCH_CYCLE_15 = 0xFU,
} hal_nemc_tch_cycle_t;

/** @brief HAL NEMC TAW_OE timing values, encoded as 0-10, 12, 15, 20, 25, and 31 cycles. */
typedef enum {
    HAL_NEMC_TAW_OE_CYCLE_0 = 0x0U,
    HAL_NEMC_TAW_OE_CYCLE_1 = 0x1U,
    HAL_NEMC_TAW_OE_CYCLE_2 = 0x2U,
    HAL_NEMC_TAW_OE_CYCLE_3 = 0x3U,
    HAL_NEMC_TAW_OE_CYCLE_4 = 0x4U,
    HAL_NEMC_TAW_OE_CYCLE_5 = 0x5U,
    HAL_NEMC_TAW_OE_CYCLE_6 = 0x6U,
    HAL_NEMC_TAW_OE_CYCLE_7 = 0x7U,
    HAL_NEMC_TAW_OE_CYCLE_8 = 0x8U,
    HAL_NEMC_TAW_OE_CYCLE_9 = 0x9U,
    HAL_NEMC_TAW_OE_CYCLE_10 = 0xAU,
    HAL_NEMC_TAW_OE_CYCLE_12 = 0xBU,
    HAL_NEMC_TAW_OE_CYCLE_15 = 0xCU,
    HAL_NEMC_TAW_OE_CYCLE_20 = 0xDU,
    HAL_NEMC_TAW_OE_CYCLE_25 = 0xEU,
    HAL_NEMC_TAW_OE_CYCLE_31 = 0xFU,
} hal_nemc_taw_oe_cycle_t;

/** @brief HAL NEMC TBP_DS timing values, encoded as 0-10, 12, 15, 20, 25, and 31 cycles. */
typedef enum {
    HAL_NEMC_TBP_DS_CYCLE_0 = 0x0U,
    HAL_NEMC_TBP_DS_CYCLE_1 = 0x1U,
    HAL_NEMC_TBP_DS_CYCLE_2 = 0x2U,
    HAL_NEMC_TBP_DS_CYCLE_3 = 0x3U,
    HAL_NEMC_TBP_DS_CYCLE_4 = 0x4U,
    HAL_NEMC_TBP_DS_CYCLE_5 = 0x5U,
    HAL_NEMC_TBP_DS_CYCLE_6 = 0x6U,
    HAL_NEMC_TBP_DS_CYCLE_7 = 0x7U,
    HAL_NEMC_TBP_DS_CYCLE_8 = 0x8U,
    HAL_NEMC_TBP_DS_CYCLE_9 = 0x9U,
    HAL_NEMC_TBP_DS_CYCLE_10 = 0xAU,
    HAL_NEMC_TBP_DS_CYCLE_12 = 0xBU,
    HAL_NEMC_TBP_DS_CYCLE_15 = 0xCU,
    HAL_NEMC_TBP_DS_CYCLE_20 = 0xDU,
    HAL_NEMC_TBP_DS_CYCLE_25 = 0xEU,
    HAL_NEMC_TBP_DS_CYCLE_31 = 0xFU,
} hal_nemc_tbp_ds_cycle_t;

/** @brief HAL NEMC TRAS timing values, encoded as 0-10, 12, 15, 20, 25, and 31 cycles. */
typedef enum {
    HAL_NEMC_TRAS_CYCLE_0 = 0x0U,
    HAL_NEMC_TRAS_CYCLE_1 = 0x1U,
    HAL_NEMC_TRAS_CYCLE_2 = 0x2U,
    HAL_NEMC_TRAS_CYCLE_3 = 0x3U,
    HAL_NEMC_TRAS_CYCLE_4 = 0x4U,
    HAL_NEMC_TRAS_CYCLE_5 = 0x5U,
    HAL_NEMC_TRAS_CYCLE_6 = 0x6U,
    HAL_NEMC_TRAS_CYCLE_7 = 0x7U,
    HAL_NEMC_TRAS_CYCLE_8 = 0x8U,
    HAL_NEMC_TRAS_CYCLE_9 = 0x9U,
    HAL_NEMC_TRAS_CYCLE_10 = 0xAU,
    HAL_NEMC_TRAS_CYCLE_12 = 0xBU,
    HAL_NEMC_TRAS_CYCLE_15 = 0xCU,
    HAL_NEMC_TRAS_CYCLE_20 = 0xDU,
    HAL_NEMC_TRAS_CYCLE_25 = 0xEU,
    HAL_NEMC_TRAS_CYCLE_31 = 0xFU,
} hal_nemc_tras_cycle_t;

/** @brief HAL NEMC TWAS timing values, encoded as 0-10, 12, 15, 20, 25, and 31 cycles. */
typedef enum {
    HAL_NEMC_TWAS_CYCLE_0 = 0x0U,
    HAL_NEMC_TWAS_CYCLE_1 = 0x1U,
    HAL_NEMC_TWAS_CYCLE_2 = 0x2U,
    HAL_NEMC_TWAS_CYCLE_3 = 0x3U,
    HAL_NEMC_TWAS_CYCLE_4 = 0x4U,
    HAL_NEMC_TWAS_CYCLE_5 = 0x5U,
    HAL_NEMC_TWAS_CYCLE_6 = 0x6U,
    HAL_NEMC_TWAS_CYCLE_7 = 0x7U,
    HAL_NEMC_TWAS_CYCLE_8 = 0x8U,
    HAL_NEMC_TWAS_CYCLE_9 = 0x9U,
    HAL_NEMC_TWAS_CYCLE_10 = 0xAU,
    HAL_NEMC_TWAS_CYCLE_12 = 0xBU,
    HAL_NEMC_TWAS_CYCLE_15 = 0xCU,
    HAL_NEMC_TWAS_CYCLE_20 = 0xDU,
    HAL_NEMC_TWAS_CYCLE_25 = 0xEU,
    HAL_NEMC_TWAS_CYCLE_31 = 0xFU,
} hal_nemc_twas_cycle_t;

/** @brief HAL NEMC TRDRV timing values, encoded linearly from 0 through 15 cycles. */
typedef enum {
    HAL_NEMC_TRDRV_CYCLE_0 = 0x0U,
    HAL_NEMC_TRDRV_CYCLE_1 = 0x1U,
    HAL_NEMC_TRDRV_CYCLE_2 = 0x2U,
    HAL_NEMC_TRDRV_CYCLE_3 = 0x3U,
    HAL_NEMC_TRDRV_CYCLE_4 = 0x4U,
    HAL_NEMC_TRDRV_CYCLE_5 = 0x5U,
    HAL_NEMC_TRDRV_CYCLE_6 = 0x6U,
    HAL_NEMC_TRDRV_CYCLE_7 = 0x7U,
    HAL_NEMC_TRDRV_CYCLE_8 = 0x8U,
    HAL_NEMC_TRDRV_CYCLE_9 = 0x9U,
    HAL_NEMC_TRDRV_CYCLE_10 = 0xAU,
    HAL_NEMC_TRDRV_CYCLE_11 = 0xBU,
    HAL_NEMC_TRDRV_CYCLE_12 = 0xCU,
    HAL_NEMC_TRDRV_CYCLE_13 = 0xDU,
    HAL_NEMC_TRDRV_CYCLE_14 = 0xEU,
    HAL_NEMC_TRDRV_CYCLE_15 = 0xFU,
} hal_nemc_trdrv_cycle_t;

/** @brief HAL NEMC TWRRV timing values, encoded linearly from 0 through 15 cycles. */
typedef enum {
    HAL_NEMC_TWRRV_CYCLE_0 = 0x0U,
    HAL_NEMC_TWRRV_CYCLE_1 = 0x1U,
    HAL_NEMC_TWRRV_CYCLE_2 = 0x2U,
    HAL_NEMC_TWRRV_CYCLE_3 = 0x3U,
    HAL_NEMC_TWRRV_CYCLE_4 = 0x4U,
    HAL_NEMC_TWRRV_CYCLE_5 = 0x5U,
    HAL_NEMC_TWRRV_CYCLE_6 = 0x6U,
    HAL_NEMC_TWRRV_CYCLE_7 = 0x7U,
    HAL_NEMC_TWRRV_CYCLE_8 = 0x8U,
    HAL_NEMC_TWRRV_CYCLE_9 = 0x9U,
    HAL_NEMC_TWRRV_CYCLE_10 = 0xAU,
    HAL_NEMC_TWRRV_CYCLE_11 = 0xBU,
    HAL_NEMC_TWRRV_CYCLE_12 = 0xCU,
    HAL_NEMC_TWRRV_CYCLE_13 = 0xDU,
    HAL_NEMC_TWRRV_CYCLE_14 = 0xEU,
    HAL_NEMC_TWRRV_CYCLE_15 = 0xFU,
} hal_nemc_twrrv_cycle_t;

/** @brief HAL NEMC TAVDH timing values, encoded linearly from 0 through 15 cycles. */
typedef enum {
    HAL_NEMC_TAVDH_CYCLE_0 = 0x0U,
    HAL_NEMC_TAVDH_CYCLE_1 = 0x1U,
    HAL_NEMC_TAVDH_CYCLE_2 = 0x2U,
    HAL_NEMC_TAVDH_CYCLE_3 = 0x3U,
    HAL_NEMC_TAVDH_CYCLE_4 = 0x4U,
    HAL_NEMC_TAVDH_CYCLE_5 = 0x5U,
    HAL_NEMC_TAVDH_CYCLE_6 = 0x6U,
    HAL_NEMC_TAVDH_CYCLE_7 = 0x7U,
    HAL_NEMC_TAVDH_CYCLE_8 = 0x8U,
    HAL_NEMC_TAVDH_CYCLE_9 = 0x9U,
    HAL_NEMC_TAVDH_CYCLE_10 = 0xAU,
    HAL_NEMC_TAVDH_CYCLE_11 = 0xBU,
    HAL_NEMC_TAVDH_CYCLE_12 = 0xCU,
    HAL_NEMC_TAVDH_CYCLE_13 = 0xDU,
    HAL_NEMC_TAVDH_CYCLE_14 = 0xEU,
    HAL_NEMC_TAVDH_CYCLE_15 = 0xFU,
} hal_nemc_tavdh_cycle_t;

/** @brief HAL NEMC TAVDP timing values, encoded linearly from 0 through 15 cycles. */
typedef enum {
    HAL_NEMC_TAVDP_CYCLE_0 = 0x0U,
    HAL_NEMC_TAVDP_CYCLE_1 = 0x1U,
    HAL_NEMC_TAVDP_CYCLE_2 = 0x2U,
    HAL_NEMC_TAVDP_CYCLE_3 = 0x3U,
    HAL_NEMC_TAVDP_CYCLE_4 = 0x4U,
    HAL_NEMC_TAVDP_CYCLE_5 = 0x5U,
    HAL_NEMC_TAVDP_CYCLE_6 = 0x6U,
    HAL_NEMC_TAVDP_CYCLE_7 = 0x7U,
    HAL_NEMC_TAVDP_CYCLE_8 = 0x8U,
    HAL_NEMC_TAVDP_CYCLE_9 = 0x9U,
    HAL_NEMC_TAVDP_CYCLE_10 = 0xAU,
    HAL_NEMC_TAVDP_CYCLE_11 = 0xBU,
    HAL_NEMC_TAVDP_CYCLE_12 = 0xCU,
    HAL_NEMC_TAVDP_CYCLE_13 = 0xDU,
    HAL_NEMC_TAVDP_CYCLE_14 = 0xEU,
    HAL_NEMC_TAVDP_CYCLE_15 = 0xFU,
} hal_nemc_tavdp_cycle_t;

/** @brief HAL NEMC TAVDS timing values, encoded linearly from 0 through 15 cycles. */
typedef enum {
    HAL_NEMC_TAVDS_CYCLE_0 = 0x0U,
    HAL_NEMC_TAVDS_CYCLE_1 = 0x1U,
    HAL_NEMC_TAVDS_CYCLE_2 = 0x2U,
    HAL_NEMC_TAVDS_CYCLE_3 = 0x3U,
    HAL_NEMC_TAVDS_CYCLE_4 = 0x4U,
    HAL_NEMC_TAVDS_CYCLE_5 = 0x5U,
    HAL_NEMC_TAVDS_CYCLE_6 = 0x6U,
    HAL_NEMC_TAVDS_CYCLE_7 = 0x7U,
    HAL_NEMC_TAVDS_CYCLE_8 = 0x8U,
    HAL_NEMC_TAVDS_CYCLE_9 = 0x9U,
    HAL_NEMC_TAVDS_CYCLE_10 = 0xAU,
    HAL_NEMC_TAVDS_CYCLE_11 = 0xBU,
    HAL_NEMC_TAVDS_CYCLE_12 = 0xCU,
    HAL_NEMC_TAVDS_CYCLE_13 = 0xDU,
    HAL_NEMC_TAVDS_CYCLE_14 = 0xEU,
    HAL_NEMC_TAVDS_CYCLE_15 = 0xFU,
} hal_nemc_tavds_cycle_t;

/** @brief Default switch for optional NEMC debug helper APIs. */
#ifndef CONFIG_NEMC_ENABLE_DEBUG_HELPERS
#define CONFIG_NEMC_ENABLE_DEBUG_HELPERS        (0U)
#endif

/**
 * @brief HAL runtime state.
 */
typedef enum {
    HAL_NEMC_STATE_RESET = 0,   /**< NEMC HAL handle is not initialized. */
    HAL_NEMC_STATE_READY,       /**< NEMC HAL handle is initialized and idle. */
} hal_nemc_state_t;

/**
 * @brief NEMC bus width selector.
 */
typedef enum {
    HAL_NEMC_BUS_WIDTH_8 = NEMC_SMC0_BW_8BIT,    /**< 8-bit external data bus. */
    HAL_NEMC_BUS_WIDTH_16 = NEMC_SMC0_BW_16BIT,  /**< 16-bit external data bus. */
} hal_nemc_bus_width_t;

/**
 * @brief NEMC timing configuration payload.
 * @note Values are raw hardware field encodings. Use the field-specific
 *       HAL_NEMC_*_CYCLE_* enum values to avoid confusing linear and
 *       non-linear cycle encodings.
 */
typedef struct {
    /** Chip-select hold timing, use HAL_NEMC_TCH_CYCLE_*. */
    uint8_t tch;
    /** Read wait / output-enable timing, use HAL_NEMC_TAW_OE_CYCLE_*. */
    uint8_t taw_oe;
    /** Write wait / data-setup timing, use HAL_NEMC_TBP_DS_CYCLE_*. */
    uint8_t tbp_ds;
    /** Read address setup timing, use HAL_NEMC_TRAS_CYCLE_*. */
    uint8_t tras;
    /** Write address setup timing, use HAL_NEMC_TWAS_CYCLE_*. */
    uint8_t twas;
    /** Static-memory recovery timing, 0 through HAL_NEMC_STRV_CYCLE_MAX. */
    uint8_t strv;
    /** Read data release timing, use HAL_NEMC_TRDRV_CYCLE_*. */
    uint8_t trdrv;
    /** Write recovery timing, use HAL_NEMC_TWRRV_CYCLE_*. */
    uint8_t twrrv;
    /** AVD hold timing, use HAL_NEMC_TAVDH_CYCLE_*. */
    uint8_t tavdh;
    /** AVD pulse-width timing, use HAL_NEMC_TAVDP_CYCLE_*. */
    uint8_t tavdp;
    /** AVD setup timing, use HAL_NEMC_TAVDS_CYCLE_*. */
    uint8_t tavds;
    /** Non-zero enables SMC1R.DOUBLE. */
    uint8_t double_enable;
} hal_nemc_timing_config_t;

/**
 * @brief NEMC static-memory configuration payload.
 */
typedef struct {
    /** Bus width selector, use hal_nemc_bus_width_t values. */
    uint8_t bus_width;
    /** Non-zero enables WAIT# dynamic access control. */
    uint8_t wait_pin_enable;
    /** Timing field encodings. */
    hal_nemc_timing_config_t timing;
} hal_nemc_config_t;

/**
 * @brief Optional static-memory address window configuration payload.
 * @note Default initialization keeps the hardware reset window and does not
 *       write SACR. The physical address window defaults to 0x1b00_xxxx.
 *       Configure this payload only when the board mapping must be changed.
 *       The configurable physical address range is 0x1b00_0000 through
 *       0x1c00_0000.
 */
typedef struct {
    /** SACR.BASE field value. */
    uint8_t base;
    /** SACR.MASK field value. */
    uint8_t mask;
} hal_nemc_window_config_t;

/** @brief Forward declaration for the NEMC HAL handle. */
typedef struct hal_nemc_handle hal_nemc_handle_t;

/**
 * @brief NEMC HAL handle.
 */
struct hal_nemc_handle {
    /** NEMC register block base pointer, currently only NEMC is supported. */
    nemc_regs_t *instance;
    /** Current module-level HAL runtime state. */
    hal_nemc_state_t state;
    /** Caller-owned context pointer. The HAL stores but does not interpret it. */
    void *user_data;
};

/**
 * @brief Fill a NEMC configuration with SDK default values.
 * @param config NEMC configuration payload to fill.
 * @return IM_OK on success, otherwise an error code.
 * @note The caller can override fields in `config` before calling hal_nemc_init().
 */
error_code_t hal_nemc_config_default(hal_nemc_config_t *config);

/**
 * @brief Initialize a NEMC HAL handle and apply one static-memory configuration.
 * @param hnemc NEMC HAL handle to initialize.
 * @param instance NEMC register block base pointer, currently NEMC.
 * @param config NEMC configuration payload.
 * @return IM_OK on success, otherwise an error code.
 * @note This API does not configure clocks, GPIO mux, or SACR. Call
 *       hal_nemc_window_config() when the SACR address window must be changed.
 */
error_code_t hal_nemc_init(hal_nemc_handle_t *hnemc,
                           nemc_regs_t *instance,
                           const hal_nemc_config_t *config);

/**
 * @brief Deinitialize the NEMC HAL software handle.
 * @param hnemc NEMC HAL handle.
 * @return IM_OK on success, otherwise an error code.
 * @note This API only resets the HAL software handle state. It does not
 *       disable clocks, restore GPIO muxing, or restore NEMC SMC/SACR
 *       register values. Use hal_nemc_soft_reset() when hardware reset is
 *       required.
 */
error_code_t hal_nemc_deinit(hal_nemc_handle_t *hnemc);

/**
 * @brief Program an optional SACR address-window configuration.
 * @param hnemc NEMC HAL handle.
 * @param config Window configuration payload.
 * @return IM_OK on success, otherwise an error code.
 * @note The physical address window defaults to 0x1b00_xxxx. Use this API
 *       only when the board mapping must be changed. The configurable physical
 *       address range is 0x1b00_0000 through 0x1c00_0000.
 */
error_code_t hal_nemc_window_config(hal_nemc_handle_t *hnemc,
                                    const hal_nemc_window_config_t *config);

/**
 * @brief Enable WAIT# dynamic access control.
 * @param hnemc NEMC HAL handle.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_nemc_wait_pin_enable(hal_nemc_handle_t *hnemc);

/**
 * @brief Disable WAIT# dynamic access control.
 * @param hnemc NEMC HAL handle.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_nemc_wait_pin_disable(hal_nemc_handle_t *hnemc);

/**
 * @brief Enable doubled timing waits.
 * @param hnemc NEMC HAL handle.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_nemc_double_timing_enable(hal_nemc_handle_t *hnemc);

/**
 * @brief Disable doubled timing waits.
 * @param hnemc NEMC HAL handle.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_nemc_double_timing_disable(hal_nemc_handle_t *hnemc);

/**
 * @brief Trigger NEMC software reset and reset HAL software state.
 * @param hnemc NEMC HAL handle.
 * @note This function starts the reset sequence and returns without waiting
 *       for completion. Poll hal_nemc_soft_reset_status_get() until
 *       HAL_NEMC_SOFT_RESET_DONE_FLAG is reported before reconfiguring or
 *       accessing other NEMC registers.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_nemc_soft_reset(hal_nemc_handle_t *hnemc);

/**
 * @brief Read NEMC software reset completion status.
 * @param hnemc NEMC HAL handle.
 * @param status_out Output status mask, HAL_NEMC_SOFT_RESET_DONE_FLAG when complete.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_nemc_soft_reset_status_get(const hal_nemc_handle_t *hnemc,
                                            uint32_t *status_out);

/**
 * @brief Clear NEMC software reset completion status.
 * @param hnemc NEMC HAL handle.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_nemc_soft_reset_status_clear(hal_nemc_handle_t *hnemc);

/**
 * @brief Dump named NEMC registers with INFO log level.
 * @param hnemc NEMC HAL handle.
 * @return IM_OK on success, IM_ERR_UNSUPPORTED when debug helpers are
 *         disabled, otherwise an error code.
 * @note This API is compiled only when CONFIG_SDK_ENABLE_DEBUG_HELPERS and
 *       CONFIG_NEMC_ENABLE_DEBUG_HELPERS are both enabled.
 */
error_code_t hal_nemc_regs_dump(const hal_nemc_handle_t *hnemc);

/**
 * @brief Read the current NEMC HAL module-level runtime state.
 * @param hnemc NEMC HAL handle.
 * @param state_out Output current module-level state.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_nemc_state_get(const hal_nemc_handle_t *hnemc,
                                hal_nemc_state_t *state_out);

#ifdef __cplusplus
}
#endif

#endif /* HAL_NEMC_H */
