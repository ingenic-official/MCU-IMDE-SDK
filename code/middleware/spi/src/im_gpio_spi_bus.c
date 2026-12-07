#include "im_gpio_spi_bus.h"

#define GPIO_SPI_BUS_DEFAULT_TIMEOUT_MS 1000U

static bool im_gpio_spi_bus_cs_active_level_is_valid(
    im_spi_cs_active_level_t active_level)
{
    return (active_level == IM_SPI_CS_ACTIVE_LOW) ||
           (active_level == IM_SPI_CS_ACTIVE_HIGH);
}

static error_code_t im_gpio_spi_bus_config_validate(
    const im_spi_device_config_t *config)
{
    if ((config == NULL) || (config->clock_hz == 0U) ||
        (config->clock_hz > IM_GPIO_SPI_MAX_CLOCK_HZ) ||
        (config->bits_per_word < IM_GPIO_SPI_BITS_PER_WORD_MIN) ||
        (config->bits_per_word > IM_GPIO_SPI_BITS_PER_WORD_MAX) ||
        ((config->clock_polarity != IM_SPI_CLOCK_POLARITY_LOW) &&
         (config->clock_polarity != IM_SPI_CLOCK_POLARITY_HIGH)) ||
        ((config->clock_phase != IM_SPI_CLOCK_PHASE_FIRST_EDGE) &&
         (config->clock_phase != IM_SPI_CLOCK_PHASE_SECOND_EDGE)) ||
        ((config->tx_bit_order != IM_SPI_BIT_ORDER_MSB_FIRST) &&
         (config->tx_bit_order != IM_SPI_BIT_ORDER_LSB_FIRST)) ||
        ((config->rx_bit_order != IM_SPI_BIT_ORDER_MSB_FIRST) &&
         (config->rx_bit_order != IM_SPI_BIT_ORDER_LSB_FIRST)) ||
        !im_gpio_spi_bus_cs_active_level_is_valid(config->chip_select.active_level)) {
        return IM_ERR_INVALID_PARAM;
    }

    switch (config->chip_select.mode) {
    case IM_SPI_CS_MODE_NONE:
        return ((config->chip_select.prepare == NULL) &&
                (config->chip_select.control == NULL)) ?
               IM_OK : IM_ERR_INVALID_PARAM;

    case IM_SPI_CS_MODE_SOFTWARE:
        return (config->chip_select.control != NULL) ? IM_OK : IM_ERR_INVALID_PARAM;

    case IM_SPI_CS_MODE_HARDWARE:
        return IM_ERR_UNSUPPORTED;

    default:
        return IM_ERR_INVALID_PARAM;
    }
}

static error_code_t im_gpio_spi_bus_chip_select_prepare(im_gpio_spi_bus_t *gpio_bus)
{
    const im_spi_chip_select_config_t *chip_select = &gpio_bus->chip_select;

    if (chip_select->prepare == NULL) {
        return IM_OK;
    }

    return chip_select->prepare(chip_select->context,
                                chip_select->mode,
                                chip_select->active_level);
}

static error_code_t im_gpio_spi_bus_chip_select_set(im_gpio_spi_bus_t *gpio_bus, bool active)
{
    const im_spi_chip_select_config_t *chip_select = &gpio_bus->chip_select;

    if (chip_select->mode == IM_SPI_CS_MODE_NONE) {
        return IM_OK;
    }
    if ((chip_select->mode != IM_SPI_CS_MODE_SOFTWARE) ||
        (chip_select->control == NULL)) {
        return IM_ERR_NOT_READY;
    }

    return chip_select->control(chip_select->context,
                                chip_select->active_level,
                                active);
}

static error_code_t im_gpio_spi_bus_configure(
    void *context,
    const im_spi_device_config_t *config)
{
    im_gpio_spi_bus_t *gpio_bus = (im_gpio_spi_bus_t *)context;
    im_gpio_spi_t *gpio_spi;
    error_code_t ret;

    if ((gpio_bus == NULL) || (gpio_bus->gpio_spi == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }
    if (gpio_bus->gpio_spi->is_initialized) {
        return IM_ERR_BUSY;
    }

    ret = im_gpio_spi_bus_config_validate(config);
    if (ret != IM_OK) {
        return ret;
    }

    gpio_spi = gpio_bus->gpio_spi;
    gpio_spi->clock_hz = config->clock_hz;
    gpio_spi->bits_per_word = config->bits_per_word;
    gpio_spi->clock_polarity =
        (config->clock_polarity == IM_SPI_CLOCK_POLARITY_HIGH) ?
        IM_GPIO_SPI_CLOCK_POLARITY_HIGH : IM_GPIO_SPI_CLOCK_POLARITY_LOW;
    gpio_spi->clock_phase =
        (config->clock_phase == IM_SPI_CLOCK_PHASE_SECOND_EDGE) ?
        IM_GPIO_SPI_CLOCK_PHASE_SECOND_EDGE : IM_GPIO_SPI_CLOCK_PHASE_FIRST_EDGE;
    gpio_spi->tx_bit_order =
        (config->tx_bit_order == IM_SPI_BIT_ORDER_LSB_FIRST) ?
        IM_GPIO_SPI_BIT_ORDER_LSB_FIRST : IM_GPIO_SPI_BIT_ORDER_MSB_FIRST;
    gpio_spi->rx_bit_order =
        (config->rx_bit_order == IM_SPI_BIT_ORDER_LSB_FIRST) ?
        IM_GPIO_SPI_BIT_ORDER_LSB_FIRST : IM_GPIO_SPI_BIT_ORDER_MSB_FIRST;
    gpio_spi->dummy_data = config->dummy_data;
    gpio_bus->chip_select = config->chip_select;
    return IM_OK;
}

static error_code_t im_gpio_spi_bus_init(void *context)
{
    im_gpio_spi_bus_t *gpio_bus = (im_gpio_spi_bus_t *)context;
    error_code_t ret;

    if ((gpio_bus == NULL) || (gpio_bus->gpio_spi == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }

    ret = im_gpio_spi_init(gpio_bus->gpio_spi);
    if (ret != IM_OK) {
        return ret;
    }

    ret = im_gpio_spi_bus_chip_select_prepare(gpio_bus);
    if (ret == IM_OK) {
        ret = im_gpio_spi_bus_chip_select_set(gpio_bus, false);
    }
    if (ret != IM_OK) {
        (void)im_gpio_spi_deinit(gpio_bus->gpio_spi);
    }
    return ret;
}

static error_code_t im_gpio_spi_bus_deinit(void *context)
{
    im_gpio_spi_bus_t *gpio_bus = (im_gpio_spi_bus_t *)context;
    error_code_t cleanup_ret;
    error_code_t ret;

    if ((gpio_bus == NULL) || (gpio_bus->gpio_spi == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }

    ret = im_gpio_spi_bus_chip_select_set(gpio_bus, false);
    cleanup_ret = im_gpio_spi_deinit(gpio_bus->gpio_spi);
    if (ret == IM_OK) {
        ret = cleanup_ret;
    }
    return ret;
}

static error_code_t im_gpio_spi_bus_transfer(void *context,
                                             const im_spi_transfer_t *transfer,
                                             uint32_t timeout_ms)
{
    im_gpio_spi_bus_t *gpio_bus = (im_gpio_spi_bus_t *)context;
    im_gpio_spi_transfer_t gpio_transfer;
    error_code_t cleanup_ret;
    error_code_t ret;

    if ((gpio_bus == NULL) || (gpio_bus->gpio_spi == NULL) ||
        (transfer == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }

    gpio_transfer.tx_buffer = transfer->tx_buffer;
    gpio_transfer.rx_buffer = transfer->rx_buffer;
    gpio_transfer.frame_count = transfer->frame_count;
    if (timeout_ms == 0U) {
        timeout_ms = GPIO_SPI_BUS_DEFAULT_TIMEOUT_MS;
    }

    ret = im_gpio_spi_bus_chip_select_set(gpio_bus, true);
    if (ret == IM_OK) {
        ret = im_gpio_spi_master_transfer(gpio_bus->gpio_spi,
                                          &gpio_transfer,
                                          timeout_ms);
    }
    cleanup_ret = im_gpio_spi_bus_chip_select_set(gpio_bus, false);
    if ((ret == IM_OK) && (cleanup_ret != IM_OK)) {
        ret = cleanup_ret;
    }
    return ret;
}

static const im_spi_bus_ops_t s_im_gpio_spi_bus_ops = {
    .configure = im_gpio_spi_bus_configure,
    .init = im_gpio_spi_bus_init,
    .deinit = im_gpio_spi_bus_deinit,
    .transfer = im_gpio_spi_bus_transfer,
};

error_code_t im_gpio_spi_bus_bind(im_spi_bus_t *bus,
                                  im_gpio_spi_bus_t *gpio_bus,
                                  im_gpio_spi_t *gpio_spi)
{
    error_code_t ret;

    if ((bus == NULL) || (gpio_bus == NULL) || (gpio_spi == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }

    gpio_bus->gpio_spi = gpio_spi;
    im_spi_chip_select_config_struct_init(&gpio_bus->chip_select);
    ret = im_spi_bus_bind(bus, &s_im_gpio_spi_bus_ops, gpio_bus);
    if (ret != IM_OK) {
        gpio_bus->gpio_spi = NULL;
    }
    return ret;
}
