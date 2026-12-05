#include "im_spi_bus.h"

#include <string.h>

static bool im_spi_bus_transfer_is_valid(const im_spi_transfer_t *transfer)
{
    return (transfer != NULL) && (transfer->frame_count != 0U) &&
           ((transfer->tx_buffer != NULL) || (transfer->rx_buffer != NULL));
}

static bool im_spi_chip_select_active_level_is_valid(
    im_spi_cs_active_level_t active_level)
{
    return (active_level == IM_SPI_CS_ACTIVE_LOW) ||
           (active_level == IM_SPI_CS_ACTIVE_HIGH);
}

void im_spi_chip_select_config_struct_init(im_spi_chip_select_config_t *config)
{
    im_spi_chip_select_disable(config);
}

error_code_t im_spi_chip_select_hardware_config(im_spi_chip_select_config_t *config,
                                                uint32_t hardware_index,
                                                im_spi_cs_active_level_t active_level,
                                                im_spi_cs_prepare_t prepare,
                                                void *context)
{
    if ((config == NULL) ||
        !im_spi_chip_select_active_level_is_valid(active_level)) {
        return IM_ERR_INVALID_PARAM;
    }

    config->mode = IM_SPI_CS_MODE_HARDWARE;
    config->hardware_index = hardware_index;
    config->active_level = active_level;
    config->prepare = prepare;
    config->control = NULL;
    config->context = context;
    return IM_OK;
}

error_code_t im_spi_chip_select_software_config(im_spi_chip_select_config_t *config,
                                                im_spi_cs_active_level_t active_level,
                                                im_spi_cs_prepare_t prepare,
                                                im_spi_cs_control_t control,
                                                void *context)
{
    if ((config == NULL) || (control == NULL) ||
        !im_spi_chip_select_active_level_is_valid(active_level)) {
        return IM_ERR_INVALID_PARAM;
    }

    config->mode = IM_SPI_CS_MODE_SOFTWARE;
    config->hardware_index = 0U;
    config->active_level = active_level;
    config->prepare = prepare;
    config->control = control;
    config->context = context;
    return IM_OK;
}

void im_spi_chip_select_disable(im_spi_chip_select_config_t *config)
{
    if (config == NULL) {
        return;
    }

    (void)memset(config, 0, sizeof(*config));
    config->mode = IM_SPI_CS_MODE_NONE;
    config->active_level = IM_SPI_CS_ACTIVE_LOW;
}

void im_spi_bus_struct_init(im_spi_bus_t *bus)
{
    if (bus == NULL) {
        return;
    }

    bus->ops = NULL;
    bus->context = NULL;
}

error_code_t im_spi_bus_bind(im_spi_bus_t *bus,
                             const im_spi_bus_ops_t *ops,
                             void *context)
{
    if ((bus == NULL) || (ops == NULL) || (ops->configure == NULL) ||
        (ops->init == NULL) || (ops->deinit == NULL) ||
        (ops->transfer == NULL) || (context == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }

    bus->ops = ops;
    bus->context = context;
    return IM_OK;
}

error_code_t im_spi_bus_configure(im_spi_bus_t *bus, const im_spi_device_config_t *config)
{
    if ((bus == NULL) || (config == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }
    if ((bus->ops == NULL) || (bus->ops->configure == NULL) ||
        (bus->context == NULL)) {
        return IM_ERR_NOT_READY;
    }

    return bus->ops->configure(bus->context, config);
}

error_code_t im_spi_bus_init(im_spi_bus_t *bus)
{
    if (bus == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    if ((bus->ops == NULL) || (bus->ops->init == NULL) || (bus->context == NULL)) {
        return IM_ERR_NOT_READY;
    }

    return bus->ops->init(bus->context);
}

error_code_t im_spi_bus_transfer(im_spi_bus_t *bus,
                                 const im_spi_transfer_t *transfer,
                                 uint32_t timeout_ms)
{
    if ((bus == NULL) || !im_spi_bus_transfer_is_valid(transfer)) {
        return IM_ERR_INVALID_PARAM;
    }
    if ((bus->ops == NULL) || (bus->ops->transfer == NULL) || (bus->context == NULL)) {
        return IM_ERR_NOT_READY;
    }

    return bus->ops->transfer(bus->context, transfer, timeout_ms);
}

error_code_t im_spi_bus_deinit(im_spi_bus_t *bus)
{
    if (bus == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    if ((bus->ops == NULL) || (bus->ops->deinit == NULL) || (bus->context == NULL)) {
        return IM_ERR_NOT_READY;
    }

    return bus->ops->deinit(bus->context);
}
