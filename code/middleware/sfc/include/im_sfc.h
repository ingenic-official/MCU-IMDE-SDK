/**
 * @file im_sfc.h
 * @brief Common synchronous SFC middleware initialization APIs.
 */
#ifndef IM_SFC_H
#define IM_SFC_H

#include <stdbool.h>
#include <stdint.h>

#include "hal_sfc.h"
#include "im_error.h"
#include "os/thread_waiter.h"

/** @brief Default timeout for one synchronous SFC transaction. */
#define IM_SFC_DEFAULT_TIMEOUT_MS             (3000U)

/** @brief Bus clock ceiling for quad-enabled parts, shared by both engines. */
#define IM_SFC_CLOCK_MAX_QUAD_HZ              (104U * 1000000U)

/** @brief Bus clock ceiling for parts kept in standard SPI mode. */
#define IM_SFC_CLOCK_MAX_STANDARD_HZ          (50U * 1000000U)

/** @brief Maximum scatter-gather segments per DMA descriptor chain. */
#define IM_SFC_DMA_SEGMENT_MAX                (64U)

/** @brief Initial size of the middleware-owned DMA bounce buffer in bytes;
 *  covers one page plus spare of the largest built-in NAND part. */
#define IM_SFC_DMA_BOUNCE_SIZE                (4096U + 256U)

/** @brief Smallest data phase moved by DMA instead of the CPU FIFO. */
#define IM_SFC_DMA_MIN_LENGTH                 (1024U)

/** @brief Default XIP continuous-read command (quad I/O fast read, 1-4-4). */
#define IM_SFC_XIP_DEFAULT_COMMAND            (0xEBU)

/** @brief Default XIP read-phase dummy cycles. */
#define IM_SFC_XIP_DEFAULT_DUMMY_CYCLES       (4U)

/** @brief Default sampling-delay code used when the caller leaves it unset. */
#define IM_SFC_DEFAULT_SAMPLE_DELAY            (4U)
#ifdef __cplusplus
extern "C" {
#endif

/** Common SFC middleware lifecycle state. */
typedef enum {
    IM_SFC_STATE_UNINITIALIZED = 0U, /**< The middleware has not been initialized. */
    IM_SFC_STATE_READY = 1U,         /**< The SFC instance is initialized and accepts transactions. */
    IM_SFC_STATE_BUSY = 2U,          /**< The middleware is configuring, preparing or cleaning up. */
    IM_SFC_STATE_WORKING = 3U,       /**< A synchronous hardware transaction is currently active. */
    IM_SFC_STATE_ERROR = 4U,         /**< The SFC middleware is in an invalid runtime state. */
    IM_SFC_STATE_XIP = 5U,           /**< XIP continuous-read mode is active; normal transactions are rejected. */
} im_sfc_state_t;

/** Common SFC middleware initialization configuration. */
typedef struct {
    hal_sfc_device_config_t device_config; /**< Device-wide timing, sampling and inactive-level configuration. */
    hal_sfc_clock_config_t clock;          /**< SFC clock binding and default rate applied by im_sfc_init(). */
    uint16_t poll_time;                    /**< Global interval counter between hardware status polling operations. */
    bool use_irq;                          /**< Register the SFC IRQ during init; each transfer auto-selects IRQ vs polling by runtime availability. */
} im_sfc_config_t;

/** Board-dependent SFC timing and pin-idle configuration. */
typedef struct {
    uint8_t sample_delay_init;            /**< Sampling delay at the initialization clock. */
    uint8_t sample_delay_work;            /**< Sampling delay at the working clock; 0 selects the SDK default. */
    hal_sfc_level_t ce_inactive_level;    /**< CE pin idle level. */
    hal_sfc_level_t hold_inactive_level;  /**< HOLD pin idle level. */
    hal_sfc_level_t wp_inactive_level;    /**< WP pin idle level. */
} im_sfc_board_config_t;

/** One scatter-gather segment of a DMA descriptor chain. */
typedef struct {
    void *buffer;      /**< Data buffer moved by one descriptor entry. */
    uint32_t length;   /**< Number of data bytes moved for this segment. */
} im_sfc_dma_segment_t;

/** Common SFC XIP continuous-read mode configuration. */
typedef struct {
    hal_sfc_direct_phase_config_t read_phase; /**< Continuous-read phase; address_width is the whole address field, Flash address bytes plus the one mode byte (4 for a 3-byte Flash address). */
    uint8_t mode_bits;                        /**< GLB1.MODE_BIT continuous-read mode bits sent by hardware; defaults to 0xA0. */
    uint8_t preset_cdt_index;                 /**< CDT slot of the re-entry preset; 0 is invalid. */
    uint16_t exit_command;                    /**< Exit-frame command; defaults to 0xFF. */
} im_sfc_xip_config_t;

/** Data buffers and segments of one synchronous transaction. Both command
 *  engines carry this sub-structure inside their own request, the way the HAL
 *  carries hal_sfc_data_transfer_config_t in both execution configurations. */
typedef struct {
    const uint8_t *tx_buffer;                   /**< Write-data buffer for CPU or direct-address DMA. */
    uint8_t *rx_buffer;                         /**< Read-data buffer for CPU or direct-address DMA. */
    const im_sfc_dma_segment_t *dma_segments;   /**< Descriptor DMA segments; NULL when descriptor mode is disabled. */
    uint32_t dma_segment_count;                 /**< Segment count: 0 when descriptor mode is disabled, otherwise 1 through IM_SFC_DMA_SEGMENT_MAX. */
} im_sfc_data_buffers_t;

/** One synchronous CDT transaction request. */
typedef struct {
    hal_sfc_cdt_execution_config_t execution;   /**< CDT execution operands and data-path configuration. */
    im_sfc_data_buffers_t buffers;              /**< Data buffers and segments of this request. */
} im_sfc_cdt_transfer_t;

/** One synchronous direct-mode transaction request; mirrors the CDT request. */
typedef struct {
    hal_sfc_direct_transfer_config_t execution; /**< Phase table, direction and data-path configuration. */
    im_sfc_data_buffers_t buffers;              /**< Data buffers and segments of this request. */
} im_sfc_direct_transfer_t;

/** Runtime context used by the Common SFC synchronous transaction path. */
typedef struct {
    const uint8_t *tx_buffer;                   /**< Source buffer used by CPU FIFO transmit requests. */
    uint8_t *rx_buffer;                         /**< Destination buffer used by CPU FIFO receive requests. */
    uint32_t transfer_length;                   /**< Number of data bytes configured for the active transaction. */
    volatile uint32_t transferred_length;       /**< Number of valid data bytes already moved through the CPU FIFO. */
    hal_sfc_operation_mode_t operation_mode;    /**< Operation mode of the active transaction. */
    volatile error_code_t result;               /**< Result reported when the active transaction completes. */
    volatile uint32_t error_status;             /**< HAL_SFC_STATUS_* error flags for the active transaction. */
} im_sfc_transfer_context_t;

/** Opaque middleware-owned DMA descriptor storage. */
typedef struct im_sfc_dma_descriptor im_sfc_dma_descriptor_t;

/**
 * @brief Common SFC middleware object. Allocate one zero-initialized object for SFC.
 * @warning Allocate one object per active SFC controller and do not modify its
 *          fields directly; use the public accessors for runtime state.
 * @note This object does not serialize concurrent callers. NOR or NAND middleware
 *       must serialize each complete Flash operation with its device lock.
 */
typedef struct im_sfc {
    /* User-visible configuration snapshots. Read-only after im_sfc_init() /
     * im_sfc_xip_enable(). */
    im_sfc_config_t config;             /**< Initialization policy snapshot copied during im_sfc_init(). */
    im_sfc_xip_config_t xip_config;     /**< Snapshot of the active XIP configuration. */

    /* Internal HAL handle and transfer resources. */
    hal_sfc_handle_t hal_handle;        /**< HAL handle bound to the G32S10 SFC register block. */
    thread_waiter_t waiter;             /**< Waiter used by the synchronous transaction path. */
    im_sfc_transfer_context_t transfer; /**< Runtime data and result context for the active transaction. */
    im_sfc_dma_descriptor_t *dma_descriptor; /**< Middleware-owned DMA descriptor chain storage, IM_SFC_DMA_SEGMENT_MAX entries. */
    uint8_t *dma_bounce;                /**< Middleware-owned bounce buffer for a caller buffer that is not cache-line aligned. */
    uint32_t dma_bounce_size;           /**< Allocated size of dma_bounce in bytes. */
    bool irq_registered;                /**< Whether the platform SFC IRQ handler remains registered. */
    bool xip_reentry;                   /**< Set after the first completed XIP exit; the next enable runs the preset first. */

    /* Internal state exposed through im_sfc_get_state(). */
    volatile im_sfc_state_t state;      /**< Current middleware lifecycle state. */
} im_sfc_t;

/**
 * @brief Fill a Common SFC initialization configuration with SDK default values.
 * @param config_out Initialization configuration to fill.
 * @return IM_OK on success, or IM_ERR_INVALID_PARAM if config_out is NULL.
 * @note The caller can override fields in config_out before calling im_sfc_init().
 */
error_code_t im_sfc_config_default(im_sfc_config_t *config_out);

/**
 * @brief Initialize the Common SFC middleware and its HAL instance.
 * @param sfc Zero-initialized middleware object to initialize.
 * @param config Initialization configuration copied into the object.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM for invalid parameters,
 *         IM_ERR_INVALID_STATE when the object is in the error state,
 *         IM_ERR_NO_MEMORY when the internal DMA resources cannot be
 *         allocated, IM_ERR_BUSY when the object or controller is active, or an
 *         IRQ control error when use_irq is true.
 * @note The object must be zero-initialized and config normally filled with
 *       im_sfc_config_default() first; re-initialization requires
 *       im_sfc_deinit(). With use_irq the SFC IRQ is registered but stays
 *       masked until a transaction starts.
 * @note The config.clock gate and rate are applied (zero keeps the current
 *       rate); the clock stays enabled after deinit and its lifetime belongs
 *       to the caller.
 */
error_code_t im_sfc_init(im_sfc_t *sfc, const im_sfc_config_t *config);

/**
 * @brief Flash-side timing constraints applied together with a new bus clock.
 * @note The ns values come from the Flash description and are converted against
 *       the clock that is actually programmed.
 */
typedef struct {
    uint32_t hold_ns;     /**< CS hold time (tCHSH). */
    uint32_t setup_ns;    /**< CS setup time (tSLCH). */
    uint32_t deselect_ns; /**< CS deselect interval (tSHSL). */
    uint8_t sample_delay; /**< Sampling delay for the new clock. */
} im_sfc_clock_timing_t;

/**
 * @brief Switch the SFC bus clock and re-derive the device encodings.
 * @param sfc Initialized Common SFC middleware object.
 * @param rate_hz Requested SFC bus clock in Hz; zero only reads the current rate.
 * @param timing Timing and sampling delay to apply, or NULL to keep the current
 *               device encodings.
 * @param actual_hz_out Optional pointer to receive the resulting bus clock in Hz.
 * @return IM_OK on success, or IM_ERR_INVALID_PARAM, IM_ERR_NOT_READY,
 *         IM_ERR_INVALID_STATE, IM_ERR_BUSY, or a CPM clock error as applicable.
 * @note Recomputes the CE hold, setup and deselect encodings from the actual
 *       clock, so the device configuration stays consistent with the new rate.
 * @note This is the only runtime path that updates the device configuration:
 *       the board wiring and device protocol fields of
 *       hal_sfc_device_config_t (command/status width and byte order, inactive
 *       levels, active-low clock, sampling edge) are fixed by
 *       im_sfc_init()'s configuration and have no runtime setter.
 */
error_code_t im_sfc_clock_config(im_sfc_t *sfc,
                                 uint32_t rate_hz,
                                 const im_sfc_clock_timing_t *timing,
                                 uint32_t *actual_hz_out);

/**
 * @brief Configure one SFC command descriptor table entry.
 * @param sfc Initialized Common SFC middleware object.
 * @param entry_index CDT entry index from 0 through HAL_SFC_CDT_COMMAND_INDEX_MAX.
 * @param config Configuration of the four-word CDT entry.
 * @return IM_OK on success, or IM_ERR_INVALID_PARAM, IM_ERR_NOT_READY,
 *         IM_ERR_INVALID_STATE, IM_ERR_BUSY, or an SFC HAL error as applicable.
 * @note This function validates one entry only. The NOR or NAND middleware remains
 *       responsible for constructing a valid complete command chain.
 */
error_code_t im_sfc_cdt_entry_config(im_sfc_t *sfc,
                                     uint8_t entry_index,
                                     const hal_sfc_cdt_entry_config_t *config);

/**
 * @brief Execute one synchronous CDT transaction through the CPU FIFO or DMA.
 * @param sfc Initialized Common SFC middleware object.
 * @param transfer CDT execution operands plus transfer.buffers; leave the
 *        buffers zeroed when execution.data_enabled is false.
 * @param timeout_ms Completion timeout in milliseconds; zero selects
 *        IM_SFC_DEFAULT_TIMEOUT_MS.
 * @return IM_OK on success, otherwise IM_ERR_INVALID_PARAM, IM_ERR_NOT_READY,
 *         IM_ERR_INVALID_STATE, IM_ERR_BUSY, IM_ERR_TIMEOUT or an SFC HAL error.
 * @note Phases come from the CDT chain starting at execution.command_index;
 *       execution.data_enabled toggles the data phase, which uses the
 *       direction-selected buffer (CPU FIFO or direct-address DMA) or
 *       dma_segments (descriptor DMA). Use im_sfc_direct_transfer() for a phase
 *       table that is not stored in the CDT.
 * @note DMA operands must be cache-line aligned with line-multiple length
 *       (direct address), or 1..IM_SFC_DMA_SEGMENT_MAX line-aligned, physically
 *       contiguous segments summing to the transfer length (descriptor); raw
 *       DMA address fields stay zero. Buffers and their cache lines belong
 *       exclusively to the SFC until this returns, which blocks and must not be
 *       called from interrupt context.
 */
error_code_t im_sfc_cdt_transfer(im_sfc_t *sfc,
                                 const im_sfc_cdt_transfer_t *transfer,
                                 uint32_t timeout_ms);

/**
 * @brief Execute one synchronous direct-mode transaction through the CPU FIFO or DMA.
 * @param sfc Initialized Common SFC middleware object.
 * @param transfer Phase table, direction and transfer.buffers; leave length,
 *        buffers and segments zeroed when no phase moves data.
 * @param timeout_ms Completion timeout in milliseconds; zero selects
 *        IM_SFC_DEFAULT_TIMEOUT_MS.
 * @return IM_OK on success, otherwise IM_ERR_INVALID_PARAM, IM_ERR_NOT_READY,
 *         IM_ERR_INVALID_STATE, IM_ERR_BUSY, IM_ERR_TIMEOUT or an SFC HAL error.
 * @note Phases come from the request instead of the CDT: execution.phase_count
 *       phases (1..HAL_SFC_PHASE_COUNT, single or multi) are programmed into
 *       the phase table and at most one of them moves data; the HAL validates
 *       the table. Data-path and blocking rules match im_sfc_cdt_transfer().
 */
error_code_t im_sfc_direct_transfer(im_sfc_t *sfc,
                                    const im_sfc_direct_transfer_t *transfer,
                                    uint32_t timeout_ms);

/**
 * @brief Whether a caller buffer can be handed to the DMA engine as it stands.
 * @param buffer Buffer start address.
 * @param length Number of data bytes.
 * @return true when the buffer owns every cache line it covers: line-aligned
 *         start and line-multiple length.
 * @note A buffer that fails this test is bounced by the device engines instead.
 */
bool im_sfc_dma_buffer_alignment_is_valid(const void *buffer, uint32_t length);

/**
 * @brief Select the data path of one data phase.
 * @param length Number of data bytes moved by the phase; 0 for phases without data.
 * @return HAL_SFC_OPERATION_DMA for length >= IM_SFC_DMA_MIN_LENGTH, else
 *         HAL_SFC_OPERATION_CPU.
 * @note Called by the device engines, so callers make no data-path decision;
 *       the threshold is a performance knob only and every path works at any size.
 */
hal_sfc_operation_mode_t im_sfc_data_path_select(uint32_t length);

/**
 * @brief Grow the middleware-owned bounce buffer to at least @p min_size bytes.
 * @param sfc Middleware instance in the IM_SFC_STATE_READY state.
 * @param min_size Required capacity in bytes; rounded up to one cache line.
 * @return IM_OK, IM_ERR_NO_MEMORY, IM_ERR_INVALID_PARAM if sfc is NULL, or
 *         IM_ERR_NOT_READY / IM_ERR_BUSY outside the READY state.
 * @note Called once by the NAND engine after the chip is detected, so the
 *       buffer it replaces is never in use; it never shrinks.
 */
error_code_t im_sfc_dma_bounce_resize(im_sfc_t *sfc, uint32_t min_size);

/**
 * @brief Fill a Common SFC XIP configuration with default values.
 * @param config_out XIP configuration to fill.
 * @return IM_OK on success, or IM_ERR_INVALID_PARAM if config_out is NULL.
 * @note Presets a 0xEB quad I/O read phase (4 dummy cycles), mode_bits 0xA0 and
 *       exit_command 0xFF; address_width and preset_cdt_index are left 0 and are
 *       set by the NOR layer (address_width = Flash address bytes + mode byte).
 *       Parts needing a two-byte FF exit frame set
 *       exit_command 0xFFFF.
 */
error_code_t im_sfc_xip_config_default(im_sfc_xip_config_t *config_out);

/**
 * @brief Configure and enter XIP continuous-read mode.
 * @param sfc Initialized Common SFC middleware object in the READY state.
 * @param config Continuous-read phase, mode bits and exit command.
 * @return IM_OK on success, or IM_ERR_INVALID_PARAM, IM_ERR_NOT_READY,
 *         IM_ERR_INVALID_STATE, IM_ERR_BUSY, or an SFC HAL error.
 * @note While XIP is active the object is in IM_SFC_STATE_XIP and all normal
 *       transaction APIs are rejected until im_sfc_xip_disable() succeeds.
 * @note config.preset_cdt_index is rewritten from the current config on every
 *       call; re-entry runs the mode byte preset first, the first entry skips it.
 */
error_code_t im_sfc_xip_enable(im_sfc_t *sfc, const im_sfc_xip_config_t *config);

/**
 * @brief Exit XIP continuous-read mode and restore normal mode.
 * @param sfc Common SFC middleware object in the XIP state.
 * @param timeout_ms Completion timeout in milliseconds; zero selects
 *        IM_SFC_DEFAULT_TIMEOUT_MS.
 * @return IM_OK on success, or IM_ERR_INVALID_PARAM, IM_ERR_NOT_READY,
 *         IM_ERR_INVALID_STATE, IM_ERR_TIMEOUT, or an SFC HAL error.
 * @note Failure before the XIP exit completes leaves the object in
 *       IM_SFC_STATE_XIP (retry or abandon with im_sfc_deinit()); a later
 *       failure enters IM_SFC_STATE_ERROR (recover with im_sfc_deinit()).
 * @note Blocks until the exit completes and must not be called from interrupt
 *       context. The exit frame keeps the XIP transfer mode and restores the
 *       normal command environment without an SFC soft reset.
 */
error_code_t im_sfc_xip_disable(im_sfc_t *sfc, uint32_t timeout_ms);

/**
 * @brief Deinitialize Common SFC and soft-reset the HAL instance.
 * @param sfc Initialized middleware object.
 * @return IM_OK on success, or IM_ERR_INVALID_PARAM, IM_ERR_NOT_READY,
 *         IM_ERR_BUSY while a transfer is active or while the controller has
 *         not released XIP_EN/WORKING yet, or an IRQ control error while the
 *         SFC IRQ is registered.
 * @note May be retried from IM_SFC_STATE_ERROR to complete recovery. Deinit
 *       from IM_SFC_STATE_XIP exits XIP first and returns IM_ERR_BUSY until
 *       the controller releases XIP_EN/WORKING. Call from non-XIP memory with
 *       all XIP-window accesses stopped.
 */
error_code_t im_sfc_deinit(im_sfc_t *sfc);

/**
 * @brief Read the current Common SFC middleware runtime state.
 * @param sfc Common SFC middleware object.
 * @return Current runtime state; a NULL object returns IM_SFC_STATE_UNINITIALIZED.
 */
im_sfc_state_t im_sfc_get_state(const im_sfc_t *sfc);

#ifdef __cplusplus
}
#endif

#endif /* IM_SFC_H */
