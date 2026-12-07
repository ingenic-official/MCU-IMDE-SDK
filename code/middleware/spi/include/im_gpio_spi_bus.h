/**
 * @file im_gpio_spi_bus.h
 * @brief GPIO SPI backend binding for SPI middleware.
 */
#ifndef IM_GPIO_SPI_BUS_H
#define IM_GPIO_SPI_BUS_H

#include "im_gpio_spi.h"
#include "im_spi_dev.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief GPIO SPI adapter state retained by a bound common SPI bus. */
typedef struct {
    /* Internal state. Do not modify directly after binding. */
    im_gpio_spi_t *gpio_spi;
    im_spi_chip_select_config_t chip_select;
} im_gpio_spi_bus_t;

/**
 * @brief Bind a common SPI bus to a GPIO software SPI backend.
 * @param bus Common SPI bus handle to bind.
 * @param gpio_bus Caller-owned GPIO SPI middleware adapter storage.
 * @param gpio_spi Configured GPIO SPI driver handle.
 * @return IM_OK on success, otherwise an error code.
 * @note Register the bound bus with im_spi_bus_register() before opening a
 *       logical SPI device. Pin mapping remains backend-provider data, while
 *       protocol and software chip-select policy are supplied when the device
 *       is opened.
 */
error_code_t im_gpio_spi_bus_bind(im_spi_bus_t *bus,
                                  im_gpio_spi_bus_t *gpio_bus,
                                  im_gpio_spi_t *gpio_spi);

#ifdef __cplusplus
}
#endif

#endif /* IM_GPIO_SPI_BUS_H */
