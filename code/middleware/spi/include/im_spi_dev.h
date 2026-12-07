/**
 * @file im_spi_dev.h
 * @brief Backend-independent SPI device registration and transfer API.
 */
#ifndef IM_SPI_DEV_H
#define IM_SPI_DEV_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "im_spi_bus.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Invalid or unselected SPI bus identifier. */
#define IM_SPI_BUS_ID_INVALID UINT32_MAX

/** @brief Maximum number of statically registered SPI buses. */
#ifndef IM_SPI_BUS_REGISTRY_SIZE
#define IM_SPI_BUS_REGISTRY_SIZE 8U
#endif

/** @brief SPI clock idle polarity. */
typedef enum {
    IM_SPI_CLOCK_POLARITY_LOW = 0U,
    IM_SPI_CLOCK_POLARITY_HIGH = 1U,
} im_spi_clock_polarity_t;

/** @brief SPI clock sampling phase. */
typedef enum {
    IM_SPI_CLOCK_PHASE_FIRST_EDGE = 0U,
    IM_SPI_CLOCK_PHASE_SECOND_EDGE = 1U,
} im_spi_clock_phase_t;

/** @brief SPI frame bit order. */
typedef enum {
    IM_SPI_BIT_ORDER_MSB_FIRST = 0U,
    IM_SPI_BIT_ORDER_LSB_FIRST = 1U,
} im_spi_bit_order_t;

/**
 * @brief Common per-device settings accepted by hardware and GPIO SPI backends.
 * @note Protocol format is a bus property: hardware buses retain the format
 *       selected when bound, while GPIO SPI buses use standard SPI.
 */
struct im_spi_device_config {
    /** Registered SPI bus selected for this device. */
    uint32_t bus_id;
    /** Requested serial clock in hertz. */
    uint32_t clock_hz;
    /** Number of bits in one transfer frame. */
    uint32_t bits_per_word;
    /** Clock idle polarity. */
    im_spi_clock_polarity_t clock_polarity;
    /** Clock sampling phase. */
    im_spi_clock_phase_t clock_phase;
    /** Transmit frame bit order. */
    im_spi_bit_order_t tx_bit_order;
    /** Receive frame bit order. */
    im_spi_bit_order_t rx_bit_order;
    /** User-selected hardware, software, or disabled CS policy. */
    im_spi_chip_select_config_t chip_select;
    /** Frame value emitted when a transfer has no TX buffer. */
    uint32_t dummy_data;
};

/** @brief Opened backend-independent SPI device handle. */
typedef struct {
    /* Internal state. Do not modify directly. */
    im_spi_bus_t *bus;
    uint32_t bus_id;
    bool is_open;
} im_spi_device_t;

/**
 * @brief Clear a logical SPI device handle before first use.
 * @param device Device handle to clear. NULL is ignored.
 */
void im_spi_device_struct_init(im_spi_device_t *device);

/**
 * @brief Fill a public SPI device configuration with defaults.
 * @param config Configuration to initialize. NULL is ignored.
 * @note Defaults are an invalid bus ID, 1 MHz, 8-bit mode 0, MSB first,
 *       disabled chip select, and zero dummy data.
 */
void im_spi_device_config_struct_init(im_spi_device_config_t *config);

/**
 * @brief Register one pre-bound hardware or GPIO SPI bus.
 * @param bus_id Application-visible bus identifier.
 * @param bus Bound and deinitialized common SPI bus.
 * @return IM_OK on success, IM_ERR_ALREADY_REGISTERED for a duplicate bus or
 *         identifier, otherwise an error code.
 */
error_code_t im_spi_bus_register(uint32_t bus_id, im_spi_bus_t *bus);

/**
 * @brief Remove one idle bus from the SPI registry.
 * @param bus_id Registered bus identifier.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_spi_bus_unregister(uint32_t bus_id);

/**
 * @brief Configure and open one registered SPI bus as a logical device.
 * @param device Device handle to initialize.
 * @param config Public protocol, bus, and chip-select configuration.
 * @return IM_OK on success, otherwise an error code.
 * @note One registered bus can have only one open logical device at a time.
 */
error_code_t im_spi_device_open(im_spi_device_t *device, const im_spi_device_config_t *config);

/**
 * @brief Execute one complete synchronous transfer on an opened device.
 * @param device Opened logical SPI device.
 * @param transfer Transfer buffers and frame count.
 * @param timeout_ms Complete-transfer timeout; zero selects backend default.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_spi_device_transfer(im_spi_device_t *device,
                                    const im_spi_transfer_t *transfer,
                                    uint32_t timeout_ms);

/**
 * @brief Close a logical device and release its registered bus for reuse.
 * @param device Opened logical SPI device.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_spi_device_close(im_spi_device_t *device);

#ifdef __cplusplus
}
#endif

#endif /* IM_SPI_DEV_H */
