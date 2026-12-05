#include "im_gpio_spi.h"

#include "im_time.h"
#include "irqflags.h"

#include <stdint.h>

#define GPIO_SPI_HALF_PERIOD_NUMERATOR 500000U

typedef struct {
    uint64_t start_us;
    uint64_t timeout_us;
} im_gpio_spi_deadline_t;

static bool im_gpio_spi_pin_is_unused(const im_gpio_spi_pin_t *pin)
{
    return (pin->gpiox == NULL) && (pin->pin_mask == 0U);
}

static bool im_gpio_spi_pin_is_valid(const im_gpio_spi_pin_t *pin, bool optional)
{
    if (im_gpio_spi_pin_is_unused(pin)) {
        return optional;
    }

    return (pin->gpiox != NULL) && (pin->pin_mask != 0U) &&
           ((pin->pin_mask & (pin->pin_mask - 1U)) == 0U) &&
           hal_gpio_is_pin_valid(pin->gpiox, pin->pin_mask);
}

static bool im_gpio_spi_same_pin(const im_gpio_spi_pin_t *first, const im_gpio_spi_pin_t *second)
{
    if (im_gpio_spi_pin_is_unused(first) || im_gpio_spi_pin_is_unused(second)) {
        return false;
    }

    return (first->gpiox == second->gpiox) &&
           (first->pin_mask == second->pin_mask);
}

static bool im_gpio_spi_config_is_valid(const im_gpio_spi_t *dev)
{
    const im_gpio_spi_pin_t *pins[3];
    size_t first_index;
    size_t second_index;

    if ((dev == NULL) ||
        !im_gpio_spi_pin_is_valid(&dev->clock, false) ||
        !im_gpio_spi_pin_is_valid(&dev->mosi, true) ||
        !im_gpio_spi_pin_is_valid(&dev->miso, true) ||
        (im_gpio_spi_pin_is_unused(&dev->mosi) &&
         im_gpio_spi_pin_is_unused(&dev->miso)) ||
        (dev->clock_hz == 0U) ||
        (dev->clock_hz > IM_GPIO_SPI_MAX_CLOCK_HZ) ||
        (dev->bits_per_word < IM_GPIO_SPI_BITS_PER_WORD_MIN) ||
        (dev->bits_per_word > IM_GPIO_SPI_BITS_PER_WORD_MAX) ||
        ((dev->clock_polarity != IM_GPIO_SPI_CLOCK_POLARITY_LOW) &&
         (dev->clock_polarity != IM_GPIO_SPI_CLOCK_POLARITY_HIGH)) ||
        ((dev->clock_phase != IM_GPIO_SPI_CLOCK_PHASE_FIRST_EDGE) &&
         (dev->clock_phase != IM_GPIO_SPI_CLOCK_PHASE_SECOND_EDGE)) ||
        ((dev->tx_bit_order != IM_GPIO_SPI_BIT_ORDER_MSB_FIRST) &&
         (dev->tx_bit_order != IM_GPIO_SPI_BIT_ORDER_LSB_FIRST)) ||
        ((dev->rx_bit_order != IM_GPIO_SPI_BIT_ORDER_MSB_FIRST) &&
         (dev->rx_bit_order != IM_GPIO_SPI_BIT_ORDER_LSB_FIRST))) {
        return false;
    }

    pins[0] = &dev->clock;
    pins[1] = &dev->mosi;
    pins[2] = &dev->miso;
    for (first_index = 0U; first_index < 3U; first_index++) {
        for (second_index = first_index + 1U; second_index < 3U; second_index++) {
            if (im_gpio_spi_same_pin(pins[first_index], pins[second_index])) {
                return false;
            }
        }
    }

    return true;
}

static error_code_t im_gpio_spi_pin_is_requested(const im_gpio_spi_pin_t *pin)
{
    bool is_requested;
    error_code_t ret;

    if (im_gpio_spi_pin_is_unused(pin)) {
        return IM_OK;
    }

    ret = hal_gpio_is_pin_requested(pin->gpiox, pin->pin_mask, &is_requested);
    if (ret != IM_OK) {
        return ret;
    }

    return is_requested ? IM_OK : IM_ERR_NOT_READY;
}

static error_code_t im_gpio_spi_pins_are_requested(const im_gpio_spi_t *dev)
{
    const im_gpio_spi_pin_t *pins[3] = {
        &dev->clock,
        &dev->mosi,
        &dev->miso,
    };
    size_t index;
    error_code_t ret;

    for (index = 0U; index < 3U; index++) {
        ret = im_gpio_spi_pin_is_requested(pins[index]);
        if (ret != IM_OK) {
            return ret;
        }
    }

    return IM_OK;
}

static error_code_t im_gpio_spi_set_direction(const im_gpio_spi_pin_t *pin, bool output)
{
    if (im_gpio_spi_pin_is_unused(pin)) {
        return IM_OK;
    }

    return output ?
           hal_gpio_set_direction_output(pin->gpiox, pin->pin_mask) :
           hal_gpio_set_direction_input(pin->gpiox, pin->pin_mask);
}

static error_code_t im_gpio_spi_write_pin(const im_gpio_spi_pin_t *pin, bool high)
{
    if (im_gpio_spi_pin_is_unused(pin)) {
        return IM_OK;
    }

    return hal_gpio_write_pin(pin->gpiox,
                              pin->pin_mask,
                              high ? HAL_GPIO_PIN_SET : HAL_GPIO_PIN_RESET);
}

static error_code_t im_gpio_spi_read_pin(const im_gpio_spi_pin_t *pin, bool *high_out)
{
    hal_gpio_pin_state_t state;
    error_code_t ret;

    if ((high_out == NULL) || im_gpio_spi_pin_is_unused(pin)) {
        return IM_ERR_INVALID_PARAM;
    }

    ret = hal_gpio_read_pin(pin->gpiox, pin->pin_mask, &state);
    if (ret == IM_OK) {
        *high_out = state == HAL_GPIO_PIN_SET;
    }
    return ret;
}

static error_code_t im_gpio_spi_clock_set(const im_gpio_spi_t *dev, bool active)
{
    bool idle_high;

    idle_high = dev->clock_polarity == IM_GPIO_SPI_CLOCK_POLARITY_HIGH;
    return im_gpio_spi_write_pin(&dev->clock, active ? !idle_high : idle_high);
}

static im_gpio_spi_deadline_t im_gpio_spi_make_deadline(uint32_t timeout_ms)
{
    im_gpio_spi_deadline_t deadline;

    deadline.start_us = sys_time_get_us();
    deadline.timeout_us = (uint64_t)timeout_ms * 1000ULL;
    return deadline;
}

static bool im_gpio_spi_deadline_expired(const im_gpio_spi_deadline_t *deadline)
{
    return (sys_time_get_us() - deadline->start_us) >= deadline->timeout_us;
}

static error_code_t im_gpio_spi_delay(const im_gpio_spi_t *dev,
                                      const im_gpio_spi_deadline_t *deadline)
{
    if (im_gpio_spi_deadline_expired(deadline)) {
        return IM_ERR_TIMEOUT;
    }

    sys_time_delay_us(dev->half_period_us);
    return im_gpio_spi_deadline_expired(deadline) ? IM_ERR_TIMEOUT : IM_OK;
}

static error_code_t im_gpio_spi_try_lock(im_gpio_spi_t *dev)
{
    irq_flags_t flags;

    local_irq_save(flags);
    if (!dev->is_initialized) {
        local_irq_restore(flags);
        return IM_ERR_NOT_READY;
    }
    if (dev->is_busy) {
        local_irq_restore(flags);
        return IM_ERR_BUSY;
    }

    dev->is_busy = true;
    local_irq_restore(flags);
    return IM_OK;
}

static void im_gpio_spi_unlock(im_gpio_spi_t *dev)
{
    irq_flags_t flags;

    local_irq_save(flags);
    dev->is_busy = false;
    local_irq_restore(flags);
}

static uint32_t im_gpio_spi_bytes_per_frame(uint32_t bits_per_word)
{
    if (bits_per_word <= 8U) {
        return 1U;
    }
    if (bits_per_word <= 16U) {
        return 2U;
    }

    return 4U;
}

static uint32_t im_gpio_spi_word_read(const uint8_t *buffer, uint32_t bytes_per_frame)
{
    uint32_t value = 0U;
    uint32_t byte_index;

    for (byte_index = 0U; byte_index < bytes_per_frame; byte_index++) {
        value |= (uint32_t)buffer[byte_index] << (byte_index * 8U);
    }

    return value;
}

static void im_gpio_spi_word_write(uint8_t *buffer, uint32_t bytes_per_frame, uint32_t value)
{
    uint32_t byte_index;

    for (byte_index = 0U; byte_index < bytes_per_frame; byte_index++) {
        buffer[byte_index] = (uint8_t)((value >> (byte_index * 8U)) & 0xFFU);
    }
}

static uint32_t im_gpio_spi_frame_mask(uint32_t bits_per_word)
{
    if (bits_per_word == 32U) {
        return UINT32_MAX;
    }

    return (UINT32_C(1) << bits_per_word) - 1U;
}

static error_code_t im_gpio_spi_transfer_bit(const im_gpio_spi_t *dev,
                                             bool tx_bit,
                                             bool *rx_bit_out,
                                             const im_gpio_spi_deadline_t *deadline)
{
    error_code_t ret;

    /*
     * CPHA=0: establish MOSI while the clock is idle, sample MISO after
     * the leading edge drives the CPOL-selected active clock level, then
     * return the clock to idle on the trailing edge.
     */
    if (dev->clock_phase == IM_GPIO_SPI_CLOCK_PHASE_FIRST_EDGE) {
        if (!im_gpio_spi_pin_is_unused(&dev->mosi)) {
            ret = im_gpio_spi_write_pin(&dev->mosi, tx_bit);
            if (ret != IM_OK) {
                return ret;
            }
        }

        ret = im_gpio_spi_delay(dev, deadline);
        if (ret != IM_OK) {
            return ret;
        }
        ret = im_gpio_spi_clock_set(dev, true);
        if (ret != IM_OK) {
            return ret;
        }
        ret = im_gpio_spi_delay(dev, deadline);
        if (ret != IM_OK) {
            return ret;
        }

        if (!im_gpio_spi_pin_is_unused(&dev->miso)) {
            ret = im_gpio_spi_read_pin(&dev->miso, rx_bit_out);
            if (ret != IM_OK) {
                return ret;
            }
        } else {
            *rx_bit_out = false;
        }

        return im_gpio_spi_clock_set(dev, false);
    }

    /*
     * CPHA=1: the leading edge drives the clock active before MOSI changes;
     * the trailing edge is the sampling edge, so read MISO after the clock
     * returns to its CPOL-selected idle level.
     */
    ret = im_gpio_spi_clock_set(dev, true);
    if (ret != IM_OK) {
        return ret;
    }
    if (!im_gpio_spi_pin_is_unused(&dev->mosi)) {
        ret = im_gpio_spi_write_pin(&dev->mosi, tx_bit);
        if (ret != IM_OK) {
            return ret;
        }
    }

    ret = im_gpio_spi_delay(dev, deadline);
    if (ret != IM_OK) {
        return ret;
    }
    ret = im_gpio_spi_clock_set(dev, false);
    if (ret != IM_OK) {
        return ret;
    }
    ret = im_gpio_spi_delay(dev, deadline);
    if (ret != IM_OK) {
        return ret;
    }

    if (!im_gpio_spi_pin_is_unused(&dev->miso)) {
        return im_gpio_spi_read_pin(&dev->miso, rx_bit_out);
    }

    *rx_bit_out = false;
    return IM_OK;
}

static error_code_t im_gpio_spi_transfer_frame(const im_gpio_spi_t *dev,
                                               uint32_t tx_value,
                                               uint32_t *rx_value_out,
                                               const im_gpio_spi_deadline_t *deadline)
{
    uint32_t bit_index;
    uint32_t tx_position;
    uint32_t rx_position;
    uint32_t rx_value = 0U;
    bool rx_bit;
    error_code_t ret;

    for (bit_index = 0U; bit_index < dev->bits_per_word; bit_index++) {
        if (im_gpio_spi_deadline_expired(deadline)) {
            return IM_ERR_TIMEOUT;
        }

        tx_position = (dev->tx_bit_order == IM_GPIO_SPI_BIT_ORDER_MSB_FIRST) ?
                      (dev->bits_per_word - 1U - bit_index) : bit_index;
        rx_position = (dev->rx_bit_order == IM_GPIO_SPI_BIT_ORDER_MSB_FIRST) ?
                      (dev->bits_per_word - 1U - bit_index) : bit_index;

        ret = im_gpio_spi_transfer_bit(dev,
                                       (tx_value & (UINT32_C(1) << tx_position)) != 0U,
                                       &rx_bit,
                                       deadline);
        if (ret != IM_OK) {
            return ret;
        }
        if (rx_bit) {
            rx_value |= UINT32_C(1) << rx_position;
        }
    }

    *rx_value_out = rx_value;
    return IM_OK;
}

void im_gpio_spi_struct_init(im_gpio_spi_t *dev)
{
    if (dev == NULL) {
        return;
    }

    dev->clock.gpiox = NULL;
    dev->clock.pin_mask = 0U;
    dev->mosi.gpiox = NULL;
    dev->mosi.pin_mask = 0U;
    dev->miso.gpiox = NULL;
    dev->miso.pin_mask = 0U;
    dev->clock_hz = IM_GPIO_SPI_DEFAULT_CLOCK_HZ;
    dev->bits_per_word = 8U;
    dev->clock_polarity = IM_GPIO_SPI_CLOCK_POLARITY_LOW;
    dev->clock_phase = IM_GPIO_SPI_CLOCK_PHASE_FIRST_EDGE;
    dev->tx_bit_order = IM_GPIO_SPI_BIT_ORDER_MSB_FIRST;
    dev->rx_bit_order = IM_GPIO_SPI_BIT_ORDER_MSB_FIRST;
    dev->dummy_data = 0U;
    dev->half_period_us = 0U;
    dev->is_initialized = false;
    dev->is_busy = false;
}

error_code_t im_gpio_spi_init(im_gpio_spi_t *dev)
{
    error_code_t ret;

    if (!im_gpio_spi_config_is_valid(dev)) {
        return IM_ERR_INVALID_PARAM;
    }
    if (dev->is_initialized) {
        return IM_ERR_BUSY;
    }
    if (!sys_time_is_initialized()) {
        return IM_ERR_NOT_READY;
    }

    ret = im_gpio_spi_pins_are_requested(dev);
    if (ret != IM_OK) {
        return ret;
    }

    dev->half_period_us = (GPIO_SPI_HALF_PERIOD_NUMERATOR + dev->clock_hz - 1U) / dev->clock_hz;
    dev->is_busy = false;

    ret = im_gpio_spi_set_direction(&dev->miso, false);
    if (ret == IM_OK) {
        ret = im_gpio_spi_set_direction(&dev->mosi, true);
    }
    if (ret == IM_OK) {
        ret = im_gpio_spi_write_pin(&dev->mosi, false);
    }
    if (ret == IM_OK) {
        ret = im_gpio_spi_set_direction(&dev->clock, true);
    }
    if (ret == IM_OK) {
        ret = im_gpio_spi_clock_set(dev, false);
    }
    if (ret != IM_OK) {
        dev->half_period_us = 0U;
        return ret;
    }

    dev->is_initialized = true;
    return IM_OK;
}

error_code_t im_gpio_spi_master_transfer(im_gpio_spi_t *dev,
                                         const im_gpio_spi_transfer_t *transfer,
                                         uint32_t timeout_ms)
{
    im_gpio_spi_deadline_t deadline;
    const uint8_t *tx_buffer;
    uint8_t *rx_buffer;
    uint32_t bytes_per_frame;
    uint32_t frame_mask;
    uint32_t tx_value;
    uint32_t rx_value;
    size_t frame_index;
    error_code_t cleanup_ret;
    error_code_t ret;

    if ((dev == NULL) || (transfer == NULL) || (transfer->frame_count == 0U) ||
        (timeout_ms == 0U) ||
        ((transfer->tx_buffer == NULL) && (transfer->rx_buffer == NULL))) {
        return IM_ERR_INVALID_PARAM;
    }
    if (((transfer->tx_buffer != NULL) && im_gpio_spi_pin_is_unused(&dev->mosi)) ||
        ((transfer->rx_buffer != NULL) && im_gpio_spi_pin_is_unused(&dev->miso))) {
        return IM_ERR_UNSUPPORTED;
    }

    bytes_per_frame = im_gpio_spi_bytes_per_frame(dev->bits_per_word);
    if (transfer->frame_count > (SIZE_MAX / bytes_per_frame)) {
        return IM_ERR_INVALID_PARAM;
    }

    ret = im_gpio_spi_try_lock(dev);
    if (ret != IM_OK) {
        return ret;
    }

    deadline = im_gpio_spi_make_deadline(timeout_ms);
    tx_buffer = (const uint8_t *)transfer->tx_buffer;
    rx_buffer = (uint8_t *)transfer->rx_buffer;
    frame_mask = im_gpio_spi_frame_mask(dev->bits_per_word);

    ret = im_gpio_spi_clock_set(dev, false);
    if (ret == IM_OK) {
        ret = im_gpio_spi_delay(dev, &deadline);
    }

    for (frame_index = 0U;
         (ret == IM_OK) && (frame_index < transfer->frame_count);
         frame_index++) {
        tx_value = (tx_buffer != NULL) ?
                   im_gpio_spi_word_read(tx_buffer, bytes_per_frame) :
                   dev->dummy_data;
        tx_value &= frame_mask;

        ret = im_gpio_spi_transfer_frame(dev, tx_value, &rx_value, &deadline);
        if (ret != IM_OK) {
            break;
        }

        if (rx_buffer != NULL) {
            im_gpio_spi_word_write(rx_buffer, bytes_per_frame, rx_value & frame_mask);
            rx_buffer += bytes_per_frame;
        }
        if (tx_buffer != NULL) {
            tx_buffer += bytes_per_frame;
        }
    }

    if (ret == IM_OK) {
        ret = im_gpio_spi_delay(dev, &deadline);
    }
    cleanup_ret = im_gpio_spi_clock_set(dev, false);
    if ((ret == IM_OK) && (cleanup_ret != IM_OK)) {
        ret = cleanup_ret;
    }

    im_gpio_spi_unlock(dev);
    return ret;
}

error_code_t im_gpio_spi_deinit(im_gpio_spi_t *dev)
{
    error_code_t cleanup_ret;
    error_code_t ret;

    if (dev == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    ret = im_gpio_spi_try_lock(dev);
    if (ret != IM_OK) {
        return ret;
    }

    ret = im_gpio_spi_clock_set(dev, false);
    cleanup_ret = im_gpio_spi_write_pin(&dev->mosi, false);
    if ((ret == IM_OK) && (cleanup_ret != IM_OK)) {
        ret = cleanup_ret;
    }

    dev->is_initialized = false;
    dev->half_period_us = 0U;
    im_gpio_spi_unlock(dev);
    return ret;
}
