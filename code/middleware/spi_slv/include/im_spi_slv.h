/**
 * @file im_spi_slv.h
 * @brief Transfer-oriented SPI_SLV middleware APIs for G32S10 devices.
 *
 * The middleware provides polling, interrupt, and DMA transfer modes on top of
 * the SPI_SLV HAL. It owns optional SoC interrupt registration, IM DMA
 * requests, FIFO data movement, transfer completion, timeout handling, and
 * continuous interrupt-driven reception.
 *
 * SPI_SLV is a slave controller and cannot generate SCLK. Applications must
 * arm a transfer or continuous reception before the external master asserts
 * chip select and supplies clock edges. Board pinmux and master-side chip
 * select sequencing remain outside this middleware.
 */
#ifndef IM_SPI_SLV_H
#define IM_SPI_SLV_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "hal_spi_slv.h"
#include "im_dma.h"
#include "im_error.h"
#include "os/thread_waiter.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Default timeout used when a timeout argument or configuration value is zero. */
#ifndef IM_SPI_SLV_DEFAULT_TIMEOUT_MS
#define IM_SPI_SLV_DEFAULT_TIMEOUT_MS    1000U
#endif

/** @brief Required TX/RX buffer address alignment for DMA transfers, in bytes. */
#define IM_SPI_SLV_DMA_BUFFER_ALIGN      IM_CACHE_MAX_LINE_SIZE_BYTES

/** @brief SPI_SLV middleware device object forward declaration. */
typedef struct im_spi_slv im_spi_slv_t;

/**
 * @brief SPI_SLV middleware transfer execution mode.
 */
typedef enum {
    /** The calling thread services FIFO data while waiting for completion. */
    IM_SPI_SLV_TRANSFER_POLLING = 0,
    /** The SPI_SLV interrupt path services FIFO data asynchronously. */
    IM_SPI_SLV_TRANSFER_IRQ,
    /** IM DMA services FIFO data and completes the transfer asynchronously. */
    IM_SPI_SLV_TRANSFER_DMA,
} im_spi_slv_transfer_mode_t;

/**
 * @brief SPI_SLV middleware runtime state.
 */
typedef enum {
    /** Device is not initialized or has been deinitialized. */
    IM_SPI_SLV_STATE_RESET = 0,
    /** Device is initialized and ready for a transfer or listen operation. */
    IM_SPI_SLV_STATE_READY,
    /** One fixed-length transfer is currently active. */
    IM_SPI_SLV_STATE_BUSY,
    /** Continuous interrupt-driven reception is active. */
    IM_SPI_SLV_STATE_LISTENING,
    /** The most recent transfer or control operation failed. */
    IM_SPI_SLV_STATE_ERROR,
    /** The most recent transfer was aborted after a timeout. */
    IM_SPI_SLV_STATE_TIMEOUT,
} im_spi_slv_state_t;

/**
 * @brief Events reported through im_spi_slv_callback_t.
 */
typedef enum {
    /** An RX-only or full-duplex transfer completed successfully. */
    IM_SPI_SLV_EVENT_TRANSFER_DONE = 0,
    /** All TX-only frames entered the hardware path, but may not be on the wire yet. */
    IM_SPI_SLV_EVENT_TX_QUEUED,
    /** The active transfer ended because of a HAL, FIFO, IRQ, or DMA error. */
    IM_SPI_SLV_EVENT_TRANSFER_ERROR,
    /** The active transfer was aborted after its wait timeout expired. */
    IM_SPI_SLV_EVENT_TRANSFER_TIMEOUT,
    /** The active transfer or listen operation was explicitly aborted. */
    IM_SPI_SLV_EVENT_TRANSFER_ABORTED,
    /** Continuous RX reached its watermark; call im_spi_slv_read_available(). */
    IM_SPI_SLV_EVENT_RX_READY,
} im_spi_slv_event_t;

/**
 * @brief SPI_SLV middleware event callback.
 * @param dev SPI_SLV middleware device that generated the event.
 * @param event Transfer or continuous-reception event being reported.
 * @param user_data Application context from im_spi_slv_config_t::user_data.
 * @note In IRQ mode this callback may execute in SPI_SLV interrupt context. In
 *       DMA mode completion and error events may execute in DMA interrupt
 *       context. Interrupt-context callbacks must not block, sleep, wait for
 *       locks, or perform slow work.
 * @note For IM_SPI_SLV_EVENT_RX_READY, promptly drain available frames with
 *       im_spi_slv_read_available() or defer only bounded work to avoid FIFO
 *       overflow or repeated interrupts.
 */
typedef void (*im_spi_slv_callback_t)(im_spi_slv_t *dev,
                                      im_spi_slv_event_t event,
                                      void *user_data);

/**
 * @brief SPI_SLV logical hardware instance selected by the middleware.
 */
typedef enum {
    /** The first SPI_SLV instance, mapped internally to SPI_SLV0. */
    IM_SPI_SLV_INSTANCE_0 = 0,
    /** The second SPI_SLV instance, mapped internally to SPI_SLV1. */
    IM_SPI_SLV_INSTANCE_1,
    /** Number of supported SPI_SLV instances. */
    IM_SPI_SLV_INSTANCE_COUNT,
} im_spi_slv_instance_t;

/**
 * @brief SPI_SLV middleware initialization configuration.
 * @note Initialize this structure with im_spi_slv_config_struct_init() before
 *       overriding fields.
 */
typedef struct {
    /** SPI_SLV logical instance selected by the middleware. */
    im_spi_slv_instance_t instance;
    /** HAL protocol configuration, including timing, width, endian, and thresholds. */
    hal_spi_slv_init_config_t hal_config;
    /** Transfer execution mode used by start, wait, and transfer APIs. */
    im_spi_slv_transfer_mode_t transfer_mode;
    /** Default wait timeout; zero selects IM_SPI_SLV_DEFAULT_TIMEOUT_MS. */
    uint32_t timeout_ms;
    /** SoC interrupt ID used only in IM_SPI_SLV_TRANSFER_IRQ mode. */
    uint32_t irq_id;
    /** Optional interrupt registration name; NULL selects the middleware default. */
    const char *irq_name;
    /** Set true to clean and invalidate DMA buffers through the SDK cache API. */
    bool manage_dma_cache;
    /** Optional transfer event callback; required by continuous RX listening. */
    im_spi_slv_callback_t callback;
    /** Application context passed unchanged to callback. */
    void *user_data;
} im_spi_slv_config_t;

/**
 * @brief Read-only snapshot of the SPI_SLV module clock path.
 */
typedef struct {
    /** CPM parent clock normalized by HAL initialization. */
    hal_cpm_id_t module_clock_parent;
    /** Effective CPM module clock in hertz. */
    uint32_t module_clock_hz;
} im_spi_slv_clock_info_t;

/**
 * @brief One fixed-length SPI_SLV transfer request.
 *
 * Direction is selected from the non-NULL buffers: TX-only, RX-only, or
 * full-duplex. At least one buffer must be non-NULL.
 *
 * @note frame_count is expressed in frames, not bytes, and must be non-zero.
 *       One frame occupies 1 byte for 4-8 bits, 2 bytes for 9-16 bits, and
 *       4 bytes for 17-32 bits.
 * @note A TX-only transfer completes when all frames are queued to the hardware
 *       path; the master may not have clocked those frames onto the wire yet.
 *       RX-only and full-duplex transfers complete when all requested frames
 *       have reached rx_buffer.
 * @note Buffers remain caller-owned and must stay valid until completion,
 *       error, timeout, or abort. DMA buffer addresses must be aligned to
 *       IM_SPI_SLV_DMA_BUFFER_ALIGN.
 */
typedef struct {
    /** Transmit frame buffer, or NULL when no slave transmit data is requested. */
    const void *tx_buffer;
    /** Receive frame buffer, or NULL when received frames need not be stored. */
    void *rx_buffer;
    /** Number of frames in each active direction; must be from 1 through UINT32_MAX. */
    size_t frame_count;
} im_spi_slv_transfer_t;

/**
 * @brief Software-visible fixed-transfer progress snapshot.
 * @note These counters describe middleware progress, not the number of frames
 *       already shifted on the serial wire.
 */
typedef struct {
    /** Total frame count requested for the active or most recent transfer. */
    size_t frame_count;
    /** TX frames already queued into the FIFO or DMA hardware path. */
    size_t tx_frames_queued;
    /** RX frames already copied into the caller's receive buffer. */
    size_t rx_frames_completed;
    /** TX frames not yet queued into the hardware path. */
    size_t tx_frames_remaining;
    /** RX frames not yet copied into the caller's receive buffer. */
    size_t rx_frames_remaining;
} im_spi_slv_progress_t;

/**
 * @brief SPI_SLV middleware device object.
 * @warning Allocate one object per active SPI_SLV instance and do not copy or
 *          modify its fields after im_spi_slv_init(). Use the public query and
 *          control APIs instead.
 */
struct im_spi_slv {
    /* User-visible configuration snapshot. Read-only after init. */
    im_spi_slv_config_t config;

    /* Internal HAL handle. */
    hal_spi_slv_handle_t hal_handle;

    /* Internal fixed-transfer and continuous-RX runtime state. */
    const uint8_t *tx_buf;
    uint8_t *rx_buf;
    volatile size_t tx_remaining;
    volatile size_t rx_remaining;
    volatile size_t tx_queued;
    volatile size_t rx_completed;
    size_t frame_count;
    uint32_t tx_bytes_per_frame;
    uint32_t rx_bytes_per_frame;
    uint32_t direction;
    uint8_t listen_threshold;

    /* Internal DMA, wait, and cache-tracking resources. */
    im_dma_t tx_dma;
    im_dma_t rx_dma;
    thread_waiter_t waiter;
    volatile uint32_t dma_done_mask;
    uint32_t dma_required_mask;
    void *dma_rx_buf;
    size_t dma_rx_bytes;
    bool dma_opened;

    /* Internal SoC IRQ ownership state. */
    bool irq_registered;
    bool irq_enabled;

    /* Internal state exposed through query APIs. */
    volatile im_spi_slv_state_t state;
    volatile error_code_t last_status;
};

/**
 * @brief Fill a SPI_SLV middleware configuration with default values.
 * @param config Configuration structure to initialize.
 * @note The default transfer mode is IM_SPI_SLV_TRANSFER_POLLING, DMA cache
 *       management is enabled, and the default IRQ FIFO service chunk is 32
 *       frames. The default instance is IM_SPI_SLV_INSTANCE_0. The caller must
 *       select another instance when needed and, for IRQ mode, config->irq_id.
 * @note Passing NULL has no effect.
 */
void im_spi_slv_config_struct_init(im_spi_slv_config_t *config);

/**
 * @brief Initialize a SPI_SLV middleware device and selected transfer resources.
 * @param dev SPI_SLV middleware device object to initialize.
 * @param config Initialization configuration copied into the device object.
 * @return IM_OK on success, otherwise an error code.
 * @note Board pinmux for SPI_SLV signals must be configured before a transfer
 *       or continuous reception is armed.
 * @note IRQ mode registers and enables config->irq_id during initialization.
 *       DMA requests are acquired lazily when the first DMA transfer starts.
 */
error_code_t im_spi_slv_init(im_spi_slv_t *dev, const im_spi_slv_config_t *config);

/**
 * @brief Arm one fixed-length transfer using the configured execution mode.
 * @param dev Initialized SPI_SLV middleware device.
 * @param transfer Caller-owned buffers and frame count.
 * @return IM_OK when the slave transfer is armed, otherwise an error code.
 * @note This function returns before the serial transfer completes. SPI_SLV
 *       cannot produce SCLK; the master must assert chip select and supply
 *       clock edges only after this function succeeds.
 * @note In polling mode, call im_spi_slv_wait() to service FIFO data movement.
 *       IRQ and DMA modes progress asynchronously and complete through
 *       im_spi_slv_wait() and/or the configured callback.
 * @note Buffers must remain valid until completion, error, timeout, or abort.
 *       DMA mode additionally requires each non-NULL buffer address to be
 *       aligned to IM_SPI_SLV_DMA_BUFFER_ALIGN.
 */
error_code_t im_spi_slv_start(im_spi_slv_t *dev, const im_spi_slv_transfer_t *transfer);

/**
 * @brief Wait for the active fixed-length transfer to finish.
 * @param dev Initialized SPI_SLV middleware device.
 * @param timeout_ms Maximum wait time in milliseconds; zero selects the
 *        configured default, then IM_SPI_SLV_DEFAULT_TIMEOUT_MS if needed.
 * @return Final transfer status, including IM_OK or IM_ERR_TIMEOUT.
 * @note Polling mode services FIFO data in the calling thread. IRQ and DMA
 *       modes wait for their asynchronous completion signal.
 * @note A timeout stops the active hardware path, records TIMEOUT state, and
 *       reports IM_SPI_SLV_EVENT_TRANSFER_TIMEOUT when a callback is configured.
 *       Calling this function while continuous listening is active returns
 *       IM_ERR_BUSY.
 */
error_code_t im_spi_slv_wait(im_spi_slv_t *dev, uint32_t timeout_ms);

/**
 * @brief Arm and synchronously wait for one fixed-length transfer.
 * @param dev Initialized SPI_SLV middleware device.
 * @param transfer Caller-owned buffers and frame count.
 * @param timeout_ms Maximum wait time in milliseconds; zero selects the
 *        configured default.
 * @return IM_OK on successful completion, IM_ERR_TIMEOUT on timeout, otherwise
 *         an error code.
 * @note This is equivalent to im_spi_slv_start() followed by
 *       im_spi_slv_wait(). When the same thread must start a local SPI master,
 *       use those two APIs separately so the master can provide SCLK between
 *       slave startup and the wait.
 */
error_code_t im_spi_slv_transfer(im_spi_slv_t *dev,
                                 const im_spi_slv_transfer_t *transfer,
                                 uint32_t timeout_ms);

/**
 * @brief Start continuous interrupt-driven reception.
 * @param dev Initialized IRQ-mode SPI_SLV middleware device.
 * @param watermark_frames Generate RX_READY when at least this many frames are
 *        buffered; valid range is 1 through HAL_SPI_SLV_FIFO_DEPTH.
 * @return IM_OK on success, IM_ERR_UNSUPPORTED outside IRQ mode,
 *         IM_ERR_NOT_READY when no callback is configured, otherwise an error
 *         code.
 * @note SPI_SLV is armed for RX before this function returns. The external
 *       master must provide chip select and SCLK afterward.
 * @note IM_SPI_SLV_EVENT_RX_READY runs in interrupt context. Promptly call
 *       im_spi_slv_read_available() or defer only bounded work to avoid an IRQ
 *       storm or RX FIFO overflow.
 */
error_code_t im_spi_slv_listen_start(im_spi_slv_t *dev, size_t watermark_frames);

/**
 * @brief Copy currently buffered frames during continuous reception.
 * @param dev SPI_SLV middleware device in IM_SPI_SLV_STATE_LISTENING.
 * @param buffer_out Caller-owned output buffer.
 * @param frame_capacity Maximum frames to copy; must be non-zero.
 * @param frame_count_out Output number of frames copied, which may be zero.
 * @return IM_OK on success, IM_ERR_NOT_READY outside LISTENING state, otherwise
 *         an error code.
 * @note buffer_out must hold at least frame_capacity multiplied by the RX bytes
 *       per frame selected by hal_config.rx_bitwidth.
 */
error_code_t im_spi_slv_read_available(im_spi_slv_t *dev,
                                       void *buffer_out,
                                       size_t frame_capacity,
                                       size_t *frame_count_out);

/**
 * @brief Stop continuous reception and restore READY state.
 * @param dev Initialized SPI_SLV middleware device.
 * @return IM_OK on success, IM_ERR_NOT_READY in RESET state, otherwise an error
 *         code.
 * @note Calling this function when continuous reception is not active has no
 *       effect and returns IM_OK.
 */
error_code_t im_spi_slv_listen_stop(im_spi_slv_t *dev);

/**
 * @brief Abort the active fixed transfer or continuous receive operation.
 * @param dev Initialized SPI_SLV middleware device.
 * @return IM_OK on success, IM_ERR_NOT_READY in RESET state, otherwise an error
 *         code.
 * @note Successful abort resets the hardware, restores READY state, wakes any
 *       waiter, and reports IM_SPI_SLV_EVENT_TRANSFER_ABORTED. Calling this
 *       function when no operation is active has no effect.
 */
error_code_t im_spi_slv_abort(im_spi_slv_t *dev);

/**
 * @brief Deinitialize a SPI_SLV middleware device and release owned resources.
 * @param dev SPI_SLV middleware device to deinitialize.
 * @return IM_OK on success, otherwise the first cleanup error encountered.
 * @note Active DMA/IRQ data movement is stopped before IRQ, DMA, and HAL
 *       resources are released. Use im_spi_slv_abort() first when the
 *       application requires an explicit TRANSFER_ABORTED event.
 */
error_code_t im_spi_slv_deinit(im_spi_slv_t *dev);

/**
 * @brief Read the current SPI_SLV middleware runtime state.
 * @param dev SPI_SLV middleware device.
 * @return Current runtime state. A NULL device returns IM_SPI_SLV_STATE_RESET.
 */
im_spi_slv_state_t im_spi_slv_get_state(const im_spi_slv_t *dev);

/**
 * @brief Read the status recorded by the most recent middleware operation.
 * @param dev SPI_SLV middleware device.
 * @return Recorded status, or IM_ERR_INVALID_PARAM when dev is NULL.
 */
error_code_t im_spi_slv_get_last_status(const im_spi_slv_t *dev);

/**
 * @brief Read a snapshot of the SPI_SLV module clock path.
 * @param dev Initialized SPI_SLV middleware device.
 * @param clock_info_out Output parent and effective module clock.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM for a NULL argument, or
 *         IM_ERR_NOT_READY when the device is not initialized.
 * @note The parent and module clock are the normalized values programmed by
 *       HAL initialization. SPI_SLV samples the externally supplied SCLK and
 *       does not generate a serial clock of its own.
 */
error_code_t im_spi_slv_get_clock_info(const im_spi_slv_t *dev,
                                       im_spi_slv_clock_info_t *clock_info_out);

/**
 * @brief Read an interrupt-safe software transfer progress snapshot.
 * @param dev SPI_SLV middleware device.
 * @param progress_out Output progress structure.
 * @return IM_OK on success, or IM_ERR_INVALID_PARAM for a NULL argument.
 * @note The counters describe data queued to or copied from the hardware path;
 *       they do not prove that the master has shifted the same number of frames
 *       on the serial wire.
 */
error_code_t im_spi_slv_get_progress(const im_spi_slv_t *dev,
                                     im_spi_slv_progress_t *progress_out);

#ifdef __cplusplus
}
#endif

#endif /* IM_SPI_SLV_H */
