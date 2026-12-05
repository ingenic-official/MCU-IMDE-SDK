/**
 * @file im_uart.h
 * @brief Transfer-oriented UART middleware APIs for G32S10 devices.
 *
 * The middleware provides polling and interrupt transfer modes on top of the
 * UART HAL. It also owns SoC interrupt registration, transfer completion,
 * timeout handling, and optional RX DMA circular streaming.
 */
#ifndef IM_UART_H
#define IM_UART_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "hal_dma.h"
#include "hal_uart.h"
#include "im_error.h"
#include "os/thread_waiter.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Default timeout used when a timeout argument or configuration value is zero. */
#ifndef IM_UART_DEFAULT_TIMEOUT_MS
#define IM_UART_DEFAULT_TIMEOUT_MS 1000U
#endif

/** @brief Timeout value that waits until the transfer completes. */
#define IM_UART_TIMEOUT_FOREVER 0xFFFFFFFFU

/** @brief Minimum RX DMA circular buffer size, in bytes. */
#define IM_UART_RX_DMA_MIN_BUFFER_SIZE 256U
/** @brief Required RX DMA circular buffer alignment, in bytes. */
#define IM_UART_RX_DMA_BUFFER_ALIGN HAL_DMA_DESCRIPTOR_ALIGN

/** @brief UART middleware device object forward declaration. */
typedef struct im_uart im_uart_t;

/**
 * @brief UART middleware transfer execution mode.
 */
typedef enum {
    /** The calling thread services the FIFO and returns after completion. */
    IM_UART_TRANSFER_POLLING = 0,
    /** The UART interrupt path services the FIFO and completes asynchronously. */
    IM_UART_TRANSFER_IRQ,
} im_uart_transfer_mode_t;

/**
 * @brief UART middleware runtime state.
 */
typedef enum {
    /** Device is not initialized or has been deinitialized. */
    IM_UART_STATE_RESET = 0,
    /** Device is initialized and ready for a transfer. */
    IM_UART_STATE_READY,
    /** A transmit transfer is currently active. */
    IM_UART_STATE_TX_BUSY,
    /** A receive transfer is currently active. */
    IM_UART_STATE_RX_BUSY,
    /** Transmit and receive transfers are currently active. */
    IM_UART_STATE_TX_RX_BUSY,
    /** The most recent transfer or control operation failed. */
    IM_UART_STATE_ERROR,
} im_uart_state_t;

/**
 * @brief Events reported through im_uart_callback_t.
 */
typedef enum {
    /** The transmit transfer completed successfully. */
    IM_UART_EVENT_TX_DONE = 0,
    /** The transmit transfer was aborted after a timeout. */
    IM_UART_EVENT_TX_TIMEOUT,
    /** The receive transfer completed successfully. */
    IM_UART_EVENT_RX_DONE,
    /** The receive transfer was aborted after a timeout. */
    IM_UART_EVENT_RX_TIMEOUT,
    /** A UART receive line error was reported. */
    IM_UART_EVENT_LINE_ERROR,
} im_uart_event_t;

/**
 * @brief UART middleware transfer event callback.
 * @param dev UART middleware device that generated the event.
 * @param event Transfer event being reported.
 * @param status Final transfer status or the UART line status for line errors.
 * @param user_data Application context from im_uart_config_t::user_data.
 * @note In IRQ mode this callback may execute in interrupt context. The callback
 *       must not block or perform slow work.
 */
typedef void (*im_uart_callback_t)(im_uart_t *dev,
                                   im_uart_event_t event,
                                   error_code_t status,
                                   void *user_data);

/**
 * @brief UART middleware initialization configuration.
 * @note Initialize this structure with im_uart_config_struct_init() before
 *       overriding fields.
 */
typedef struct {
    /** UART HAL configuration, including port, framing, FIFO, and baud rate. */
    hal_uart_config_t hal_config;
    /** Transmit execution mode used by im_uart_send_timeout(). */
    im_uart_transfer_mode_t tx_mode;
    /** Receive execution mode used by im_uart_receive_timeout(). */
    im_uart_transfer_mode_t rx_mode;
    /** Default transfer timeout; zero selects IM_UART_DEFAULT_TIMEOUT_MS. */
    uint32_t timeout_ms;
    /** SoC interrupt ID used when either transfer direction uses IRQ mode;
     *  zero uses the HAL default.
     */
    uint32_t irq_id;
    /** Optional interrupt registration name; NULL selects the middleware default name. */
    const char *irq_name;
    /** Optional transfer completion, error, and timeout callback. */
    im_uart_callback_t callback;
    /** Application context passed unchanged to callback. */
    void *user_data;
} im_uart_config_t;

/**
 * @brief UART RX DMA circular stream configuration.
 */
typedef struct {
    /** Caller-owned circular DMA buffer. */
    uint8_t *buffer;
    /** Circular DMA buffer size, in bytes. */
    size_t buffer_size;
    /** Set true to invalidate newly received data through the SDK cache API. */
    bool manage_cache;
} im_uart_rx_stream_config_t;

/**
 * @brief UART middleware device object.
 * @warning Allocate one object per active UART device and do not modify its
 *          fields directly.
 */
struct im_uart {
    /* User-visible configuration snapshot. Read-only after im_uart_init(). */
    im_uart_config_t config;

    /* Internal HAL handle. */
    hal_uart_handle_t hal_handle;

    /* Internal transmit transfer runtime state. */
    const uint8_t *tx_buffer;
    size_t tx_length;
    size_t tx_position;
    error_code_t tx_status;
    thread_waiter_t tx_waiter;
    volatile bool tx_busy;

    /* Internal receive transfer runtime state. */
    uint8_t *rx_buffer;
    size_t rx_length;
    size_t rx_position;
    error_code_t rx_status;
    thread_waiter_t rx_waiter;
    volatile bool rx_busy;

    /* Internal RX DMA circular-stream resources. */
    hal_dma_handle_t rx_dma;
    uint8_t rx_dma_descriptor[HAL_DMA_DESCRIPTOR_BUFFER_SIZE(1U)]
        __attribute__((aligned(HAL_DMA_DESCRIPTOR_ALIGN)));
    uint8_t *rx_dma_buffer;
    size_t rx_dma_buffer_size;
    uintptr_t rx_dma_start_phys;
    uintptr_t rx_dma_old_phys;
    bool rx_dma_manage_cache;
    bool rx_dma_opened;

    /* Internal IRQ resources and state visible through query APIs. */
    uint32_t irq_enable_mask;
    bool irq_registered;
    bool irq_enabled;
    volatile im_uart_state_t state;
    volatile error_code_t last_status;
};

/**
 * @brief Fill a UART middleware configuration with default values.
 * @param config Configuration structure to initialize.
 * @note The default transmit and receive modes are IM_UART_TRANSFER_POLLING.
 *       Passing NULL has no effect.
 */
void im_uart_config_struct_init(im_uart_config_t *config);
/**
 * @brief Initialize a UART middleware device and its selected IRQ resources.
 * @param dev UART middleware device object to initialize.
 * @param config Initialization configuration copied into the device object.
 * @return IM_OK on success, otherwise an error code.
 * @note Board pinmux for UART signals must be configured before initialization.
 *       IRQ mode registers and enables config->irq_id during initialization.
 */
error_code_t im_uart_init(im_uart_t *dev, const im_uart_config_t *config);
/**
 * @brief Deinitialize a UART middleware device and release owned resources.
 * @param dev UART middleware device to deinitialize.
 * @return IM_OK on success, otherwise an error code.
 * @note An active RX DMA stream is stopped before IRQ and HAL resources are released.
 */
error_code_t im_uart_deinit(im_uart_t *dev);

/**
 * @brief Transmit a buffer and wait until all bytes are sent.
 * @param dev Initialized UART middleware device.
 * @param data Transmit buffer.
 * @param data_len Buffer length, in bytes. Must be non-zero.
 * @return IM_OK on successful completion, otherwise an error code.
 * @note This is equivalent to im_uart_send_timeout() with
 *       IM_UART_TIMEOUT_FOREVER.
 */
error_code_t im_uart_send(im_uart_t *dev, const uint8_t *data, size_t data_len);
/**
 * @brief Receive a buffer and wait until it is filled.
 * @param dev Initialized UART middleware device.
 * @param data Receive buffer.
 * @param data_len Buffer length, in bytes. Must be non-zero.
 * @return IM_OK on successful completion, otherwise an error code.
 * @note This is equivalent to im_uart_receive_timeout() with
 *       IM_UART_TIMEOUT_FOREVER. RX DMA streaming cannot be active.
 */
error_code_t im_uart_receive(im_uart_t *dev, uint8_t *data, size_t data_len);

/**
 * @brief Transmit a buffer with a timeout.
 * @param dev Initialized UART middleware device.
 * @param data Transmit buffer.
 * @param data_len Buffer length, in bytes. Must be non-zero.
 * @param timeout_ms Maximum wait time in milliseconds; zero selects the
 *        configured default; IM_UART_TIMEOUT_FOREVER never times out.
 * @return IM_OK on successful completion, IM_ERR_TIMEOUT on timeout, otherwise
 *         an error code.
 */
error_code_t im_uart_send_timeout(im_uart_t *dev,
                                  const uint8_t *data,
                                  size_t data_len,
                                  uint32_t timeout_ms);

/**
 * @brief Receive a buffer with a timeout.
 * @param dev Initialized UART middleware device.
 * @param data Receive buffer.
 * @param data_len Buffer length, in bytes. Must be non-zero.
 * @param timeout_ms Maximum wait time in milliseconds; zero selects the
 *        configured default; IM_UART_TIMEOUT_FOREVER never times out.
 * @return IM_OK on successful completion, IM_ERR_TIMEOUT on timeout, otherwise
 *         an error code.
 * @note RX DMA streaming cannot be active while this transfer is running.
 */
error_code_t im_uart_receive_timeout(im_uart_t *dev,
                                     uint8_t *data,
                                     size_t data_len,
                                     uint32_t timeout_ms);
/**
 * @brief Read one UART byte, waiting until one is available.
 * @param dev Initialized UART middleware device.
 * @return The received byte, or zero if the receive operation fails.
 * @note This legacy-style convenience API cannot report an error. Use
 *       im_uart_receive_timeout() when status is required.
 */
uint8_t im_uart_get_char(im_uart_t *dev);
/**
 * @brief Read one UART byte with a timeout.
 * @param dev Initialized UART middleware device.
 * @param timeout_ms Maximum wait time in milliseconds; zero selects the
 *        configured default; IM_UART_TIMEOUT_FOREVER never times out.
 * @return The received byte, or zero if the receive operation fails.
 * @note This legacy-style convenience API cannot report an error. Use
 *       im_uart_receive_timeout() when status is required.
 */
uint8_t im_uart_get_char_timeout(im_uart_t *dev, uint32_t timeout_ms);
/**
 * @brief Start a circular DMA stream for UART receive data.
 * @param dev Initialized UART middleware device.
 * @param config Caller-owned RX DMA circular-stream configuration.
 * @return IM_OK on success, otherwise an error code.
 * @note config->buffer must be aligned to IM_UART_RX_DMA_BUFFER_ALIGN and its
 *       size must meet IM_UART_RX_DMA_MIN_BUFFER_SIZE and be alignment-sized.
 *       A normal receive transfer cannot be active while the stream is running.
 */
error_code_t im_uart_rx_stream_start(im_uart_t *dev, const im_uart_rx_stream_config_t *config);
/**
 * @brief Copy newly received bytes from the RX DMA circular stream.
 * @param dev UART middleware device with an active RX DMA stream.
 * @param data_out Output buffer for stream data.
 * @param data_len Maximum number of bytes to copy.
 * @param read_len_out Output number of bytes copied.
 * @return IM_OK on success, otherwise an error code.
 * @note When the producer advances by more than one circular buffer before a
 *       read, overwritten bytes cannot be recovered.
 */
error_code_t im_uart_rx_stream_read(im_uart_t *dev,
                                    uint8_t *data,
                                    size_t data_len,
                                    size_t *read_len_out);
/**
 * @brief Stop the active UART RX DMA circular stream.
 * @param dev UART middleware device.
 * @return IM_OK on success, otherwise an error code.
 * @note Calling this function when no stream is active has no effect.
 */
error_code_t im_uart_rx_stream_stop(im_uart_t *dev);

/**
 * @brief Get the number of bytes currently available in the UART RX FIFO.
 * @param dev Initialized UART middleware device.
 * @param count_out Output storage for the RX FIFO byte count.
 * @return IM_OK on success, otherwise an error code.
 * @note This reports hardware FIFO occupancy only. It does not include bytes
 *       already copied into a receive buffer or the RX DMA circular buffer.
 */
error_code_t im_uart_rx_fifo_count_get(im_uart_t *dev, size_t *count_out);

/**
 * @brief Read the current UART middleware runtime state.
 * @param dev UART middleware device.
 * @return Current runtime state. A NULL device returns IM_UART_STATE_RESET.
 */
im_uart_state_t im_uart_get_state(const im_uart_t *dev);
/**
 * @brief Read the status recorded by the most recent middleware operation.
 * @param dev UART middleware device.
 * @return The recorded status, or IM_ERR_INVALID_PARAM when dev is NULL.
 */
error_code_t im_uart_get_last_status(const im_uart_t *dev);

#ifdef __cplusplus
}
#endif

#endif /* IM_UART_H */
