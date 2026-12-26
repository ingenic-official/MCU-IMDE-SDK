/**
 * @file im_spi.h
 * @brief Hardware SPI transfer backend APIs.
 *
 * The middleware provides polling, interrupt, and DMA transfer modes on top of
 * the SPI HAL. It also manages optional software chip select, interrupt
 * registration, DMA resources, transfer completion, and timeout handling.
 */
#ifndef IM_SPI_H
#define IM_SPI_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "hal_spi.h"
#include "im_dma.h"
#include "im_error.h"
#include "im_spi_bus.h"
#include "os/thread_waiter.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Default timeout used when a timeout argument or configuration value is zero. */
#ifndef IM_SPI_DEFAULT_TIMEOUT_MS
#define IM_SPI_DEFAULT_TIMEOUT_MS    1000U
#endif

/** @brief Required TX/RX buffer alignment for DMA transfers, in bytes. */
#define IM_SPI_DMA_BUFFER_ALIGN      IM_CACHE_MAX_LINE_SIZE_BYTES

/** @brief SPI middleware device object forward declaration. */
typedef struct im_spi im_spi_t;

/**
 * @brief SPI middleware transfer execution mode.
 */
typedef enum {
    /** The calling thread services the FIFO and returns after the transfer completes. */
    IM_SPI_TRANSFER_POLLING = 0,
    /** The SPI interrupt path services the FIFO and completes the transfer asynchronously. */
    IM_SPI_TRANSFER_IRQ,
    /** DMA services the active transmit and/or receive paths and completes asynchronously. */
    IM_SPI_TRANSFER_DMA,
} im_spi_transfer_mode_t;

/**
 * @brief SPI middleware runtime state.
 */
typedef enum {
    IM_SPI_STATE_RESET = 0, /**< Device is not initialized or has been deinitialized. */
    IM_SPI_STATE_READY,     /**< Device is initialized and ready for a transfer. */
    IM_SPI_STATE_BUSY,      /**< A transfer is currently active. */
    IM_SPI_STATE_ERROR,     /**< The most recent transfer or control operation failed. */
    IM_SPI_STATE_TIMEOUT,   /**< The most recent transfer was aborted after a timeout. */
} im_spi_state_t;

/**
 * @brief Events reported through im_spi_callback_t.
 */
typedef enum {
    IM_SPI_EVENT_TRANSFER_DONE = 0, /**< The transfer completed successfully. */
    IM_SPI_EVENT_TRANSFER_ERROR,    /**< The transfer ended because of an error. */
    IM_SPI_EVENT_TRANSFER_TIMEOUT,  /**< The transfer was aborted after a timeout. */
} im_spi_event_t;

/**
 * @brief SPI middleware transfer event callback.
 * @param dev SPI middleware device that generated the event.
 * @param event Transfer event being reported.
 * @param user_data Application context from im_spi_config_t::user_data.
 * @note In IRQ and DMA modes this callback may execute in interrupt context.
 *       The callback must not block or perform slow work.
 */
typedef void (*im_spi_callback_t)(im_spi_t *dev, im_spi_event_t event, void *user_data);

/**
 * @brief SPI middleware initialization configuration.
 * @note Initialize this structure with im_spi_config_struct_init() before overriding fields.
 */
typedef struct {
    /** SPI HAL configuration, including instance, protocol, clock, and hardware chip select. */
    hal_spi_config_t hal_config;
    /** Transfer execution mode used by im_spi_start() and im_spi_transfer(). */
    im_spi_transfer_mode_t transfer_mode;
    /** Polling timeout used by im_spi_start(); zero selects IM_SPI_DEFAULT_TIMEOUT_MS. */
    uint32_t timeout_ms;
    /** SoC interrupt ID used by IRQ transfers. */
    uint32_t irq_id;
    /** Optional interrupt name; NULL selects the middleware default name. */
    const char *irq_name;
    /** Chip-select policy and optional board adapter callbacks. */
    im_spi_chip_select_config_t chip_select;
    /** Frame value transmitted when the transfer TX buffer is NULL. */
    uint32_t dummy_data;
    /** Set true to clean and invalidate DMA buffers through the SDK cache API. */
    bool manage_dma_cache;
    /** Optional transfer completion, error, and timeout callback. */
    im_spi_callback_t callback;
    /** Application context passed unchanged to callback. */
    void *user_data;
} im_spi_config_t;

/**
 * @brief Read-only snapshot of the hardware SPI clock path.
 */
typedef struct {
    /** CPM parent clock normalized by HAL initialization. */
    hal_cpm_id_t module_clock_parent;
    /** Effective CPM module clock in hertz. */
    uint32_t module_clock_hz;
    /** Actual SPI serial clock in hertz after HAL divider selection. */
    uint32_t sclk_hz;
} im_spi_clock_info_t;

/**
 * @brief SPI middleware device object.
 * @warning Allocate one object per active SPI device and do not modify its fields directly.
 */
struct im_spi {
    /* User-visible configuration snapshot. Read-only after im_spi_init(). */
    im_spi_config_t config;

    /* Internal HAL handle. */
    hal_spi_handle_t hal_handle;

    /* Internal transfer runtime state. */
    const uint8_t *tx_buf;
    uint8_t *rx_buf;
    size_t tx_remaining;
    size_t rx_remaining;
    size_t clock_remaining;
    size_t rx_to_read;
    uint32_t bytes_per_frame;
    uint32_t dummy_data;

    /* Internal DMA, IRQ, and wait resources. */
    im_dma_t tx_dma;
    im_dma_t rx_dma;
    thread_waiter_t waiter;
    volatile uint32_t dma_done_mask;
    volatile uint32_t dma_required_mask;
    void *dma_rx_buf;
    size_t dma_rx_bytes;
    bool dma_opened;
    bool irq_registered;
    bool irq_enabled;
    /* Internal state exposed through im_spi_get_state()/im_spi_get_last_status(). */
    volatile im_spi_state_t state;
    volatile error_code_t last_status;
};

/**
 * @brief Fill a SPI middleware configuration with default values.
 * @param config Configuration structure to initialize.
 * @note The default transfer mode is IM_SPI_TRANSFER_POLLING, the MID CS
 *       policy is NONE, and DMA cache management is enabled. The board must
 *       configure CS pin routing when no hardware CS output is wanted.
 * @note Passing NULL has no effect.
 */
void im_spi_config_struct_init(im_spi_config_t *config);

/**
 * @brief Configure one hardware chip select.
 * @param config SPI middleware configuration to update.
 * @param hardware_index Hardware chip-select index exposed by the SPI controller.
 * @param active_level Logic level used to assert chip select.
 * @param prepare Optional board pinmux preparation callback.
 * @param context Board-specific context passed to prepare.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_spi_hardware_cs_config(im_spi_config_t *config,
                                       uint32_t hardware_index,
                                       im_spi_cs_active_level_t active_level,
                                       im_spi_cs_prepare_t prepare,
                                       void *context);

/**
 * @brief Configure callback-driven software chip select.
 * @param config SPI middleware configuration to update.
 * @param active_level Logic level used to assert chip select.
 * @param prepare Optional board pinmux and GPIO-direction preparation callback.
 * @param control Callback used to assert and deassert chip select.
 * @param context Board-specific context passed to prepare and control.
 * @return IM_OK on success, otherwise an error code.
 * @note The HAL CS policy is set to NONE; this does not disable the controller
 *       CS output. The board must configure the relevant pin routing.
 */
error_code_t im_spi_software_cs_config(im_spi_config_t *config,
                                       im_spi_cs_active_level_t active_level,
                                       im_spi_cs_prepare_t prepare,
                                       im_spi_cs_control_t control,
                                       void *context);

/**
 * @brief Set the middleware chip-select policy to NONE.
 * @param config SPI middleware configuration to update.
 * @note Passing NULL has no effect. This does not change CS pin routing or
 *       guarantee that a controller CS output is disabled.
 */
void im_spi_cs_disable(im_spi_config_t *config);

/**
 * @brief Initialize a SPI middleware device and its selected transfer resources.
 * @param dev SPI middleware device object to initialize.
 * @param config Initialization configuration copied into the device object.
 * @return IM_OK on success, otherwise an error code.
 * @note @p dev must not already be initialized. Call im_spi_deinit()
 *       before reinitializing a previously initialized object.
 * @note Board pinmux for SPI signals must be configured before starting transfers.
 *       The optional chip-select prepare callback runs during initialization.
 * @note IRQ mode registers and enables config->irq_id during initialization.
 *       DMA channels are acquired lazily when the first DMA transfer starts.
 */
error_code_t im_spi_init(im_spi_t *dev, const im_spi_config_t *config);

/**
 * @brief Change the requested SPI serial clock while the device is idle.
 * @param dev Initialized SPI middleware device.
 * @param clock_hz Requested nonzero SPI serial clock in hertz.
 * @return IM_OK on success, IM_ERR_BUSY while a transfer is active, otherwise an error code.
 */
error_code_t im_spi_set_clock(im_spi_t *dev, uint32_t clock_hz);

/**
 * @brief Start a transfer using the configured transfer mode.
 * @param dev Initialized SPI middleware device.
 * @param transfer Transfer buffers and frame count.
 * @return IM_OK when the polling transfer has completed or when an IRQ/DMA
 *         transfer has started successfully; otherwise an error code.
 * @note Polling mode is synchronous. IRQ and DMA modes return after startup and
 *       complete through im_spi_wait() and/or the configured callback.
 * @note For IRQ and DMA modes, transfer buffers must remain valid until completion.
 * @note DMA requires both buffers to be non-NULL and aligned to
 *       IM_SPI_DMA_BUFFER_ALIGN.
 */
error_code_t im_spi_start(im_spi_t *dev, const im_spi_transfer_t *transfer);

/**
 * @brief Wait for the active IRQ or DMA transfer to finish.
 * @param dev Initialized SPI middleware device.
 * @param timeout_ms Maximum wait time in milliseconds; zero selects
 *        IM_SPI_DEFAULT_TIMEOUT_MS.
 * @return The final transfer status, including IM_OK or IM_ERR_TIMEOUT.
 * @note A timeout aborts the active transfer and deasserts software chip select.
 *       If no transfer is active, the function returns the previously recorded status.
 */
error_code_t im_spi_wait(im_spi_t *dev, uint32_t timeout_ms);

/**
 * @brief Execute a complete synchronous transfer using the configured mode.
 * @param dev Initialized SPI middleware device.
 * @param transfer Transfer buffers and frame count.
 * @param timeout_ms Maximum transfer time in milliseconds; zero selects
 *        IM_SPI_DEFAULT_TIMEOUT_MS.
 * @return IM_OK on successful completion, IM_ERR_TIMEOUT on timeout, otherwise an error code.
 * @note In IRQ and DMA modes this function performs im_spi_start() followed by
 *       im_spi_wait(). DMA buffer restrictions are the same as for im_spi_start().
 */
error_code_t im_spi_transfer(im_spi_t *dev,
                             const im_spi_transfer_t *transfer,
                             uint32_t timeout_ms);

/**
 * @brief Deinitialize a SPI middleware device and release owned resources.
 * @param dev SPI middleware device to deinitialize.
 * @return IM_OK on success, otherwise the first cleanup error encountered.
 * @note An active transfer is aborted before IRQ, DMA, and HAL resources are released.
 */
error_code_t im_spi_deinit(im_spi_t *dev);

/**
 * @brief Bind a common SPI bus to the hardware SPI middleware backend.
 * @param bus Common SPI bus handle to bind.
 * @param dev Hardware SPI middleware device storage.
 * @param config Hardware SPI middleware configuration staged for bus init.
 * @return IM_OK on success, otherwise an error code.
 * @note @p dev must not be initialized or in use by another registered bus.
 *       Call im_spi_deinit(), or close and unregister the previous logical
 *       device and bus, before rebinding it.
 * @note The hardware bus protocol is selected by
 *       config->hal_config.frame_format and remains fixed while the bus is
 *       bound. Logical device configuration does not change it.
 * @note GPIO SPI buses support the standard SPI frame format only.
 * @note Register the bound bus with im_spi_bus_register() to use the public
 *       im_spi_device_open()/im_spi_device_transfer() API. Instance, transfer
 *       mode, IRQ and DMA policy remain backend provider configuration.
 */
error_code_t im_spi_bus_bind_hardware(im_spi_bus_t *bus,
                                      im_spi_t *dev,
                                      const im_spi_config_t *config);

/**
 * @brief Read the current SPI middleware runtime state.
 * @param dev SPI middleware device.
 * @return Current runtime state. A NULL device returns IM_SPI_STATE_RESET.
 */
im_spi_state_t im_spi_get_state(const im_spi_t *dev);

/**
 * @brief Read the status recorded by the most recent middleware operation.
 * @param dev SPI middleware device.
 * @return The recorded status, or IM_ERR_INVALID_PARAM when dev is NULL.
 */
error_code_t im_spi_get_last_status(const im_spi_t *dev);

/**
 * @brief Read a snapshot of the hardware SPI clock path.
 * @param dev Initialized SPI middleware device.
 * @param clock_info_out Output parent, module clock, and actual serial clock.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM for a NULL argument, or
 *         IM_ERR_NOT_READY when the device is not initialized.
 * @note The parent and module clock are the normalized values programmed by
 *       HAL initialization. sclk_hz reflects the divider currently applied to
 *       the hardware.
 */
error_code_t im_spi_get_clock_info(const im_spi_t *dev,
                                   im_spi_clock_info_t *clock_info_out);

#ifdef __cplusplus
}
#endif

#endif /* IM_SPI_H */
