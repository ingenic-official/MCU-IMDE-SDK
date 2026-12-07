/**
 * @file im_tpc.h
 * @brief Print-task-oriented TPC middleware APIs.
 * @note This MID supports automatic print flows only and does not configure
 * or manage the TPC watchdog unit; use HAL/BSP or a system safety module.
 */
#ifndef IM_TPC_H
#define IM_TPC_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "im_cache.h"
#include "im_error.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Maximum number of shift-output channels supported by the MID. */
#define IM_TPC_SHIFT_CHANNEL_COUNT_MAX       (16U)
/** @brief Maximum number of heat-output channels supported by the MID. */
#define IM_TPC_HEAT_CHANNEL_COUNT_MAX        (4U)
/** @brief Number of motor blocks exposed by the TPC peripheral. */
#define IM_TPC_MOTOR_COUNT                   (2U)
/** @brief Maximum number of output channels supported by one motor block. */
#define IM_TPC_MOTOR_CHANNEL_COUNT_MAX       (8U)
/** @brief Maximum repeat-step entries in one motor sequence. */
#define IM_TPC_MOTOR_REPEAT_STEP_COUNT_MAX   (64U)
/** @brief Default number of line slots in the cyclic streaming window. */
#define IM_TPC_WINDOW_LINE_COUNT_DEFAULT     (32U)
/** @brief Wait indefinitely in im_tpc_wait() or im_tpc_print(). */
#define IM_TPC_WAIT_FOREVER                  (0xFFFFFFFFU)
/** @brief Required runtime line-workspace alignment, in bytes. */
#define IM_TPC_WORKSPACE_ALIGN               IM_CACHE_MAX_LINE_SIZE_BYTES
/** @brief Required DMA descriptor workspace alignment and window size. */
#define IM_TPC_DESCRIPTOR_WORKSPACE_ALIGN    (4096U)
/** @brief FIFO and DMA transfer granularity, in bytes. */
#define IM_TPC_DMA_UNIT_SIZE                  (4U)

/** @brief TPC middleware device object forward declaration. */
typedef struct im_tpc im_tpc_t;

/** @brief TPC peripheral instance selected by the MID. */
typedef enum {
    IM_TPC_INSTANCE_0 = 0, /**< The first and currently supported TPC instance. */
} im_tpc_instance_t;

/**
 * @brief Automatic TPC print sequencing mode.
 * @note The current MID supports only IM_TPC_FLOW_AUTO_ALIGN and
 * IM_TPC_FLOW_AUTO_NON_ALIGN.
 * @note SPEC manual print-head and stepper-motor modes are not supported
 * by this bitmap-print API.
 */
typedef enum {
    IM_TPC_FLOW_AUTO_ALIGN = 0, /**< Hardware aligns the motor and print-head sequence. */
    IM_TPC_FLOW_AUTO_NON_ALIGN, /**< Print-head and motor streams run independently. */
} im_tpc_flow_mode_t;

/** @brief Runtime state of a TPC middleware device. */
typedef enum {
    IM_TPC_STATE_RESET = 0, /**< Device is not initialized or has been deinitialized. */
    IM_TPC_STATE_READY,     /**< Device is initialized and ready to start a print. */
    IM_TPC_STATE_BUSY,      /**< A print request is active. */
    IM_TPC_STATE_ERROR,     /**< An error requires recovery or deinitialization. */
} im_tpc_state_t;

/** @brief Phase reported in im_tpc_progress_t. */
typedef enum {
    IM_TPC_PHASE_IDLE = 0, /**< No print request is active. */
    IM_TPC_PHASE_PRIMING,  /**< The initial DMA window is being prepared. */
    IM_TPC_PHASE_PRINTING, /**< Active bitmap lines are being transferred. */
    IM_TPC_PHASE_DRAINING, /**< The final queued descriptors are completing. */
    IM_TPC_PHASE_STOPPING, /**< Hardware is being stopped. */
} im_tpc_phase_t;

/** @brief Event types delivered through im_tpc_event_callback_t. */
typedef enum {
    IM_TPC_EVENT_COMPLETE = 0, /**< The print request completed successfully. */
    IM_TPC_EVENT_STOPPED,     /**< The active request was stopped by the caller. */
    IM_TPC_EVENT_PROGRESS,    /**< At least one line was consumed by DMA. */
    IM_TPC_EVENT_ERROR,       /**< The request stopped because of an error. */
} im_tpc_event_t;

/** @brief Error flags accumulated during a print request. */
typedef enum {
    IM_TPC_ERROR_NONE             = 0U, /**< No error. */
    IM_TPC_ERROR_SHIFT_UNDERRUN   = (1UL << 0U), /**< Shift stream underrun. */
    IM_TPC_ERROR_HEAT_UNDERRUN    = (1UL << 1U), /**< Heat stream underrun. */
    IM_TPC_ERROR_HEAT_OVERTIME    = (1UL << 2U), /**< Heat timing exceeded its limit. */
    IM_TPC_ERROR_MOTOR_UNDERRUN   = (1UL << 3U), /**< Motor stream underrun. */
    IM_TPC_ERROR_MOTOR_OVERTIME   = (1UL << 4U), /**< Motor timing exceeded its limit. */
    IM_TPC_ERROR_ALIGN            = (1UL << 5U), /**< Auto-align sequence error. */
    IM_TPC_ERROR_DMA              = (1UL << 6U), /**< DMA reported an error. */
    IM_TPC_ERROR_TIMEOUT          = (1UL << 7U), /**< Cooperative wait timed out. */
    IM_TPC_ERROR_STREAM           = (1UL << 8U), /**< Software stream accounting error. */
    IM_TPC_ERROR_PLATFORM         = (1UL << 9U), /**< Platform preparation/release error. */
    IM_TPC_ERROR_INTERNAL         = (1UL << 10U), /**< Internal middleware error. */
} im_tpc_error_t;

/** @brief Logic level used by TPC signal configuration. */
typedef enum {
    IM_TPC_LEVEL_LOW = 0, /**< Logic low. */
    IM_TPC_LEVEL_HIGH,    /**< Logic high. */
} im_tpc_level_t;

/** @brief Serialization order used by the shift stream. */
typedef enum {
    IM_TPC_SHIFT_ENDIAN_BIG = 0, /**< Shift the most-significant data first. */
    IM_TPC_SHIFT_ENDIAN_LITTLE,  /**< Shift the least-significant data first. */
} im_tpc_shift_endian_t;

/** @brief Shift serial-clock idle polarity. */
typedef enum {
    IM_TPC_SPI_POLARITY_IDLE_LOW = 0, /**< Serial clock idles low. */
    IM_TPC_SPI_POLARITY_IDLE_HIGH,    /**< Serial clock idles high. */
} im_tpc_spi_polarity_t;

/** @brief Shift serial-clock transfer phase. */
typedef enum {
    IM_TPC_SPI_PHASE_FIRST_EDGE = 0, /**< Transfer on the first clock edge. */
    IM_TPC_SPI_PHASE_SECOND_EDGE,    /**< Transfer on the second clock edge. */
} im_tpc_spi_phase_t;

/** @brief Snapshot of print progress reported by the MID. */
typedef struct {
    im_tpc_phase_t phase; /**< Current print phase. */
    uint32_t total_lines; /**< Total bitmap lines requested. */
    uint32_t queued_lines; /**< Bitmap lines prepared in the DMA stream. */
    uint32_t completed_lines; /**< Bitmap lines consumed by all active streams. */
} im_tpc_progress_t;

/** @brief Event payload passed to im_tpc_event_callback_t. */
typedef struct {
    im_tpc_progress_t progress; /**< Progress snapshot at event delivery time. */
    error_code_t status; /**< Status associated with the event. */
    uint32_t error_flags; /**< ORed im_tpc_error_t flags observed so far. */
} im_tpc_event_info_t;

/**
 * @brief TPC event callback.
 * @param dev TPC middleware device that generated the event.
 * @param event Event being reported.
 * @param info Progress, status, and accumulated error information.
 * @param user_ctx Application context from im_tpc_config_t::user_ctx.
 * @note The callback runs synchronously in the process/wait/print control
 * path, not as a hardware ISR. It must return promptly and must not call
 * blocking APIs or re-enter the device control path.
 */
typedef void (*im_tpc_event_callback_t)(im_tpc_t *dev,
                                        im_tpc_event_t event,
                                        const im_tpc_event_info_t *info,
                                        void *user_ctx);

/**
 * @brief Prepare board-owned TPC resources before HAL configuration.
 * @param context Board-specific context supplied in im_tpc_platform_ops_t.
 * @return IM_OK on success; otherwise a platform error code.
 * @note Called from im_tpc_init() in task context. The callback owns only
 * board preparation and must not acquire resources owned by the MID.
 */
typedef error_code_t (*im_tpc_platform_prepare_t)(void *context);
/**
 * @brief Release board-owned TPC resources after middleware deinit.
 * @param context Board-specific context supplied in im_tpc_platform_ops_t.
 * @note Called from im_tpc_deinit() after TPC IRQ/HAL resources are released.
 */
typedef void (*im_tpc_platform_release_t)(void *context);

/** @brief Optional board resource lifecycle callbacks. */
typedef struct {
    im_tpc_platform_prepare_t prepare; /**< Optional board preparation callback. */
    im_tpc_platform_release_t release; /**< Optional board release callback. */
    void *context; /**< Context passed to platform callbacks. */
} im_tpc_platform_ops_t;

/**
 * @brief Shift-stream electrical and serialization configuration.
 * @note line_bytes must be non-zero, a multiple of IM_TPC_DMA_UNIT_SIZE,
 * and divisible by channel_count.
 */
typedef struct {
    uint32_t output_clock_hz; /**< Exact shift clock representable by PDSCD.PRESCALE. */
    im_tpc_level_t idle_level; /**< Shift output idle level. */
    im_tpc_shift_endian_t endian; /**< Shift serialization order. */
    im_tpc_spi_polarity_t spi_polarity; /**< Serial-clock idle polarity. */
    im_tpc_spi_phase_t spi_phase; /**< Serial-clock transfer phase. */
    uint8_t setup_cycles; /**< Setup cycles before each shift unit. */
    uint8_t hold_cycles; /**< Hold cycles after each shift unit. */
    uint8_t channel_count; /**< Number of shift output channels. */
    bool data_invert; /**< Invert bitmap data before transfer. */
    uint16_t line_bytes; /**< Bytes per bitmap line; must satisfy DMA alignment. */
} im_tpc_shift_config_t;

/** @brief Latch timing and idle-level configuration. */
typedef struct {
    im_tpc_level_t idle_level; /**< Latch output idle level. */
    uint32_t wait_time_us; /**< Delay before latch activation, in microseconds. */
    uint32_t active_time_us; /**< Latch active duration, in microseconds. */
    uint32_t shift_wait_time_us; /**< Delay after shift completion, in microseconds. */
} im_tpc_latch_config_t;

/**
 * @brief Heat-channel timing and output configuration.
 * @note In IM_TPC_FLOW_AUTO_NON_ALIGN with the motor enabled, the MID derives
 * the per-line next wait from the motor line period. In that flow,
 * next_wait_cycles and the next-wait part of wait_time_us are not used.
 */
typedef struct {
    im_tpc_level_t idle_level; /**< Heat output idle level. */
    uint8_t channel_count; /**< Number of heat output channels. */
    uint32_t wait_time_us; /**< Legacy wait time in microseconds. */
    uint32_t default_heat_time_us; /**< Normal-line heat duration in microseconds. */
    uint32_t max_heat_time_us; /**< Maximum allowed heat duration in microseconds. */
    /*
     * When both explicit cycle fields are zero, wait_time_us supplies both
     * hardware waits. If either is nonzero, the explicit fields take priority.
     */
    uint32_t module_wait_cycles; /**< Heat module wait in functional-clock cycles. */
    uint32_t next_wait_cycles; /**< Configured next wait when motor pacing is inactive. */
    /* AUTO_NON_ALIGN prime-line heat time; zero uses default_heat_time_us. */
    uint32_t prime_heat_time_us; /**< Prime-line heat duration in microseconds. */
} im_tpc_heat_config_t;

/**
 * @brief Motor sequence and timing configuration.
 * @note When enabled, repeat_step_count must be non-zero and align_step_index
 * must be in the inclusive range [1, repeat_step_count].
 */
typedef struct {
    bool enabled; /**< Enable motor output for the selected flow. */
    uint8_t motor_id; /**< Motor block index. */
    uint8_t channel_count; /**< Number of motor output channels. */
    uint8_t idle_level_mask; /**< Idle logic-level mask. */
    uint8_t start_level_mask; /**< Start logic-level mask. */
    uint8_t end_level_mask; /**< End logic-level mask. */
    uint8_t repeat_step_count; /**< Number of repeat steps. */
    uint8_t align_step_index; /**< Auto-align step index, one-based. */
    uint8_t repeat_output_mask[IM_TPC_MOTOR_REPEAT_STEP_COUNT_MAX]; /**< Output mask per step. */
    uint32_t start_step_time_us; /**< Start-step duration in microseconds. */
    uint32_t repeat_step_time_us; /**< Normal step duration in microseconds. */
    uint32_t end_step_time_us; /**< End-step duration in microseconds. */
    uint32_t stop_step_time_us; /**< Auto-align stop duration in microseconds. */
    uint32_t max_step_time_us; /**< Maximum step duration in microseconds. */
} im_tpc_motor_config_t;

/**
 * @brief Complete TPC middleware initialization configuration.
 * @note max_line_count must be non-zero. window_line_count must be in the
 * supported DMA descriptor range, and prime_line_count must not exceed it.
 * @note window_line_count must cover the worst-case task scheduling latency.
 * The maximum interval between stream service calls must be less than
 * (window_line_count - 1) times the shortest configured line period.
 * @note Allocate workspace and descriptor_workspace using the corresponding
 * size-query result and alignment macro before calling im_tpc_init().
 */
typedef struct {
    im_tpc_instance_t instance; /**< TPC instance; only IM_TPC_INSTANCE_0 is supported. */
    im_tpc_flow_mode_t flow_mode; /**< Automatic sequencing mode. */
    uint32_t functional_clock_hz; /**< TPC functional clock in hertz. */
    uint32_t max_line_count; /**< Maximum request line count accepted by the device. */
    uint16_t prime_line_count; /**< Lines queued before the first image line. */
    uint16_t window_line_count; /**< Cyclic DMA slots and scheduling-latency buffer depth. */
    im_tpc_shift_config_t shift; /**< Shift stream configuration. */
    im_tpc_latch_config_t latch; /**< Latch timing configuration. */
    im_tpc_heat_config_t heat; /**< Heat stream configuration. */
    im_tpc_motor_config_t motor; /**< Optional motor stream configuration. */
    /*
     * Runtime stream/data workspace. It stores line windows prepared by the
     * MID and must be aligned to IM_TPC_WORKSPACE_ALIGN.
     */
    void *workspace;
    size_t workspace_size; /**< Workspace capacity in bytes. */
    /*
     * Dedicated HAL DMA descriptor workspace. It must be aligned to
     * IM_TPC_DESCRIPTOR_WORKSPACE_ALIGN because each descriptor array must stay
     * inside one 4 KiB physical DMA window.
     */
    void *descriptor_workspace;
    size_t descriptor_workspace_size; /**< Descriptor workspace capacity in bytes. */
    im_tpc_platform_ops_t platform; /**< Optional board resource callbacks. */
    im_tpc_event_callback_t event_callback; /**< Optional event callback. */
    void *user_ctx; /**< Context passed to event_callback. */
} im_tpc_config_t;

/**
 * @brief One bitmap print request and optional timing overrides.
 * @note line_count must be non-zero and no greater than max_line_count.
 * stride_bytes must be at least shift.line_bytes, and bitmap_size must be at
 * least (line_count - 1) * stride_bytes + shift.line_bytes.
 * @note Non-zero timing overrides must not exceed their configured maxima.
 */
typedef struct {
    /*
     * CPU-readable bitmap storage. For asynchronous im_tpc_start(), retain it
     * unchanged until COMPLETE, ERROR, or STOPPED. If a non-coherent DMA
     * producer filled it, make the data visible to the CPU before start.
     */
    const uint8_t *bitmap_data; /**< Bitmap base address; caller-owned. */
    size_t bitmap_size; /**< Available bitmap bytes. */
    uint32_t line_count; /**< Number of image lines to print. */
    uint32_t stride_bytes; /**< Bytes between the starts of adjacent lines. */
    bool mirror_horizontal; /**< Mirror each line before transfer. */
    uint32_t heat_time_us; /**< Optional heat override; zero uses configuration. */
    uint32_t repeat_step_time_us; /**< Optional motor-step override; zero uses configuration. */
} im_tpc_print_request_t;

/**
 * @brief Fill a TPC configuration with safe default values.
 * @param config Configuration structure to initialize.
 * @note Passing NULL has no effect.
 */
void im_tpc_config_struct_init(im_tpc_config_t *config);

/**
 * @brief Clear a TPC print request before setting request fields.
 * @param request Print request structure to initialize.
 * @note Passing NULL has no effect.
 */
void im_tpc_print_request_init(im_tpc_print_request_t *request);

/**
 * @brief Calculate the runtime line-workspace size required by a configuration.
 * @param config Configuration to evaluate.
 * @return Required workspace bytes, or zero when the configuration is invalid.
 * @note The returned size excludes the separately allocated descriptor workspace.
 */
size_t im_tpc_workspace_size_get(const im_tpc_config_t *config);

/**
 * @brief Calculate the descriptor workspace size required by a configuration.
 * @param config Configuration to evaluate.
 * @return Required descriptor workspace bytes, or zero when invalid.
 */
size_t im_tpc_descriptor_workspace_size_get(const im_tpc_config_t *config);

/**
 * @brief Initialize a TPC middleware device and its HAL/DMA resources.
 * @param out_dev Receives the MID-owned device handle after the instance is
 * reserved. It is not modified when validation fails or the instance is
 * already owned.
 * @param config Initialization configuration copied into the device.
 * @return IM_OK on success; IM_ERR_INVALID_PARAM for invalid configuration;
 * IM_ERR_NO_MEMORY for insufficient workspace; IM_ERR_ALREADY_EXISTS when
 * another device owns TPC; otherwise a platform, HAL, or cleanup error.
 * @note Call from task context, not from an ISR or TPC event callback.
 * @note BSP pinmux and clocks must be prepared before initialization unless
 * config->platform.prepare performs the required board setup.
 * @note Both workspaces remain caller-owned for the device lifetime.
 * @note If initialization fails after reserving the instance, out_dev still
 * receives the handle so the caller can retry im_tpc_deinit() when its state
 * is not IM_TPC_STATE_RESET. The device object is MID-owned and must not be
 * freed or dereferenced by the application.
 */
error_code_t im_tpc_init(im_tpc_t **out_dev, const im_tpc_config_t *config);

/**
 * @brief Start one cooperatively serviced asynchronous print request.
 * @param dev Initialized TPC middleware device.
 * @param request Bitmap and timing request copied by the MID.
 * @return IM_OK after startup; IM_ERR_INVALID_PARAM for an invalid request;
 * IM_ERR_BUSY when a request/wait/process/callback is active;
 * IM_ERR_NOT_READY for an invalid device state; otherwise a HAL/stream error.
 * @note Call from task context, not from an ISR or event callback.
 * @note bitmap_data remains caller-owned and must stay readable and unchanged
 * until COMPLETE, ERROR, or STOPPED is delivered.
 * @note This function creates no worker task. The caller must periodically
 * call im_tpc_process(), or enter im_tpc_wait(), to refill the DMA window.
 * @note In asynchronous use, service the stream before DMA consumes one
 * complete window. Missing this real-time deadline may repeat old window data;
 * already output data cannot be recovered by the MID.
 * @note A new start is rejected until a previous wait session has returned,
 * including the interval after another task calls im_tpc_stop().
 */
error_code_t im_tpc_start(im_tpc_t *dev,
                          const im_tpc_print_request_t *request);

/**
 * @brief Service pending events and refill an active DMA window.
 * @param dev Initialized TPC middleware device.
 * @return IM_OK when servicing succeeds; IM_ERR_BUSY during another wait or
 * control operation; IM_ERR_NOT_READY without an active request; otherwise a
 * DMA, hardware, or stream error.
 * @note Call from task context after im_tpc_start(); do not call from an ISR
 * or from the configured event callback.
 * @note The maximum call interval must satisfy the window service deadline
 * documented by im_tpc_config_t::window_line_count.
 */
error_code_t im_tpc_process(im_tpc_t *dev);

/**
 * @brief Wait for the active request while cooperatively servicing it.
 * @param dev Initialized TPC middleware device.
 * @param timeout_ms Maximum wait time in milliseconds, or IM_TPC_WAIT_FOREVER.
 * @return IM_OK on completion; IM_ERR_TIMEOUT on timeout; IM_ERR_BUSY when a
 * wait/process/callback already owns the device; IM_ERR_NOT_READY when no
 * request is active; otherwise the terminal hardware or stream status.
 * @note This is a blocking task-context API and must not be called from an ISR
 * or event callback.
 * @note Descriptor interrupts wake the waiting task and a 1 ms timed wait
 * retries stream service. The task priority must still guarantee the window
 * service deadline under worst-case system load.
 * @note Another task may call im_tpc_stop() to interrupt this wait. The wait
 * session remains busy until this function returns.
 */
error_code_t im_tpc_wait(im_tpc_t *dev, uint32_t timeout_ms);

/**
 * @brief Start a request and cooperatively wait until it finishes.
 * @param dev Initialized TPC middleware device.
 * @param request Bitmap and timing request.
 * @param timeout_ms Maximum wait time in milliseconds, or IM_TPC_WAIT_FOREVER.
 * @return IM_OK on completion; IM_ERR_TIMEOUT on timeout; otherwise any error
 * documented by im_tpc_start() or im_tpc_wait().
 * @note Equivalent to an atomic start/wait-session claim followed by the
 * cooperative wait loop. Call only from task context.
 * @note The calling task must have sufficient priority to satisfy the window
 * service deadline documented by im_tpc_config_t::window_line_count.
 */
error_code_t im_tpc_print(im_tpc_t *dev,
                          const im_tpc_print_request_t *request,
                          uint32_t timeout_ms);

/**
 * @brief Stop the active request and return the hardware to READY.
 * @param dev Initialized TPC middleware device.
 * @return IM_OK on success; IM_ERR_BUSY during callback/process activity;
 * IM_ERR_NOT_READY for a reset or unrecoverable state; otherwise a HAL error.
 * @note Call from task context, not from an ISR or event callback.
 * @note Another task may call this while im_tpc_wait() is sleeping. A new
 * request must wait until that waiter has returned.
 */
error_code_t im_tpc_stop(im_tpc_t *dev);

/**
 * @brief Deinitialize a TPC middleware device and release its resources.
 * @param dev Initialized TPC middleware device.
 * @return IM_OK on success; IM_ERR_BUSY while a wait/process/callback is
 * active; IM_ERR_NOT_READY for a reset device; otherwise the first cleanup
 * error encountered.
 * @note Call from task context after any cooperative wait has returned.
 * @note An active hardware request is stopped before IRQ, HAL, platform, and
 * waiter resources are released in reverse initialization order.
 * @note After IM_OK is returned, discard the handle and do not use it again.
 */
error_code_t im_tpc_deinit(im_tpc_t *dev);

/**
 * @brief Read the current TPC middleware state.
 * @param dev TPC middleware device.
 * @return Current state; NULL returns IM_TPC_STATE_RESET.
 * @note This is a lock-free state snapshot.
 */
im_tpc_state_t im_tpc_get_state(const im_tpc_t *dev);

/**
 * @brief Read the status recorded by the most recent operation.
 * @param dev TPC middleware device.
 * @return Recorded status; NULL returns IM_ERR_INVALID_PARAM.
 * @note This is a lock-free status snapshot.
 */
error_code_t im_tpc_get_last_status(const im_tpc_t *dev);

/**
 * @brief Read accumulated TPC error flags.
 * @param dev TPC middleware device.
 * @return ORed im_tpc_error_t flags; NULL returns IM_TPC_ERROR_INTERNAL.
 * @note This is a lock-free error snapshot.
 */
uint32_t im_tpc_get_error(const im_tpc_t *dev);

/**
 * @brief Take a coherent snapshot of print progress.
 * @param dev TPC middleware device.
 * @param progress_out Destination for the progress snapshot.
 * @return IM_OK on success, otherwise IM_ERR_INVALID_PARAM.
 * @note Do not call from an ISR because the snapshot may wait for an in-flight
 * task-context progress update to finish.
 */
error_code_t im_tpc_get_progress(const im_tpc_t *dev,
                                 im_tpc_progress_t *progress_out);

/**
 * @brief Request a HAL register dump for one TPC hardware instance.
 * @param instance TPC hardware instance to dump; only IM_TPC_INSTANCE_0 is
 * supported.
 * @return IM_OK when the HAL dump completed, otherwise an SDK error code.
 * @note This thread-context diagnostic API creates only a temporary HAL
 * software handle and does not call im_tpc_init(), claim the instance, or
 * modify TPC configuration. Detailed output is produced by
 * hal_tpc_regs_dump() through the configured log backend, so its availability
 * follows the HAL debug-helper configuration.
 */
error_code_t im_tpc_regs_dump(im_tpc_instance_t instance);

#ifdef __cplusplus
}
#endif

#endif /* IM_TPC_H */
