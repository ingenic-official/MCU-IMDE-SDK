/**
 * @file im_can.h
 * @brief Transfer-oriented CAN middleware APIs for supported CAN devices.
 *
 * The middleware provides polling, interrupt, and DMA transfer modes on top of
 * the CAN HAL. It owns CAN frame validation and DLC conversion, timing-table
 * lookup, SoC IRQ registration, DMA resources, RX queues, timeout handling,
 * error recovery, statistics, and application event callbacks.
 *
 * The public transfer and receive APIs are synchronous. IRQ and DMA modes use
 * the configured hardware backends internally and wait for their completion
 * before returning from the public call.
 */
#ifndef IM_CAN_H
#define IM_CAN_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "hal_can.h"
#include "im_dma.h"
#include "im_error.h"
#include "im_timeout.h"
#include "os/thread_waiter.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Minimum caller-provided RX DMA ring size, in bytes. */
#define IM_CAN_RX_DMA_MIN_BUFFER_SIZE 256U
/** @brief Required alignment for the caller-provided RX DMA ring, in bytes. */
#define IM_CAN_RX_DMA_BUFFER_ALIGN HAL_DMA_DESCRIPTOR_ALIGN
/**
 * @brief Conservative byte budget used to derive RX frames per DMA cycle.
 * @note Must be at least the largest CAN FD DMA frame image (72 bytes).
 */
#define IM_CAN_RX_DMA_FRAME_BUDGET_SIZE 128U
/** @brief Number of equal cyclic segments used by CAN RX DMA. */
#define IM_CAN_RX_DMA_SEGMENT_COUNT 1U
/** @brief Number of equal linked segments used by CAN TX DMA. */
#define IM_CAN_TX_DMA_SEGMENT_COUNT 1U
/** @brief Default arbitration-phase bitrate used by the timing table. */
#define IM_CAN_DEFAULT_NOMINAL_BITRATE 1000000U
/** @brief Default FD data-phase bitrate used by the timing table. */
#define IM_CAN_DEFAULT_DATA_BITRATE 1000000U
/** @brief Maximum data payload length for a Classic CAN frame, in bytes. */
#define IM_CAN_CLASSIC_MAX_DATA_LEN 8U
/** @brief Maximum data payload length for a CAN FD frame, in bytes. */
#define IM_CAN_MAX_DATA_LEN 64U
/** @brief Largest valid standard CAN identifier. */
#define IM_CAN_STD_ID_MAX ((uint32_t)0x000007FFUL)
/** @brief Largest valid extended CAN identifier. */
#define IM_CAN_EXT_ID_MAX ((uint32_t)0x1FFFFFFFUL)
/** @brief Filter mask value that ignores all identifier bits. */
#define IM_CAN_FILTER_ACCEPT_ALL IM_CAN_EXT_ID_MAX

/** @brief CAN middleware device object forward declaration. */
typedef struct im_can im_can_t;

/**
 * @brief Application-level CAN frame.
 *
 * On TX, the middleware validates this structure, derives DLC from `len` for
 * data frames, and may pad a non-canonical CAN FD length to the next legal
 * wire length. On RX, the middleware fills the structure from the received
 * raw frame image.
 */
typedef struct {
    /** Standard or extended CAN identifier. */
    uint32_t id;
    /** Application payload length for TX or decoded wire length for RX. */
    uint32_t len;
    /** Received DLC code; for TX this is used only by Classic remote frames. */
    uint32_t dlc;
    /** True for a 29-bit extended identifier, false for an 11-bit identifier. */
    bool is_extended;
    /** True for a remote request frame. Remote frames cannot use CAN FD. */
    bool is_remote;
    /** True for a CAN FD frame. */
    bool is_fd;
    /** True to request bit-rate switching; valid only for CAN FD data frames. */
    bool brs;
    /** Received error-state indicator; ignored when encoding a TX frame. */
    bool esi;
    /** RX acceptance-filter index reported by hardware; unused for TX. */
    uint32_t filter_match;
    /** Payload bytes. Only the first `len` bytes are meaningful. */
    uint8_t data[IM_CAN_MAX_DATA_LEN];
} im_can_frame_t;

/**
 * @brief CAN acceptance-filter identifier and mask.
 *
 * A mask bit of zero compares the corresponding identifier bit; a mask bit of
 * one ignores it. Use `mask = 0` for an exact identifier match and
 * `IM_CAN_FILTER_ACCEPT_ALL` to accept every identifier.
 */
typedef struct {
    /** Identifier value to compare against received frames. */
    uint32_t id;
    /** 29-bit compare/ignore mask. */
    uint32_t mask;
} im_can_filter_t;

/**
 * @brief CAN middleware transfer execution mode.
 */
typedef enum {
    /** The calling thread services the controller and waits by polling status. */
    IM_CAN_TRANSFER_POLLING = 0,
    /** The CAN IRQ services completion and RX delivery; public calls still wait synchronously. */
    IM_CAN_TRANSFER_IRQ,
    /** DMA services the configured TX/RX path; public calls still wait synchronously. */
    IM_CAN_TRANSFER_DMA,
} im_can_transfer_mode_t;

/**
 * @brief CAN middleware runtime state.
 */
typedef enum {
    /** Device is not initialized or has been deinitialized. */
    IM_CAN_STATE_RESET = 0,
    /** Device is initialized and ready for a transfer. */
    IM_CAN_STATE_READY,
    /** A TX operation is currently active. */
    IM_CAN_STATE_BUSY,
    /** The most recent TX or control operation failed. */
    IM_CAN_STATE_ERROR,
    /** The most recent TX operation was aborted after a timeout. */
    IM_CAN_STATE_TIMEOUT,
    /** Hardware entered bus-off and transfers are rejected until recovery. */
    IM_CAN_STATE_BUS_OFF,
} im_can_state_t;

/**
 * @brief Events reported through im_can_callback_t.
 */
typedef enum {
    /** A received frame was placed in the configured RX queue or DMA ring. */
    IM_CAN_EVENT_RX_READY = 0,
    /** A TX request completed successfully. */
    IM_CAN_EVENT_TX_DONE,
    /** The RX path discarded data or hardware reported an RX overrun. */
    IM_CAN_EVENT_RX_OVERFLOW,
    /** A middleware, DMA, or controller operation failed. */
    IM_CAN_EVENT_ERROR,
    /** A finite wait expired and an operation was aborted or ended. */
    IM_CAN_EVENT_TIMEOUT,
    /** The controller entered bus-off. */
    IM_CAN_EVENT_BUS_OFF,
    /** The middleware observed or completed recovery from bus-off. */
    IM_CAN_EVENT_RECOVERED,
    /** The controller reached its error-warning threshold. */
    IM_CAN_EVENT_ERROR_WARNING,
    /** The controller entered the error-passive state. */
    IM_CAN_EVENT_ERROR_PASSIVE,
    /** The controller lost arbitration. */
    IM_CAN_EVENT_ARBITRATION_LOST,
    /** The controller reported a CAN bus error. */
    IM_CAN_EVENT_BUS_ERROR,
} im_can_event_t;

/**
 * @brief Cumulative CAN middleware counters.
 */
typedef struct {
    /** Number of frames successfully delivered through im_can_receive(). */
    uint32_t rx_frames;
    /** Number of frames successfully transmitted. */
    uint32_t tx_frames;
    /** Number of frames dropped by the IRQ RX queue or hardware RX overrun. */
    uint32_t rx_overflows;
    /** Number of unread DMA RX windows dropped because the ring overflowed. */
    uint32_t dma_overflows;
    /** Number of DMA RX update or restart failures. */
    uint32_t dma_errors;
    /** Number of error-warning events observed. */
    uint32_t error_warnings;
    /** Number of error-passive events observed. */
    uint32_t error_passive;
    /** Number of arbitration-lost events observed. */
    uint32_t arbitration_lost;
    /** Number of CAN bus-error events observed. */
    uint32_t bus_errors;
    /** Number of bus-off entries observed. */
    uint32_t bus_off;
    /** Number of successful recoveries from bus-off. */
    uint32_t recoveries;
} im_can_stats_t;

/**
 * @brief CAN middleware event callback.
 * @param dev CAN middleware device that generated the event.
 * @param event Event being reported.
 * @param user_data Application context from im_can_config_t::user_data.
 * @note In IRQ and DMA modes this callback may execute in interrupt context.
 *       The callback must not block or call a blocking CAN API.
 */
typedef void (*im_can_callback_t)(im_can_t *dev,
                                  im_can_event_t event,
                                  void *user_data);

/**
 * @brief Module clock selection resolved for one requested CAN clock.
 * @note The CAN clock chain is: parent clock -> CAN clock divider (1 through
 *       256) -> CANCLK -> CAN bit-timing prescaler. im_can_clock_plan_get()
 *       fills this structure without touching any register; the middleware
 *       programs it during im_can_init().
 */
typedef struct {
    /** Parent clock selected for the CAN module clock. */
    hal_cpm_id_t parent;
    /** Rate of the selected parent, in Hz. */
    uint32_t parent_rate_hz;
    /** Resulting CAN module clock (CANCLK) rate, in Hz. */
    uint32_t module_clock_hz;
    /** CAN clock divider, 1 through 256; CANCLK = parent_rate_hz / divider. */
    uint32_t divider;
} im_can_clock_plan_t;

/**
 * @brief CAN middleware initialization configuration.
 * @note Initialize this structure with im_can_config_struct_init() before
 *       overriding fields. The structure is copied by im_can_init(), but the
 *       RX queue and DMA buffer storage remain owned by the caller.
 */
typedef struct {
    /** CAN HAL configuration, including instance, clock, timing, and CAN FD mode. */
    hal_can_config_t hal_config;
    /**
     * True lets the middleware pick the module clock parent and divider for
     * hal_config.module_clock_hz and require that exact rate. This overwrites
     * hal_config.module_clock_parent, including a parent explicitly set by
     * the caller. False keeps hal_config.module_clock_parent and the HAL
     * divider rounding.
     * im_can_config_struct_init() enables this only when the CPM driver talks
     * to the hardware: a CONFIG_CPM_ENABLE_STUB build cannot read the clock
     * tree, so it defaults to false there. To use the parent selected by the
     * caller, set this field to false after im_can_config_struct_init().
     */
    bool use_clock_plan;
    /** True selects timing-table lookup; false uses hal_config.timing unchanged. */
    bool use_timing_table;
    /** Requested arbitration-phase bitrate used as the timing-table key, in bit/s. */
    uint32_t nominal_bitrate;
    /** Requested FD data-phase bitrate used as the timing-table key, in bit/s. */
    uint32_t data_bitrate;
    /** TX execution mode used by im_can_transfer(). */
    im_can_transfer_mode_t tx_mode;
    /** RX execution mode used by im_can_receive(). */
    im_can_transfer_mode_t rx_mode;
    /** Optional SoC IRQ registration name; the IRQ ID is derived from the CAN instance. */
    const char *irq_name;
    /** Caller-owned frame queue required when rx_mode is IM_CAN_TRANSFER_IRQ. */
    im_can_frame_t *rx_queue;
    /** Number of entries in rx_queue; must be nonzero for IRQ RX. */
    uint32_t rx_queue_count;
    /** Caller-owned byte ring required when rx_mode is IM_CAN_TRANSFER_DMA. */
    uint8_t *rx_dma_buffer;
    /**
     * Size of rx_dma_buffer in bytes; must be at least the minimum and a
     * multiple of IM_CAN_RX_DMA_FRAME_BUDGET_SIZE.
     */
    uint32_t rx_dma_buffer_size;
    /** True to perform SDK cache maintenance for middleware-owned DMA operations. */
    bool manage_dma_cache;
    /** Optional transfer, error, overflow, bus, and recovery callback. */
    im_can_callback_t callback;
    /** Application context passed unchanged to callback. */
    void *user_data;
} im_can_config_t;

/**
 * @brief CAN middleware device object.
 * @warning Allocate one object per active CAN controller and do not modify its
 *          fields directly. Use the public accessors for runtime state.
 */
struct im_can {
    /* User-visible configuration snapshot. Read-only after im_can_init(). */
    im_can_config_t config;

    /* Internal CAN HAL handle. */
    hal_can_handle_t hal_handle;

    /* Internal DMA middleware requests and completion-wait resources. */
    im_dma_t tx_dma;
    im_dma_t rx_dma;
    thread_waiter_t tx_waiter;
    thread_waiter_t tx_dma_waiter;
    thread_waiter_t rx_waiter;

    /* Internal DMA-visible TX frame storage. */
    hal_can_frame_image_t tx_dma_image
        __attribute__((aligned(HAL_DMA_DESCRIPTOR_ALIGN)));

    /* Internal DMA ring positions and TX peripheral address. */
    uintptr_t rx_dma_read_addr;
    uintptr_t rx_dma_start_addr;
    uintptr_t rx_dma_end_addr;
    uintptr_t tx_dma_address;
    volatile uint32_t rx_dma_event_seq;
    volatile uint32_t rx_dma_consumed_event_seq;
    uint32_t rx_dma_frames_per_cycle;
    uint32_t rx_dma_consumed_in_cycle;

    /* Internal IRQ RX queue positions and sticky error history. */
    volatile uint32_t rx_queue_read;
    volatile uint32_t rx_queue_write;
    volatile uint32_t rx_drop_count;
    volatile uint32_t error_flags;

    /* Counters and state exposed through the accessor APIs. */
    im_can_stats_t stats;
    volatile im_can_state_t state;
    volatile error_code_t last_status;
    volatile bool tx_busy;
    volatile bool tx_dma_complete;
    volatile bool rx_dma_overflow;
    volatile bool rx_dma_failed;
    volatile bool closing;

    /* Internal resource ownership flags. */
    bool tx_dma_requested;
    bool rx_dma_requested;
    bool irq_registered;
    bool irq_enabled;
    bool owner_claimed;
};

/**
 * @brief Fill a CAN middleware configuration with default values.
 * @param config Configuration structure to initialize.
 * @note The default mode is IM_CAN_TRANSFER_POLLING, timing-table lookup is
 *       enabled, the nominal/data bitrate is 1 Mbps, DMA cache management is
 *       enabled, and the middleware selects the module clock parent and
 *       divider itself (use_clock_plan = true; false in a
 *       CONFIG_CPM_ENABLE_STUB build).
 * @note Passing NULL has no effect.
 */
void im_can_config_struct_init(im_can_config_t *config);

/**
 * @brief Resolve the CAN module clock parent and divider for one CANCLK.
 * @param module_clock_hz Requested CANCLK rate in Hz; must be nonzero.
 * @param plan_out Output clock plan. Must not be NULL.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM on a bad argument,
 *         IM_ERR_NOT_READY when the clock tree cannot be read (for example a
 *         CONFIG_CPM_ENABLE_STUB build), or IM_ERR_UNSUPPORTED when no parent
 *         can produce the requested rate exactly.
 * @note Candidates are tried in this order and the first exact match wins:
 *       EXCLK, MPLL, then SCLK_A. SCLK_A is skipped when it is only a copy of
 *       EXCLK or when it is stopped. A candidate is accepted only when
 *       CANCLK <= parent, parent % CANCLK == 0 and the divider is 1 through
 *       256. The function never programs a PLL and never rounds down to a
 *       lower bitrate: an unreachable rate is an error, not a fallback.
 * @note Reading the EXCLK and SCLK_A rates depends on EXTAL_CLOCK_HZ, while
 *       the MPLL rate is read from the PLL registers, so a stopped MPLL is
 *       skipped automatically.
 */
error_code_t im_can_clock_plan_get(uint32_t module_clock_hz,
                                   im_can_clock_plan_t *plan_out);

/**
 * @brief Clear a CAN frame structure before filling or reusing it.
 * @param frame Frame structure to clear.
 * @note Passing NULL has no effect.
 */
void im_can_frame_struct_init(im_can_frame_t *frame);

/**
 * @brief Fill a CAN filter structure with accept-all defaults.
 * @param filter Filter structure to initialize.
 * @note Passing NULL has no effect. Set `mask = 0` after initialization for
 *       an exact identifier filter.
 */
void im_can_filter_struct_init(im_can_filter_t *filter);

/**
 * @brief Initialize a CAN middleware device and its selected resources.
 * @param dev CAN middleware device object to initialize.
 * @param config Initialization configuration copied into the device object.
 * @return IM_OK on success, otherwise an error code.
 * @note Board CAN pinmux and external transceiver setup must be complete
 *       before initialization. CAN IRQ resources are registered when either
 *       transfer direction uses IRQ or DMA. Selected DMA directions request
 *       IM DMA services; private DMA context and descriptor allocation may
 *       return IM_ERR_NO_MEMORY.
 * @note The caller retains ownership of rx_queue and rx_dma_buffer. Their
 *       storage must remain valid until im_can_deinit() returns.
 */
error_code_t im_can_init(im_can_t *dev, const im_can_config_t *config);

/**
 * @brief Deinitialize a CAN middleware device and release owned resources.
 * @param dev Initialized CAN middleware device.
 * @return IM_OK on success, otherwise the first cleanup error encountered.
 * @note An active TX is aborted before IRQ, DMA, and HAL resources are
 *       released. Caller-owned RX queue and DMA storage are not freed.
 */
error_code_t im_can_deinit(im_can_t *dev);

/**
 * @brief Reset controller error state and restart a recoverable device.
 * @param dev Initialized CAN middleware device in ERROR, TIMEOUT, or BUS_OFF.
 * @return IM_OK on successful recovery, IM_ERR_BUSY while TX is active,
 *         IM_ERR_NOT_READY when the device is not recoverable, or another
 *         error code.
 * @note Recovery temporarily disables the controller and interrupt sources,
 *       resets hardware error state, restarts configured RX DMA, restores the
 *       interrupt mask, and re-enables the controller.
 */
error_code_t im_can_recover(im_can_t *dev);

/**
 * @brief Configure and enable or disable one acceptance filter.
 * @param dev Initialized CAN middleware device.
 * @param index Filter index from 0 through HAL_CAN_FILTER_COUNT - 1.
 * @param filter Identifier and mask to program.
 * @param enable True to enable the filter, false to disable it.
 * @return IM_OK on success, IM_ERR_BUSY while TX is active, or another error
 *         code for invalid parameters or a hardware configuration failure.
 * @note The controller is briefly disabled while the filter is changed. The
 *       caller must externally serialize this operation with send, receive,
 *       recovery, and deinitialization operations.
 */
error_code_t im_can_filter_config(im_can_t *dev,
                                  uint32_t index,
                                  const im_can_filter_t *filter,
                                  bool enable);

/**
 * @brief Send one CAN frame and synchronously obtain its completion result.
 * @param dev Initialized CAN middleware device.
 * @param frame Frame to validate and send. The caller may release it after the
 *        function returns.
 * @param timeout_ms Maximum wait time in milliseconds. Use
 *        IM_TIMEOUT_NO_WAIT_MS to inspect completion once and
 *        IM_TIMEOUT_FOREVER_MS to wait without a time limit.
 * @return IM_OK when transmission completes, IM_ERR_NOT_READY when a no-wait
 *         call has no immediate completion result or the controller is reset
 *         or bus-off, IM_ERR_TIMEOUT when a finite nonzero timeout expires,
 *         IM_ERR_BUSY when another TX is
 *         active, or another error code.
 * @note This is the complete public TX operation. IRQ and DMA modes start the
 *       backend and wait for its completion internally; they do not expose a
 *       separate public start/wait pair.
 * @note A no-wait miss or finite timeout aborts the active transmission.
 */
error_code_t im_can_transfer(im_can_t *dev, const im_can_frame_t *frame, uint32_t timeout_ms);

/**
 * @brief Receive one CAN frame synchronously.
 * @param dev Initialized CAN middleware device.
 * @param frame_out Output frame filled by the middleware on success. Must not
 *        be NULL.
 * @param timeout_ms Maximum wait time in milliseconds. Use
 *        IM_TIMEOUT_NO_WAIT_MS to inspect available data once and
 *        IM_TIMEOUT_FOREVER_MS to wait without a time limit.
 * @return IM_OK when a complete frame is received, IM_ERR_NOT_READY when a
 *         no-wait call finds no complete frame or the controller is reset or
 *         bus-off, IM_ERR_TIMEOUT when a finite nonzero timeout expires, or
 *         another error code.
 * @note In IRQ mode, frames are first collected in the configured RX queue. In
 *       DMA mode, the configured byte ring is decoded on demand.
 */
error_code_t im_can_receive(im_can_t *dev, im_can_frame_t *frame_out, uint32_t timeout_ms);

/**
 * @brief Read the current CAN middleware runtime state.
 * @param dev CAN middleware device.
 * @return Current runtime state. A NULL device returns IM_CAN_STATE_RESET.
 */
im_can_state_t im_can_get_state(const im_can_t *dev);

/**
 * @brief Read the status recorded by the most recent middleware operation.
 * @param dev CAN middleware device.
 * @return Recorded status, or IM_ERR_INVALID_PARAM when dev is NULL.
 */
error_code_t im_can_get_last_status(const im_can_t *dev);

/**
 * @brief Read the number of frames dropped from the configured RX path.
 * @param dev CAN middleware device.
 * @return IRQ queue and DMA ring drop count, or zero when dev is NULL.
 */
uint32_t im_can_get_rx_drop_count(const im_can_t *dev);

/**
 * @brief Read sticky middleware error history.
 * @param dev CAN middleware device.
 * @return HAL_CAN_ERROR_* bits recorded by middleware, or zero when dev is
 *         NULL. This history is independent of the detailed statistics.
 */
uint32_t im_can_get_error_flags(const im_can_t *dev);

/**
 * @brief Clear selected bits from sticky middleware error history.
 * @param dev CAN middleware device.
 * @param error_mask HAL_CAN_ERROR_* bits to clear.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM for a NULL device or an
 *         unsupported error bit.
 * @note This does not clear the cumulative statistics or directly reset the
 *       controller's hardware error counters.
 */
error_code_t im_can_clear_error_flags(im_can_t *dev, uint32_t error_mask);

/**
 * @brief Copy cumulative middleware statistics to caller-owned storage.
 * @param dev CAN middleware device.
 * @param stats_out Destination statistics structure.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM when either pointer is NULL.
 */
error_code_t im_can_get_stats(const im_can_t *dev, im_can_stats_t *stats_out);

#ifdef __cplusplus
}
#endif

#endif /* IM_CAN_H */
