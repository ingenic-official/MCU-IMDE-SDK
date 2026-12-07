/**
 * @file hal_bus_monitor.h
 * @brief HAL APIs for G32S10 Bus Monitor bandwidth and debug capture control.
 */
#ifndef HAL_BUS_MONITOR_H
#define HAL_BUS_MONITOR_H

#include "im_error.h"
#include "im_config.h"
#include "im_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Number of channels exposed by the G32S10 Bus Monitor HAL. */
#define HAL_BUS_MONITOR_CHANNEL_COUNT 8U
/** @brief Convert a valid hal_bus_monitor_channel_t value to its bitmask. */
#define HAL_BUS_MONITOR_CHANNEL_MASK(channel) ((uint32_t)1U << (uint32_t)(channel))

/** @brief Default switch for optional Bus Monitor debug helper APIs. */
#ifndef CONFIG_BUS_MONITOR_ENABLE_DEBUG_HELPERS
#define CONFIG_BUS_MONITOR_ENABLE_DEBUG_HELPERS (0U)
#endif

typedef enum {
    HAL_BUS_MONITOR_CHANNEL_0 = 0,
    HAL_BUS_MONITOR_CHANNEL_1,
    HAL_BUS_MONITOR_CHANNEL_2,
    HAL_BUS_MONITOR_CHANNEL_3,
    HAL_BUS_MONITOR_CHANNEL_4,
    HAL_BUS_MONITOR_CHANNEL_5,
    HAL_BUS_MONITOR_CHANNEL_6,
    HAL_BUS_MONITOR_CHANNEL_7,
} hal_bus_monitor_channel_t;

typedef enum {
    HAL_BUS_MONITOR_MODE_AUTO_STOP = 0,
    HAL_BUS_MONITOR_MODE_MANUAL_STOP,
} hal_bus_monitor_mode_t;

typedef enum {
    HAL_BUS_MONITOR_CHANNEL_TYPE_AXI = 0,
    HAL_BUS_MONITOR_CHANNEL_TYPE_AHB,
} hal_bus_monitor_channel_type_t;

typedef struct hal_bus_monitor_handle hal_bus_monitor_handle_t;

/**
 * @brief Callback dispatched by hal_bus_monitor_irq_handler() in IRQ context.
 *
 * Only hal_bus_monitor_counter_read() and hal_bus_monitor_bandwidth_calculate()
 * are safe to call from this callback. All state-changing APIs are forbidden.
 */
typedef void (*hal_bus_monitor_irq_callback_t)(hal_bus_monitor_handle_t *handle,
                                               uint32_t done_channel_mask, void *user_ctx);

typedef struct {
    hal_bus_monitor_mode_t mode;
    /** Required for AUTO_STOP and required to be zero for MANUAL_STOP. */
    uint32_t auto_stop_threshold_cycles;
} hal_bus_monitor_channel_config_t;

typedef struct {
    uint32_t val_clk_num;
    uint32_t wval_hit_num;
    uint32_t rval_hit_num;
} hal_bus_monitor_counter_t;

typedef struct {
    uint64_t write_bytes_per_sec;
    uint64_t read_bytes_per_sec;
} hal_bus_monitor_bandwidth_t;

typedef struct {
    uint32_t timeout_threshold_cycles;
    uint32_t addr_start;
    uint32_t addr_end;
} hal_bus_monitor_debug_channel_config_t;

typedef struct {
    uint32_t channel_raw[HAL_BUS_MONITOR_CHANNEL_COUNT];
    uint32_t sort_raw;
    uint32_t system0_raw;
    uint32_t system1_raw;
} hal_bus_monitor_debug_snapshot_t;

typedef struct {
    bool timeout_wr;
    uint8_t mismatch_id;
    bool mismatch_wr;
    bool exceed_range_rd;
    bool exceed_range_wr;
    bool exceed_4k_rd;
    bool exceed_4k_wr;
    bool busy_wr;
    bool busy_rd;
    bool rready;
    bool rvalid;
    bool wready;
    bool wvalid;
} hal_bus_monitor_axi_debug_status_t;

typedef struct {
    bool timeout_wr;
    bool exceed_range;
    bool exceed_4k;
    bool mismatch_flag;
    bool trans_busy;
    bool hready;
    uint8_t htrans;
} hal_bus_monitor_ahb_debug_status_t;

typedef struct {
    hal_bus_monitor_channel_type_t type;
    union {
        hal_bus_monitor_axi_debug_status_t axi;
        hal_bus_monitor_ahb_debug_status_t ahb;
    } detail;
} hal_bus_monitor_debug_channel_status_t;

/**
 * @brief Caller-owned single-instance HAL context.
 *
 * The caller supplies storage but every field is HAL-owned runtime state.
 * Applications must not modify it after hal_bus_monitor_init() succeeds.
 */
struct hal_bus_monitor_handle {
    bool is_initialized;
    hal_bus_monitor_irq_callback_t callback;
    void *callback_user_ctx;
    uint32_t configured_mask;
    uint32_t auto_mode_mask;
    uint32_t running_mask;
    uint32_t done_irq_mask;
};

/**
 * @brief Initialize the sole Bus Monitor instance with caller-owned storage.
 * @param handle Storage for the HAL runtime state.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM for NULL, or IM_ERR_BUSY when
 *         another handle owns the sole hardware instance.
 */
error_code_t hal_bus_monitor_init(hal_bus_monitor_handle_t *handle);
/**
 * @brief Stop Bus Monitor activity and release the sole HAL instance.
 * @param handle Initialized Bus Monitor handle.
 * @return IM_OK on success or IM_ERR_NOT_READY for an inactive handle.
 */
error_code_t hal_bus_monitor_deinit(hal_bus_monitor_handle_t *handle);

/**
 * @brief Fill a per-channel sampling configuration with manual-mode defaults.
 * @param config Configuration storage to initialize.
 */
void hal_bus_monitor_channel_config_struct_init(hal_bus_monitor_channel_config_t *config);
/**
 * @brief Configure one idle channel for automatic or manual sampling.
 * @param handle Initialized Bus Monitor handle.
 * @param channel Channel to configure; it must not be RUNNING.
 * @param config AUTO_STOP requires a non-zero threshold; MANUAL_STOP requires zero.
 * @return IM_OK on success, IM_ERR_BUSY while running, IM_ERR_NOT_READY for an
 *         inactive handle, or IM_ERR_INVALID_PARAM for invalid configuration.
 */
error_code_t hal_bus_monitor_channel_configure(hal_bus_monitor_handle_t *handle,
                                               hal_bus_monitor_channel_t channel,
                                               const hal_bus_monitor_channel_config_t *config);
/**
 * @brief Clear stale state and start a fresh sample on configured channels.
 * @param handle Initialized Bus Monitor handle.
 * @param channel_mask Non-empty mask of configured, non-RUNNING channels.
 * @return IM_OK on success, IM_ERR_BUSY for a running channel, IM_ERR_NOT_READY
 *         when the handle or a selected channel is not ready, or when an
 *         AUTO_STOP channel has no registered callback;
 *         IM_ERR_INVALID_PARAM is returned for an invalid mask.
 */
error_code_t hal_bus_monitor_start(hal_bus_monitor_handle_t *handle, uint32_t channel_mask);
/**
 * @brief Complete running manual-mode channels.
 * @param handle Initialized Bus Monitor handle.
 * @param channel_mask Non-empty mask of RUNNING manual-mode channels.
 * @return IM_OK on success, IM_ERR_NOT_READY for an inactive handle, or
 *         IM_ERR_INVALID_PARAM for an invalid channel state or mask.
 */
error_code_t hal_bus_monitor_stop(hal_bus_monitor_handle_t *handle, uint32_t channel_mask);
/**
 * @brief Stop running channels early.
 * @param handle Initialized Bus Monitor handle.
 * @param channel_mask Non-empty mask of RUNNING channels.
 * @return IM_OK on success, IM_ERR_NOT_READY when the handle or a channel is not
 *         running, or IM_ERR_INVALID_PARAM for an invalid mask.
 */
error_code_t hal_bus_monitor_abort(hal_bus_monitor_handle_t *handle, uint32_t channel_mask);
/**
 * @brief Read current hardware counters; RUNNING values are live snapshots.
 * @param handle Initialized Bus Monitor handle.
 * @param channel Channel whose counters are read.
 * @param counter_out Destination counter snapshot.
 * @return IM_OK on success, IM_ERR_NOT_READY for an inactive handle, or
 *         IM_ERR_INVALID_PARAM for invalid arguments.
 */
error_code_t hal_bus_monitor_counter_read(hal_bus_monitor_handle_t *handle,
                                          hal_bus_monitor_channel_t channel,
                                          hal_bus_monitor_counter_t *counter_out);

/**
 * @brief Register one done callback, or unregister it when @p callback is NULL.
 * @param handle Initialized Bus Monitor handle.
 * @param callback Callback to receive done masks, or NULL to unregister.
 * @param user_ctx Opaque context delivered with @p callback; ignored when @p callback is NULL.
 * @return IM_OK on success, IM_ERR_NOT_READY for an inactive handle, or
 *         IM_ERR_BUSY when changing the callback during an auto-stop sample.
 * @note The callback executes in IRQ context; see hal_bus_monitor_irq_callback_t.
 */
error_code_t hal_bus_monitor_irq_callback_register(hal_bus_monitor_handle_t *handle,
                                                   hal_bus_monitor_irq_callback_t callback,
                                                   void *user_ctx);

/**
 * @brief Service the Bus Monitor peripheral IRQ from a BSP IRQ entry.
 * @param handle Initialized Bus Monitor handle registered by the BSP IRQ entry.
 * @note Runs in IRQ context. The BSP owns sys_irq_request()/sys_irq_enable().
 */
void hal_bus_monitor_irq_handler(hal_bus_monitor_handle_t *handle);

/**
 * @brief Calculate per-direction bandwidth without accessing hardware.
 * @param channel Clocked bus channel; AXI uses 8 bytes/hit and AHB 4 bytes/hit.
 * @param counter Counter snapshot with a non-zero val_clk_num.
 * @param channel_clock_hz Actual monitor clock frequency in Hz.
 * @param bandwidth_out Destination read/write bandwidth result.
 * @return IM_OK on success or IM_ERR_INVALID_PARAM for invalid arguments.
 * @note Values exceeding uint64_t saturate at UINT64_MAX.
 */
error_code_t hal_bus_monitor_bandwidth_calculate(hal_bus_monitor_channel_t channel,
                                                 const hal_bus_monitor_counter_t *counter,
                                                 uint32_t channel_clock_hz,
                                                 hal_bus_monitor_bandwidth_t *bandwidth_out);

/**
 * @brief Fill one debug-channel configuration with the hardware reset defaults.
 * @param config Configuration storage to initialize.
 */
void hal_bus_monitor_debug_channel_config_struct_init(
    hal_bus_monitor_debug_channel_config_t *config);
/**
 * @brief Configure one channel's debug timeout and inclusive address range.
 * @param handle Initialized Bus Monitor handle with debug disabled in hardware.
 * @param channel Channel whose debug capture is configured.
 * @param config Non-zero timeout and inclusive address range configuration.
 * @return IM_OK on success, IM_ERR_BUSY when hardware debug is enabled,
 *         IM_ERR_NOT_READY for an inactive handle, or IM_ERR_INVALID_PARAM for
 *         invalid arguments.
 */
error_code_t
hal_bus_monitor_debug_channel_configure(hal_bus_monitor_handle_t *handle,
                                        hal_bus_monitor_channel_t channel,
                                        const hal_bus_monitor_debug_channel_config_t *config);
/**
 * @brief Enable debug capture with the current channel configuration.
 * @param handle Initialized Bus Monitor handle.
 * @return IM_OK on success or IM_ERR_NOT_READY for an inactive handle.
 */
error_code_t hal_bus_monitor_debug_enable(hal_bus_monitor_handle_t *handle);
/**
 * @brief Disable debug capture so its channel configuration may be changed.
 * @param handle Initialized Bus Monitor handle.
 * @return IM_OK on success or IM_ERR_NOT_READY for an inactive handle.
 */
error_code_t hal_bus_monitor_debug_disable(hal_bus_monitor_handle_t *handle);
/**
 * @brief Read all raw channel, sort, and system debug registers.
 * @param handle Initialized Bus Monitor handle.
 * @param snapshot_out Destination raw debug snapshot.
 * @return IM_OK on success, IM_ERR_NOT_READY for an inactive handle, or
 *         IM_ERR_INVALID_PARAM when @p snapshot_out is NULL.
 */
error_code_t hal_bus_monitor_read_debug_snapshot(hal_bus_monitor_handle_t *handle,
                                                 hal_bus_monitor_debug_snapshot_t *snapshot_out);
/**
 * @brief Directly dump every defined Bus Monitor register with INFO logging.
 * @return IM_OK on success or IM_ERR_UNSUPPORTED when debug helpers are disabled.
 * @note This reads hardware directly and does not require an initialized handle.
 *       Output is enabled only when CONFIG_SDK_ENABLE_DEBUG_HELPERS and
 *       CONFIG_BUS_MONITOR_ENABLE_DEBUG_HELPERS are both enabled.
 */
error_code_t hal_bus_monitor_regs_dump(void);
/**
 * @brief Decode one raw channel status according to the channel's AXI/AHB type.
 * @param channel Channel that produced @p raw.
 * @param raw Raw DBG_DDRC_CHn register value.
 * @param status_out Destination tagged AXI/AHB decoded status.
 * @return IM_OK on success or IM_ERR_INVALID_PARAM for invalid arguments.
 */
error_code_t
hal_bus_monitor_decode_debug_channel(hal_bus_monitor_channel_t channel, uint32_t raw,
                                     hal_bus_monitor_debug_channel_status_t *status_out);

#ifdef __cplusplus
}
#endif

#endif /* HAL_BUS_MONITOR_H */
