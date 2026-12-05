#include "im_spi_dev.h"

#include "irqflags.h"

#include <string.h>

#define IM_SPI_DEVICE_DEFAULT_CLOCK_HZ      1000000U
#define IM_SPI_DEVICE_BITS_PER_WORD_MIN     1U
#define IM_SPI_DEVICE_BITS_PER_WORD_MAX     32U

typedef struct {
    uint32_t bus_id;
    im_spi_bus_t *bus;
    bool is_registered;
    bool is_open;
} im_spi_registry_entry_t;

static im_spi_registry_entry_t s_im_spi_registry[IM_SPI_BUS_REGISTRY_SIZE];

static bool im_spi_device_config_is_valid(const im_spi_device_config_t *config)
{
    if ((config == NULL) || (config->bus_id == IM_SPI_BUS_ID_INVALID) ||
        (config->clock_hz == 0U) ||
        (config->bits_per_word < IM_SPI_DEVICE_BITS_PER_WORD_MIN) ||
        (config->bits_per_word > IM_SPI_DEVICE_BITS_PER_WORD_MAX) ||
        ((config->clock_polarity != IM_SPI_CLOCK_POLARITY_LOW) &&
         (config->clock_polarity != IM_SPI_CLOCK_POLARITY_HIGH)) ||
        ((config->clock_phase != IM_SPI_CLOCK_PHASE_FIRST_EDGE) &&
         (config->clock_phase != IM_SPI_CLOCK_PHASE_SECOND_EDGE)) ||
        ((config->tx_bit_order != IM_SPI_BIT_ORDER_MSB_FIRST) &&
         (config->tx_bit_order != IM_SPI_BIT_ORDER_LSB_FIRST)) ||
        ((config->rx_bit_order != IM_SPI_BIT_ORDER_MSB_FIRST) &&
         (config->rx_bit_order != IM_SPI_BIT_ORDER_LSB_FIRST)) ||
        ((config->chip_select.active_level != IM_SPI_CS_ACTIVE_LOW) &&
         (config->chip_select.active_level != IM_SPI_CS_ACTIVE_HIGH))) {
        return false;
    }

    switch (config->chip_select.mode) {
    case IM_SPI_CS_MODE_NONE:
        return config->chip_select.control == NULL;
    case IM_SPI_CS_MODE_HARDWARE:
        return config->chip_select.control == NULL;
    case IM_SPI_CS_MODE_SOFTWARE:
        return config->chip_select.control != NULL;
    default:
        return false;
    }
}

static bool im_spi_bus_is_bound(const im_spi_bus_t *bus)
{
    return (bus != NULL) && (bus->ops != NULL) &&
           (bus->ops->configure != NULL) && (bus->ops->init != NULL) &&
           (bus->ops->deinit != NULL) && (bus->ops->transfer != NULL) &&
           (bus->context != NULL);
}

static im_spi_registry_entry_t *im_spi_registry_find(uint32_t bus_id)
{
    size_t index;

    for (index = 0U; index < IM_SPI_BUS_REGISTRY_SIZE; index++) {
        if (s_im_spi_registry[index].is_registered &&
            (s_im_spi_registry[index].bus_id == bus_id)) {
            return &s_im_spi_registry[index];
        }
    }

    return NULL;
}

static im_spi_registry_entry_t *im_spi_registry_empty_find(void)
{
    size_t index;

    for (index = 0U; index < IM_SPI_BUS_REGISTRY_SIZE; index++) {
        if (!s_im_spi_registry[index].is_registered) {
            return &s_im_spi_registry[index];
        }
    }

    return NULL;
}

static im_spi_registry_entry_t *im_spi_registry_device_find(const im_spi_device_t *device)
{
    im_spi_registry_entry_t *entry;

    entry = im_spi_registry_find(device->bus_id);
    if ((entry == NULL) || (entry->bus != device->bus)) {
        return NULL;
    }

    return entry;
}

void im_spi_device_struct_init(im_spi_device_t *device)
{
    if (device == NULL) {
        return;
    }

    (void)memset(device, 0, sizeof(*device));
    device->bus_id = IM_SPI_BUS_ID_INVALID;
}

void im_spi_device_config_struct_init(im_spi_device_config_t *config)
{
    if (config == NULL) {
        return;
    }

    (void)memset(config, 0, sizeof(*config));
    config->bus_id = IM_SPI_BUS_ID_INVALID;
    config->clock_hz = IM_SPI_DEVICE_DEFAULT_CLOCK_HZ;
    config->bits_per_word = 8U;
    config->clock_polarity = IM_SPI_CLOCK_POLARITY_LOW;
    config->clock_phase = IM_SPI_CLOCK_PHASE_FIRST_EDGE;
    config->tx_bit_order = IM_SPI_BIT_ORDER_MSB_FIRST;
    config->rx_bit_order = IM_SPI_BIT_ORDER_MSB_FIRST;
    im_spi_chip_select_config_struct_init(&config->chip_select);
}

error_code_t im_spi_bus_register(uint32_t bus_id, im_spi_bus_t *bus)
{
    im_spi_registry_entry_t *entry;
    irq_flags_t flags;
    size_t index;

    if ((bus_id == IM_SPI_BUS_ID_INVALID) || !im_spi_bus_is_bound(bus)) {
        return IM_ERR_INVALID_PARAM;
    }

    local_irq_save(flags);
    if (im_spi_registry_find(bus_id) != NULL) {
        local_irq_restore(flags);
        return IM_ERR_ALREADY_REGISTERED;
    }
    for (index = 0U; index < IM_SPI_BUS_REGISTRY_SIZE; index++) {
        if (s_im_spi_registry[index].is_registered &&
            (s_im_spi_registry[index].bus == bus)) {
            local_irq_restore(flags);
            return IM_ERR_ALREADY_REGISTERED;
        }
    }

    entry = im_spi_registry_empty_find();
    if (entry == NULL) {
        local_irq_restore(flags);
        return IM_ERR_NO_MEMORY;
    }

    entry->bus_id = bus_id;
    entry->bus = bus;
    entry->is_open = false;
    entry->is_registered = true;
    local_irq_restore(flags);
    return IM_OK;
}

error_code_t im_spi_bus_unregister(uint32_t bus_id)
{
    im_spi_registry_entry_t *entry;
    irq_flags_t flags;

    if (bus_id == IM_SPI_BUS_ID_INVALID) {
        return IM_ERR_INVALID_PARAM;
    }

    local_irq_save(flags);
    entry = im_spi_registry_find(bus_id);
    if (entry == NULL) {
        local_irq_restore(flags);
        return IM_ERR_NOT_FOUND;
    }
    if (entry->is_open) {
        local_irq_restore(flags);
        return IM_ERR_BUSY;
    }

    (void)memset(entry, 0, sizeof(*entry));
    local_irq_restore(flags);
    return IM_OK;
}

error_code_t im_spi_device_open(im_spi_device_t *device, const im_spi_device_config_t *config)
{
    im_spi_registry_entry_t *entry;
    irq_flags_t flags;
    error_code_t ret;

    if ((device == NULL) || !im_spi_device_config_is_valid(config)) {
        return IM_ERR_INVALID_PARAM;
    }
    if (device->is_open) {
        return IM_ERR_BUSY;
    }

    local_irq_save(flags);
    entry = im_spi_registry_find(config->bus_id);
    if (entry == NULL) {
        local_irq_restore(flags);
        return IM_ERR_NOT_FOUND;
    }
    if (entry->is_open) {
        local_irq_restore(flags);
        return IM_ERR_BUSY;
    }
    entry->is_open = true;
    local_irq_restore(flags);

    device->bus = entry->bus;
    device->bus_id = entry->bus_id;
    device->is_open = false;

    ret = im_spi_bus_configure(device->bus, config);
    if (ret == IM_OK) {
        ret = im_spi_bus_init(device->bus);
    }
    if (ret != IM_OK) {
        local_irq_save(flags);
        entry->is_open = false;
        local_irq_restore(flags);
        im_spi_device_struct_init(device);
        return ret;
    }

    device->is_open = true;
    return IM_OK;
}

error_code_t im_spi_device_transfer(im_spi_device_t *device,
                                    const im_spi_transfer_t *transfer,
                                    uint32_t timeout_ms)
{
    if (device == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    if (!device->is_open || (device->bus == NULL)) {
        return IM_ERR_NOT_READY;
    }

    return im_spi_bus_transfer(device->bus, transfer, timeout_ms);
}

error_code_t im_spi_device_close(im_spi_device_t *device)
{
    im_spi_registry_entry_t *entry;
    irq_flags_t flags;
    error_code_t ret;

    if (device == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    if (!device->is_open || (device->bus == NULL)) {
        return IM_ERR_NOT_READY;
    }

    ret = im_spi_bus_deinit(device->bus);

    local_irq_save(flags);
    entry = im_spi_registry_device_find(device);
    if (entry != NULL) {
        entry->is_open = false;
    }
    local_irq_restore(flags);

    im_spi_device_struct_init(device);
    return ret;
}
