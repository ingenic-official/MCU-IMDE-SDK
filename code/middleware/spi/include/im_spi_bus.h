/**
 * @file im_spi_bus.h
 * @brief Common synchronous SPI API for interchangeable backends.
 */
#ifndef IM_SPI_BUS_H
#define IM_SPI_BUS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "im_error.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief SPI chip-select operating mode. */
typedef enum {
    IM_SPI_CS_MODE_NONE = 0U, /**< No middleware-managed chip-select signal. */
    IM_SPI_CS_MODE_HARDWARE,  /**< Use a controller hardware chip select. */
    IM_SPI_CS_MODE_SOFTWARE,  /**< Use callback-driven software chip select. */
} im_spi_cs_mode_t;

/** @brief SPI chip-select active level. */
typedef enum {
    IM_SPI_CS_ACTIVE_LOW = 0U,  /**< Chip select is asserted low. */
    IM_SPI_CS_ACTIVE_HIGH = 1U, /**< Chip select is asserted high. */
} im_spi_cs_active_level_t;

/**
 * @brief Prepare the chip-select route selected by a device configuration.
 * @param context Caller-provided board context.
 * @param mode Chip-select mode being prepared.
 * @param active_level Logic level used to assert chip select.
 * @return IM_OK on success, otherwise an error code.
 * @note This callback may configure pinmux or GPIO direction, but it must not
 *       acquire or release platform-owned GPIO resources.
 */
typedef error_code_t (*im_spi_cs_prepare_t)(void *context,
                                            im_spi_cs_mode_t mode,
                                            im_spi_cs_active_level_t active_level);

/**
 * @brief Assert or deassert callback-driven software chip select.
 * @param context Caller-provided board context.
 * @param active_level Logic level used to assert chip select.
 * @param active True to assert chip select, false to deassert it.
 * @return IM_OK on success, otherwise an error code.
 * @note Hardware IRQ and DMA backends may call this function in interrupt
 *       context. The callback must not block.
 */
typedef error_code_t (*im_spi_cs_control_t)(void *context,
                                            im_spi_cs_active_level_t active_level,
                                            bool active);

/** @brief Backend-independent SPI chip-select policy. */
typedef struct {
    /** Chip-select operating mode. */
    im_spi_cs_mode_t mode;
    /** Controller chip-select index used only in hardware mode. */
    uint32_t hardware_index;
    /** Logic level used to assert chip select. */
    im_spi_cs_active_level_t active_level;
    /** Optional board pinmux or GPIO preparation callback. */
    im_spi_cs_prepare_t prepare;
    /** Required signal control callback in software mode. */
    im_spi_cs_control_t control;
    /** Caller-provided callback context. */
    void *context;
} im_spi_chip_select_config_t;

/** @brief Forward declaration of the public SPI device configuration. */
typedef struct im_spi_device_config im_spi_device_config_t;

/**
 * @brief One full-duplex SPI transfer request.
 * @note A NULL TX buffer transmits backend-defined dummy data. A NULL RX
 *       buffer discards received frames. Both buffers cannot be NULL.
 */
typedef struct {
    /** Transmit buffer, or NULL to transmit dummy frames. */
    const void *tx_buffer;
    /** Receive buffer, or NULL to discard received frames. */
    void *rx_buffer;
    /** Number of frames to transfer; must be non-zero. */
    size_t frame_count;
} im_spi_transfer_t;

/** @brief Apply common device settings to a bound backend. */
typedef error_code_t (*im_spi_bus_configure_fn)(void *context,
                                                const im_spi_device_config_t *config);
/** @brief Initialize a bound SPI backend. */
typedef error_code_t (*im_spi_bus_init_fn)(void *context);
/** @brief Deinitialize a bound SPI backend. */
typedef error_code_t (*im_spi_bus_deinit_fn)(void *context);
/** @brief Execute one synchronous transfer through a bound SPI backend. */
typedef error_code_t (*im_spi_bus_transfer_fn)(void *context,
                                               const im_spi_transfer_t *transfer,
                                               uint32_t timeout_ms);

/** @brief Backend operations used by a common SPI bus handle. */
typedef struct {
    im_spi_bus_configure_fn configure;
    im_spi_bus_init_fn init;
    im_spi_bus_deinit_fn deinit;
    im_spi_bus_transfer_fn transfer;
} im_spi_bus_ops_t;

/** @brief A common SPI bus bound to one hardware or GPIO backend. */
typedef struct {
    const im_spi_bus_ops_t *ops;
    void *context;
} im_spi_bus_t;

/**
 * @brief Fill a chip-select policy with disabled defaults.
 * @param config Chip-select policy to initialize. NULL is ignored.
 */
void im_spi_chip_select_config_struct_init(im_spi_chip_select_config_t *config);

/** @brief Configure controller-driven hardware chip select. */
error_code_t im_spi_chip_select_hardware_config(
    im_spi_chip_select_config_t *config,
    uint32_t hardware_index,
    im_spi_cs_active_level_t active_level,
    im_spi_cs_prepare_t prepare,
    void *context);

/** @brief Configure callback-driven software chip select. */
error_code_t im_spi_chip_select_software_config(
    im_spi_chip_select_config_t *config,
    im_spi_cs_active_level_t active_level,
    im_spi_cs_prepare_t prepare,
    im_spi_cs_control_t control,
    void *context);

/**
 * @brief Set the middleware chip-select policy to NONE.
 * @param config Chip-select policy to update. NULL is ignored.
 * @note This does not change pin routing or disable controller CS outputs.
 */
void im_spi_chip_select_disable(im_spi_chip_select_config_t *config);

/**
 * @brief Clear a common SPI bus handle.
 * @param bus Common bus handle to clear. NULL is ignored.
 * @note This function does not initialize or deinitialize a backend.
 */
void im_spi_bus_struct_init(im_spi_bus_t *bus);

/**
 * @brief Bind a common SPI bus to a backend implementation.
 * @param bus Common bus handle to bind.
 * @param ops Backend operation table. All callbacks must be non-NULL.
 * @param context Backend context retained by the bus handle.
 * @return IM_OK on success, otherwise an error code.
 * @note The caller must keep @p ops and @p context valid while @p bus is used.
 */
error_code_t im_spi_bus_bind(im_spi_bus_t *bus,
                             const im_spi_bus_ops_t *ops,
                             void *context);

/**
 * @brief Apply one logical device configuration to a bound backend.
 * @param bus Bound common SPI bus handle.
 * @param config Backend-independent device configuration.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_spi_bus_configure(im_spi_bus_t *bus,
                                  const im_spi_device_config_t *config);

/**
 * @brief Initialize the backend bound to a common SPI bus.
 * @param bus Bound common SPI bus handle.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_spi_bus_init(im_spi_bus_t *bus);

/**
 * @brief Execute one complete synchronous SPI transfer.
 * @param bus Initialized common SPI bus handle.
 * @param transfer Transfer buffers and frame count.
 * @param timeout_ms Backend transfer timeout. Zero selects the backend default.
 * @return IM_OK on success, otherwise an error code.
 * @note Backend selection is fixed by im_spi_bus_bind() and is not visible to
 *       normal transfer callers.
 */
error_code_t im_spi_bus_transfer(im_spi_bus_t *bus,
                                 const im_spi_transfer_t *transfer,
                                 uint32_t timeout_ms);

/**
 * @brief Deinitialize the backend bound to a common SPI bus.
 * @param bus Bound common SPI bus handle.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_spi_bus_deinit(im_spi_bus_t *bus);

#ifdef __cplusplus
}
#endif

#endif /* IM_SPI_BUS_H */
