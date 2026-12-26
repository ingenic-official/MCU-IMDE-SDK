#include "im_spi.h"
#include "im_spi_dev.h"

#include "im_cache.h"
#include "im_irq.h"
#include "im_time.h"
#include "irqflags.h"

#include <stdint.h>
#include <string.h>

#define IM_SPI_DUMMY_DATA                  0U
#define IM_SPI_DEFAULT_TX_THRESHOLD        8U
#define IM_SPI_DEFAULT_RX_THRESHOLD        12U
#define IM_SPI_THRESHOLD_UNIT_FRAMES       8U
#define IM_SPI_IRQ_RX_CHUNK_FRAMES         ((HAL_SPI_FIFO_DEPTH * 3U) / 4U)
#define IM_SPI_DMA_PREFILL_CLOCK_LIMIT_HZ  (10U * 1000U * 1000U)
#define IM_SPI_DMA_DONE_TX                 (1U << 0U)
#define IM_SPI_DMA_DONE_RX                 (1U << 1U)
#define IM_SPI_DMA_FINISHING               (1U << 3U)
#define IM_SPI_DEFAULT_IRQ_NAME            "im_spi"
#define IM_SPI_IRQ_MASK                    ((uint32_t)HAL_SPI_IRQ_RX_THRESHOLD | \
                                            (uint32_t)HAL_SPI_IRQ_TX_UNDERRUN | \
                                            (uint32_t)HAL_SPI_IRQ_RX_OVERRUN | \
                                            (uint32_t)HAL_SPI_IRQ_END)
static void im_spi_irq_entry(uint32_t irq_id, void *user_ctx)
{
    im_spi_t *dev = (im_spi_t *)user_ctx;

    (void)irq_id;
    if ((dev == NULL) || (dev->hal_handle.is_initialized == false)) {
        return;
    }

    hal_spi_irq_handler(&dev->hal_handle);
}

static void im_spi_irq_close(im_spi_t *dev)
{
    if (dev == NULL) {
        return;
    }

    if (dev->irq_enabled) {
        (void)sys_irq_disable(dev->config.irq_id);
        dev->irq_enabled = false;
    }
    if (dev->irq_registered) {
        (void)sys_irq_release(dev->config.irq_id);
        dev->irq_registered = false;
    }
}

static error_code_t im_spi_irq_open(im_spi_t *dev)
{
    error_code_t ret;
    const char *irq_name;

    if (dev == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    if (dev->config.transfer_mode != IM_SPI_TRANSFER_IRQ) {
        return IM_OK;
    }

    if ((dev->config.irq_id <= (uint32_t)IRQ_PLIC_START) ||
        (dev->config.irq_id >= (uint32_t)IRQ_NUMS)) {
        return IM_ERR_INVALID_PARAM;
    }

    irq_name = (dev->config.irq_name != NULL) ? dev->config.irq_name : IM_SPI_DEFAULT_IRQ_NAME;
    ret = sys_irq_request(dev->config.irq_id, im_spi_irq_entry, irq_name, dev);
    if (ret != IM_OK) {
        return ret;
    }
    dev->irq_registered = true;

    ret = sys_irq_enable(dev->config.irq_id);
    if (ret != IM_OK) {
        im_spi_irq_close(dev);
        return ret;
    }
    dev->irq_enabled = true;
    return IM_OK;
}

static uint32_t im_spi_effective_timeout(uint32_t timeout_ms)
{
    return (timeout_ms == 0U) ? IM_SPI_DEFAULT_TIMEOUT_MS : timeout_ms;
}

static uint32_t im_spi_bytes_per_frame(uint32_t bits_per_word)
{
    if (bits_per_word <= 8U) {
        return 1U;
    }
    if (bits_per_word <= 16U) {
        return 2U;
    }

    return 4U;
}

static bool im_spi_cs_active_level_is_valid(im_spi_cs_active_level_t active_level)
{
    return (active_level == IM_SPI_CS_ACTIVE_LOW) ||
           (active_level == IM_SPI_CS_ACTIVE_HIGH);
}

static void im_spi_chip_select_hal_config_apply(im_spi_config_t *config)
{
    if (config->chip_select.mode == IM_SPI_CS_MODE_HARDWARE) {
        config->hal_config.hardware_chip_select = config->chip_select.hardware_index;
        config->hal_config.hardware_cs_active_level =
            (config->chip_select.active_level == IM_SPI_CS_ACTIVE_HIGH) ?
            HAL_SPI_CS_ACTIVE_HIGH : HAL_SPI_CS_ACTIVE_LOW;
        return;
    }

    config->hal_config.hardware_chip_select = HAL_SPI_HARDWARE_CHIP_SELECT_NONE;
}

static error_code_t im_spi_chip_select_validate(const im_spi_config_t *config)
{
    if (config == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    switch (config->chip_select.mode) {
    case IM_SPI_CS_MODE_NONE:
        return IM_OK;

    case IM_SPI_CS_MODE_HARDWARE:
        if (!im_spi_cs_active_level_is_valid(config->chip_select.active_level) ||
            (config->chip_select.hardware_index > HAL_SPI_HARDWARE_CHIP_SELECT_MAX) ||
            (config->chip_select.control != NULL)) {
            return IM_ERR_INVALID_PARAM;
        }
        return IM_OK;

    case IM_SPI_CS_MODE_SOFTWARE:
        if (!im_spi_cs_active_level_is_valid(config->chip_select.active_level) ||
            (config->chip_select.control == NULL)) {
            return IM_ERR_INVALID_PARAM;
        }
        return IM_OK;

    default:
        return IM_ERR_INVALID_PARAM;
    }
}

static error_code_t im_spi_chip_select_prepare(im_spi_t *dev)
{
    const im_spi_chip_select_config_t *chip_select;

    if (dev == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    chip_select = &dev->config.chip_select;
    if (chip_select->prepare == NULL) {
        return IM_OK;
    }

    return chip_select->prepare(chip_select->context,
                                chip_select->mode,
                                chip_select->active_level);
}

static error_code_t im_spi_chip_select_set(im_spi_t *dev, bool is_active)
{
    const im_spi_chip_select_config_t *chip_select;

    if (dev == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    chip_select = &dev->config.chip_select;
    if (chip_select->mode != IM_SPI_CS_MODE_SOFTWARE) {
        return IM_OK;
    }
    if (chip_select->control == NULL) {
        return IM_ERR_NOT_READY;
    }

    return chip_select->control(chip_select->context,
                                chip_select->active_level,
                                is_active);
}

static uint32_t im_spi_word_read(const uint8_t *buf, size_t frame_index, uint32_t bytes_per_frame)
{
    uint32_t value = 0U;
    uint32_t byte_index;

    if (buf == NULL) {
        return IM_SPI_DUMMY_DATA;
    }

    for (byte_index = 0U; byte_index < bytes_per_frame; byte_index++) {
        value |= (uint32_t)buf[(frame_index * bytes_per_frame) + byte_index] << (byte_index * 8U);
    }

    return value;
}

static void im_spi_word_write(uint8_t *buf,
                              size_t frame_index,
                              uint32_t bytes_per_frame,
                              uint32_t value)
{
    uint32_t byte_index;

    if (buf == NULL) {
        return;
    }

    for (byte_index = 0U; byte_index < bytes_per_frame; byte_index++) {
        buf[(frame_index * bytes_per_frame) + byte_index] =
            (uint8_t)((value >> (byte_index * 8U)) & 0xFFU);
    }
}

static void im_spi_emit_event(im_spi_t *dev, error_code_t status)
{
    im_spi_event_t event;

    if (dev->config.callback == NULL) {
        return;
    }

    if (status == IM_OK) {
        event = IM_SPI_EVENT_TRANSFER_DONE;
    } else if (status == IM_ERR_TIMEOUT) {
        event = IM_SPI_EVENT_TRANSFER_TIMEOUT;
    } else {
        event = IM_SPI_EVENT_TRANSFER_ERROR;
    }

    dev->config.callback(dev, event, dev->config.user_data);
}

static uint32_t im_spi_tx_word_next(im_spi_t *dev)
{
    uint32_t value;

    if ((dev->tx_buf == NULL) || (dev->tx_remaining == 0U)) {
        return dev->dummy_data;
    }

    value = im_spi_word_read(dev->tx_buf, 0U, dev->bytes_per_frame);
    dev->tx_buf += dev->bytes_per_frame;
    dev->tx_remaining--;
    return value;
}

static void im_spi_rx_word_next(im_spi_t *dev, uint32_t value)
{
    if ((dev->rx_buf == NULL) || (dev->rx_remaining == 0U)) {
        return;
    }

    im_spi_word_write(dev->rx_buf, 0U, dev->bytes_per_frame, value);
    dev->rx_buf += dev->bytes_per_frame;
    dev->rx_remaining--;
}

static error_code_t im_spi_prepare_transfer(im_spi_t *dev, const im_spi_transfer_t *transfer)
{
    if ((dev == NULL) || (transfer == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }
    if ((transfer->frame_count == 0U) ||
        ((transfer->tx_buffer == NULL) && (transfer->rx_buffer == NULL))) {
        return IM_ERR_INVALID_PARAM;
    }

    dev->tx_buf = (const uint8_t *)transfer->tx_buffer;
    dev->rx_buf = (uint8_t *)transfer->rx_buffer;
    dev->tx_remaining = (transfer->tx_buffer != NULL) ? transfer->frame_count : 0U;
    dev->rx_remaining = (transfer->rx_buffer != NULL) ? transfer->frame_count : 0U;
    dev->clock_remaining = transfer->frame_count;
    dev->rx_to_read = transfer->frame_count;
    dev->bytes_per_frame = im_spi_bytes_per_frame(dev->hal_handle.config.bits_per_word);
    dev->dummy_data = dev->config.dummy_data;
    dev->last_status = IM_ERR_NOT_READY;

    return IM_OK;
}

static error_code_t im_spi_check_hw_error(im_spi_t *dev)
{
    uint32_t status;
    uint32_t error_status;
    error_code_t ret;

    ret = hal_spi_status_get(&dev->hal_handle, &status);
    if (ret != IM_OK) {
        return ret;
    }

    error_status = status & ((uint32_t)HAL_SPI_STATUS_TX_UNDERRUN |
                             (uint32_t)HAL_SPI_STATUS_RX_OVERRUN);
    if (error_status == 0U) {
        return IM_OK;
    }

    if ((error_status & (uint32_t)HAL_SPI_STATUS_TX_UNDERRUN) != 0U) {
        dev->hal_handle.error_code |= HAL_SPI_ERROR_TX_UNDERRUN;
    }
    if ((error_status & (uint32_t)HAL_SPI_STATUS_RX_OVERRUN) != 0U) {
        dev->hal_handle.error_code |= HAL_SPI_ERROR_RX_OVERRUN;
    }

    (void)hal_spi_status_clear(&dev->hal_handle, error_status);
    return IM_ERR_NOT_READY;
}

static bool im_spi_timeout_expired(uint64_t start_us, uint64_t timeout_us)
{
    return (sys_time_get_us() - start_us) >= timeout_us;
}

static error_code_t im_spi_rx_fifo_read(im_spi_t *dev, uint32_t frame_count)
{
    uint32_t index;
    uint32_t value;
    error_code_t ret;

    if (frame_count > dev->rx_to_read) {
        frame_count = (uint32_t)dev->rx_to_read;
    }

    for (index = 0U; index < frame_count; index++) {
        ret = hal_spi_fifo_read(&dev->hal_handle, &value);
        if (ret != IM_OK) {
            return ret;
        }
        im_spi_rx_word_next(dev, value);
        dev->rx_to_read--;
    }

    return IM_OK;
}

static error_code_t im_spi_tx_fifo_fill(im_spi_t *dev)
{
    hal_spi_fifo_level_t level;
    size_t outstanding;
    size_t rx_space;
    uint32_t index;
    error_code_t ret;

    ret = hal_spi_fifo_level_get(&dev->hal_handle, &level);
    if (ret != IM_OK) {
        return ret;
    }

    if (level.tx_space > dev->clock_remaining) {
        level.tx_space = (uint32_t)dev->clock_remaining;
    }

    /* Every queued frame can produce one RX frame, including frames already
     * in the shift register. Do not rely on an instantaneous FIFO snapshot. */
    if (dev->rx_to_read != 0U) {
        outstanding = (dev->rx_to_read > dev->clock_remaining) ?
                      dev->rx_to_read - dev->clock_remaining : 0U;
        rx_space = (outstanding < HAL_SPI_FIFO_DEPTH) ?
                   HAL_SPI_FIFO_DEPTH - outstanding : 0U;
        if (level.tx_space > rx_space) {
            level.tx_space = (uint32_t)rx_space;
        }
    }

    for (index = 0U; (index < level.tx_space) && (dev->clock_remaining != 0U); index++) {
        ret = hal_spi_fifo_write(&dev->hal_handle, im_spi_tx_word_next(dev));
        if (ret != IM_OK) {
            return ret;
        }
        dev->clock_remaining--;
    }

    return IM_OK;
}

static uint32_t im_spi_irq_rx_threshold_value(const im_spi_t *dev)
{
    size_t threshold_frames;
    size_t frame_count;
    size_t chunk_frames = IM_SPI_IRQ_RX_CHUNK_FRAMES;
    uint32_t threshold;

    frame_count = dev->rx_to_read;
    if (frame_count == 0U) {
        return 0U;
    }

    threshold_frames = (frame_count < HAL_SPI_FIFO_DEPTH) ? frame_count : chunk_frames;
    threshold = (uint32_t)(threshold_frames / IM_SPI_THRESHOLD_UNIT_FRAMES);
    if (threshold > 15U) {
        threshold = 15U;
    }

    return threshold;
}

static error_code_t im_spi_irq_update(im_spi_t *dev)
{
    hal_spi_fifo_level_t level;
    size_t outstanding;
    uint32_t mask = IM_SPI_IRQ_MASK;
    uint32_t rx_threshold = im_spi_irq_rx_threshold_value(dev);
    uint32_t tx_threshold = dev->config.hal_config.tx_threshold;
    uint32_t tx_threshold_frames = (tx_threshold == 0U) ?
                                   1U : tx_threshold * IM_SPI_THRESHOLD_UNIT_FRAMES;
    bool rx_blocked = false;
    error_code_t ret;

    ret = hal_spi_fifo_level_get(&dev->hal_handle, &level);
    if (ret != IM_OK) {
        return ret;
    }

    if (dev->rx_to_read != 0U) {
        outstanding = (dev->rx_to_read > dev->clock_remaining) ?
                      dev->rx_to_read - dev->clock_remaining : 0U;
        rx_blocked = (outstanding >= HAL_SPI_FIFO_DEPTH);
    }

    if (dev->clock_remaining != 0U) {
        if (rx_blocked && (level.tx_count <= tx_threshold_frames)) {
            rx_threshold = 0U;
        } else {
            mask |= (uint32_t)HAL_SPI_IRQ_TX_THRESHOLD;
        }
    }

    ret = hal_spi_threshold_config(&dev->hal_handle, tx_threshold, rx_threshold);
    if (ret == IM_OK) {
        ret = hal_spi_irq_config(&dev->hal_handle, mask);
    }
    return ret;
}

static void im_spi_finish_operation(im_spi_t *dev, error_code_t status, bool wake_waiter)
{
    error_code_t chip_select_ret;

    (void)hal_spi_irq_config(&dev->hal_handle, 0U);
    (void)hal_spi_dma_request_config(&dev->hal_handle, 0U);
    (void)hal_spi_disable(&dev->hal_handle);
    (void)hal_spi_fifo_flush(&dev->hal_handle);
    (void)hal_spi_receive_count_config(&dev->hal_handle, 0U);
    chip_select_ret = im_spi_chip_select_set(dev, false);
    if ((status == IM_OK) && (chip_select_ret != IM_OK)) {
        status = chip_select_ret;
    }

    dev->last_status = status;
    if (status == IM_OK) {
        dev->state = IM_SPI_STATE_READY;
    } else if (status == IM_ERR_TIMEOUT) {
        dev->state = IM_SPI_STATE_TIMEOUT;
    } else {
        dev->state = IM_SPI_STATE_ERROR;
    }

    if (wake_waiter && (dev->config.transfer_mode != IM_SPI_TRANSFER_POLLING)) {
        os_thread_waiter_wakeup(&dev->waiter);
    }
    im_spi_emit_event(dev, status);
}

static void im_spi_finish(im_spi_t *dev, error_code_t status)
{
    im_spi_finish_operation(dev, status, true);
}

static error_code_t im_spi_begin(im_spi_t *dev, const im_spi_transfer_t *transfer)
{
    error_code_t ret;

    if ((dev == NULL) || (transfer == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }
    if (dev->state == IM_SPI_STATE_BUSY) {
        return IM_ERR_BUSY;
    }
    if (dev->state == IM_SPI_STATE_RESET) {
        return IM_ERR_NOT_READY;
    }

    ret = im_spi_prepare_transfer(dev, transfer);
    if (ret != IM_OK) {
        return ret;
    }

    if (dev->config.transfer_mode != IM_SPI_TRANSFER_POLLING) {
        os_thread_waiter_init(&dev->waiter);
    }
    if (dev->config.transfer_mode == IM_SPI_TRANSFER_DMA) {
        dev->dma_done_mask = 0U;
        dev->dma_required_mask = 0U;
    }
    dev->state = IM_SPI_STATE_BUSY;
    dev->hal_handle.error_code = HAL_SPI_ERROR_NONE;

    ret = hal_spi_disable(&dev->hal_handle);
    if (ret != IM_OK) {
        im_spi_finish(dev, ret);
        return ret;
    }

    ret = hal_spi_irq_config(&dev->hal_handle, 0U);
    if (ret != IM_OK) {
        im_spi_finish(dev, ret);
        return ret;
    }

    ret = hal_spi_dma_request_config(&dev->hal_handle, 0U);
    if (ret != IM_OK) {
        im_spi_finish(dev, ret);
        return ret;
    }

    ret = hal_spi_fifo_flush(&dev->hal_handle);
    if (ret != IM_OK) {
        im_spi_finish(dev, ret);
        return ret;
    }

    ret = hal_spi_receive_count_config(&dev->hal_handle, (uint32_t)transfer->frame_count);
    if (ret != IM_OK) {
        im_spi_finish(dev, ret);
    }

    return ret;
}

static error_code_t im_spi_assert_and_prefill(im_spi_t *dev)
{
    error_code_t ret;

    ret = im_spi_tx_fifo_fill(dev);
    if (ret != IM_OK) {
        im_spi_finish(dev, ret);
        return ret;
    }

    ret = im_spi_chip_select_set(dev, true);
    if (ret != IM_OK) {
        im_spi_finish(dev, ret);
        return ret;
    }

    return IM_OK;
}

static error_code_t im_spi_enable_transfer(im_spi_t *dev)
{
    error_code_t ret = hal_spi_enable(&dev->hal_handle);

    if (ret != IM_OK) {
        im_spi_finish(dev, ret);
    }

    return ret;
}

static error_code_t im_spi_start_polling(im_spi_t *dev,
                                         const im_spi_transfer_t *transfer,
                                         uint32_t timeout_ms)
{
    hal_spi_fifo_level_t level;
    bool transmit_only;
    uint32_t status;
    uint64_t start_us;
    const uint64_t timeout_us = (uint64_t)im_spi_effective_timeout(timeout_ms) * 1000ULL;
    error_code_t ret;

    ret = im_spi_begin(dev, transfer);
    if (ret != IM_OK) {
        return ret;
    }

    ret = im_spi_assert_and_prefill(dev);
    if (ret != IM_OK) {
        return ret;
    }

    ret = im_spi_enable_transfer(dev);
    if (ret != IM_OK) {
        return ret;
    }

    transmit_only = (dev->rx_to_read == 0U);
    start_us = sys_time_get_us();
    while (transmit_only || (dev->rx_to_read != 0U)) {
        if (im_spi_timeout_expired(start_us, timeout_us)) {
            im_spi_finish(dev, IM_ERR_TIMEOUT);
            return IM_ERR_TIMEOUT;
        }

        ret = im_spi_check_hw_error(dev);
        if (ret != IM_OK) {
            break;
        }

        ret = hal_spi_fifo_level_get(&dev->hal_handle, &level);
        if (ret != IM_OK) {
            break;
        }

        if (level.rx_count != 0U) {
            ret = im_spi_rx_fifo_read(dev, level.rx_count);
            if (ret != IM_OK) {
                break;
            }
        }

        ret = im_spi_tx_fifo_fill(dev);
        if (ret != IM_OK) {
            break;
        }

        if (transmit_only && (dev->clock_remaining == 0U)) {
            ret = hal_spi_fifo_level_get(&dev->hal_handle, &level);
            if (ret == IM_OK) {
                ret = hal_spi_status_get(&dev->hal_handle, &status);
            }
            if ((ret != IM_OK) ||
                ((level.tx_count == 0U) &&
                 ((status & (uint32_t)HAL_SPI_STATUS_BUSY) == 0U))) {
                break;
            }
        }
    }

    im_spi_finish(dev, ret);
    return ret;
}

static void im_spi_irq_service(hal_spi_handle_t *hal_handle, void *user_data)
{
    im_spi_t *dev = (im_spi_t *)user_data;
    hal_spi_fifo_level_t level;
    error_code_t ret;

    (void)hal_handle;
    if ((dev == NULL) || (dev->state != IM_SPI_STATE_BUSY)) {
        return;
    }

    ret = im_spi_check_hw_error(dev);
    if (ret != IM_OK) {
        im_spi_finish(dev, ret);
        return;
    }

    ret = hal_spi_fifo_level_get(&dev->hal_handle, &level);
    if ((ret == IM_OK) && (level.rx_count != 0U)) {
        ret = im_spi_rx_fifo_read(dev, level.rx_count);
    }
    if (ret == IM_OK) {
        ret = im_spi_tx_fifo_fill(dev);
    }
    if (ret == IM_OK) {
        ret = im_spi_irq_update(dev);
    }

    if (ret != IM_OK) {
        im_spi_finish(dev, ret);
        return;
    }
}

static void im_spi_irq_end(hal_spi_handle_t *hal_handle, void *user_data)
{
    im_spi_t *dev = (im_spi_t *)user_data;
    hal_spi_fifo_level_t level = {0U};
    error_code_t ret;

    (void)hal_handle;
    if ((dev == NULL) || (dev->state != IM_SPI_STATE_BUSY)) {
        return;
    }

    ret = im_spi_check_hw_error(dev);
    if (ret == IM_OK) {
        ret = hal_spi_fifo_level_get(&dev->hal_handle, &level);
    }
    if ((ret == IM_OK) && (level.rx_count != 0U)) {
        ret = im_spi_rx_fifo_read(dev, level.rx_count);
    }
    if (ret == IM_OK) {
        ret = im_spi_check_hw_error(dev);
    }
    if (ret == IM_OK) {
        ret = hal_spi_fifo_level_get(&dev->hal_handle, &level);
    }

    if ((ret == IM_OK) &&
        ((dev->tx_remaining != 0U) ||
         (dev->rx_remaining != 0U) ||
         (dev->clock_remaining != 0U) ||
         (dev->rx_to_read != 0U) ||
         (level.tx_count != 0U) ||
         (level.rx_count != 0U))) {
        ret = IM_ERR_NOT_READY;
    }

    im_spi_finish(dev, ret);
}

static void im_spi_irq_error(hal_spi_handle_t *hal_handle, void *user_data)
{
    im_spi_t *dev = (im_spi_t *)user_data;

    (void)hal_handle;
    if (dev == NULL) {
        return;
    }

    im_spi_finish(dev, IM_ERR_NOT_READY);
}

static error_code_t im_spi_start_irq(im_spi_t *dev, const im_spi_transfer_t *transfer)
{
    irq_flags_t irq_state;
    error_code_t ret;

    ret = im_spi_begin(dev, transfer);
    if (ret != IM_OK) {
        return ret;
    }

    ret = im_spi_assert_and_prefill(dev);
    if (ret != IM_OK) {
        return ret;
    }

    /* A level IRQ can become pending immediately, including before enable. */
    local_irq_save(irq_state);
    ret = im_spi_irq_update(dev);
    if (ret == IM_OK) {
        ret = hal_spi_enable(&dev->hal_handle);
    }
    if (ret != IM_OK) {
        (void)hal_spi_irq_config(&dev->hal_handle, 0U);
    }
    local_irq_restore(irq_state);
    if (ret != IM_OK) {
        im_spi_finish(dev, ret);
        return ret;
    }

    return IM_OK;
}

static im_dma_bus_width_t im_spi_dma_bus_width(uint32_t bytes_per_frame)
{
    if (bytes_per_frame <= 1U) {
        return IM_DMA_BUS_WIDTH_8BIT;
    }
    if (bytes_per_frame <= 2U) {
        return IM_DMA_BUS_WIDTH_16BIT;
    }

    return IM_DMA_BUS_WIDTH_32BIT;
}

static uint32_t im_spi_encode_rx_dma_threshold(uint32_t unit_frames)
{
    uint32_t threshold;

    if (unit_frames < IM_SPI_THRESHOLD_UNIT_FRAMES) {
        return 0U;
    }

    threshold = unit_frames / IM_SPI_THRESHOLD_UNIT_FRAMES;
    if (threshold > 15U) {
        return 15U;
    }

    return threshold;
}

static uint32_t im_spi_encode_tx_dma_threshold(uint32_t unit_frames)
{
    uint32_t threshold_frames;
    uint32_t threshold;

    if (unit_frames >= HAL_SPI_FIFO_DEPTH) {
        return 0U;
    }

    threshold_frames = HAL_SPI_FIFO_DEPTH - unit_frames;
    threshold = threshold_frames / IM_SPI_THRESHOLD_UNIT_FRAMES;
    if (threshold > 15U) {
        return 15U;
    }

    return threshold;
}

static bool im_spi_dma_buffer_is_aligned(const void *buf)
{
    if (buf == NULL) {
        return false;
    }

    return (((uintptr_t)buf % IM_SPI_DMA_BUFFER_ALIGN) == 0U);
}

static size_t im_spi_dma_prefill_frame_count(im_spi_t *dev, size_t frame_count)
{
    if (frame_count <= HAL_SPI_FIFO_DEPTH) {
        return frame_count;
    }
    if (dev->hal_handle.config.clock_hz <= IM_SPI_DMA_PREFILL_CLOCK_LIMIT_HZ) {
        return HAL_SPI_FIFO_DEPTH;
    }

    return 0U;
}

static void im_spi_dma_stop(im_spi_t *dev)
{
    if ((dev == NULL) || !dev->dma_opened) {
        return;
    }

    (void)im_dma_stop(&dev->tx_dma);
    (void)im_dma_stop(&dev->rx_dma);
}

static bool im_spi_dma_claim_finish(im_spi_t *dev, uint32_t done_mask, bool force)
{
    irq_flags_t irq_state;
    bool claimed = false;

    if (dev == NULL) {
        return false;
    }

    local_irq_save(irq_state);
    if ((dev->state == IM_SPI_STATE_BUSY) &&
        ((dev->dma_done_mask & IM_SPI_DMA_FINISHING) == 0U)) {
        dev->dma_done_mask |= done_mask;
        if (force || ((dev->dma_required_mask != 0U) &&
                      ((dev->dma_done_mask & dev->dma_required_mask) ==
                       dev->dma_required_mask))) {
            dev->dma_done_mask |= IM_SPI_DMA_FINISHING;
            claimed = true;
        }
    }
    local_irq_restore(irq_state);
    return claimed;
}

static void im_spi_dma_try_finish(im_spi_t *dev, uint32_t done_mask)
{
    error_code_t status;

    if (!im_spi_dma_claim_finish(dev, done_mask, false)) {
        return;
    }

    (void)hal_spi_dma_request_config(&dev->hal_handle, 0U);
    (void)im_dma_stop(&dev->tx_dma);
    (void)im_dma_stop(&dev->rx_dma);

    if (dev->config.manage_dma_cache &&
        (dev->dma_rx_buf != NULL) && (dev->dma_rx_bytes != 0U)) {
        sys_cache_data_invalidate_by_addr(dev->dma_rx_buf, dev->dma_rx_bytes);
    }

    status = im_spi_check_hw_error(dev);
    im_spi_finish(dev, status);
}

static void im_spi_dma_callback(im_dma_t *dma, error_code_t status, void *user_ctx)
{
    im_spi_t *dev = (im_spi_t *)user_ctx;
    im_dma_state_t dma_state;

    if ((dev == NULL) || (dev->state != IM_SPI_STATE_BUSY)) {
        return;
    }

    if (status != IM_OK) {
        if (im_spi_dma_claim_finish(dev, 0U, true)) {
            im_spi_dma_stop(dev);
            im_spi_finish(dev, status);
        }
        return;
    }

    status = im_dma_get_state(dma, &dma_state);
    if (status != IM_OK) {
        if (im_spi_dma_claim_finish(dev, 0U, true)) {
            im_spi_dma_stop(dev);
            im_spi_finish(dev, status);
        }
        return;
    }
    if (dma_state == IM_DMA_STATE_BUSY) {
        return;
    }
    if (dma_state != IM_DMA_STATE_READY) {
        if (im_spi_dma_claim_finish(dev, 0U, true)) {
            im_spi_dma_stop(dev);
            im_spi_finish(dev, IM_ERR_IO);
        }
        return;
    }

    if (dma == &dev->tx_dma) {
        im_spi_dma_try_finish(dev, IM_SPI_DMA_DONE_TX);
    } else if (dma == &dev->rx_dma) {
        im_spi_dma_try_finish(dev, IM_SPI_DMA_DONE_RX);
    }
}

static error_code_t im_spi_dma_release(im_dma_t *dma)
{
    im_dma_state_t state;
    error_code_t ret;

    ret = im_dma_get_state(dma, &state);
    if (ret != IM_OK) {
        return ret;
    }

    return (state == IM_DMA_STATE_RELEASED) ? IM_OK : im_dma_release(dma);
}

static error_code_t im_spi_dma_open(im_spi_t *dev)
{
    hal_dma_request_t rx_request;
    hal_dma_request_t tx_request;
    uint32_t bytes_per_frame;
    error_code_t cleanup_ret;
    error_code_t ret;

    if (dev->dma_opened) {
        return IM_OK;
    }

    bytes_per_frame = im_spi_bytes_per_frame(dev->hal_handle.config.bits_per_word);
    ret = hal_spi_dma_request_get(&dev->hal_handle,
                                  (uint32_t)HAL_SPI_DMA_REQUEST_TX,
                                  &tx_request);
    if (ret != IM_OK) {
        return ret;
    }

    ret = im_dma_request(&dev->tx_dma,
                         tx_request,
                         im_spi_dma_bus_width(bytes_per_frame),
                         bytes_per_frame,
                         im_spi_dma_callback,
                         dev);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_spi_dma_request_get(&dev->hal_handle,
                                  (uint32_t)HAL_SPI_DMA_REQUEST_RX,
                                  &rx_request);
    if (ret != IM_OK) {
        cleanup_ret = im_spi_dma_release(&dev->tx_dma);
        return (cleanup_ret != IM_OK) ? cleanup_ret : ret;
    }

    ret = im_dma_request(&dev->rx_dma,
                         rx_request,
                         im_spi_dma_bus_width(bytes_per_frame),
                         bytes_per_frame,
                         im_spi_dma_callback,
                         dev);
    if (ret != IM_OK) {
        cleanup_ret = im_spi_dma_release(&dev->tx_dma);
        return (cleanup_ret != IM_OK) ? cleanup_ret : ret;
    }

    dev->dma_opened = true;
    return IM_OK;
}

static error_code_t im_spi_dma_close(im_spi_t *dev)
{
    error_code_t ret;
    error_code_t first_ret = IM_OK;

    if (!dev->dma_opened) {
        return IM_OK;
    }

    ret = im_spi_dma_release(&dev->tx_dma);
    if (ret != IM_OK) {
        first_ret = ret;
    }
    ret = im_spi_dma_release(&dev->rx_dma);
    if ((ret != IM_OK) && (first_ret == IM_OK)) {
        first_ret = ret;
    }

    dev->dma_opened = (first_ret != IM_OK);
    return first_ret;
}

static error_code_t im_spi_validate_dma_transfer(im_spi_t *dev,
                                                 const im_spi_transfer_t *transfer,
                                                 size_t *len_bytes_out)
{
    uint32_t bytes_per_frame;
    size_t len_bytes;

    if ((dev == NULL) || (transfer == NULL) || (len_bytes_out == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }
    if (transfer->frame_count == 0U) {
        return IM_ERR_INVALID_PARAM;
    }

    if ((transfer->tx_buffer == NULL) || (transfer->rx_buffer == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }
    if ((transfer->tx_buffer != NULL) &&
        !im_spi_dma_buffer_is_aligned(transfer->tx_buffer)) {
        return IM_ERR_INVALID_PARAM;
    }
    if ((transfer->rx_buffer != NULL) &&
        !im_spi_dma_buffer_is_aligned(transfer->rx_buffer)) {
        return IM_ERR_INVALID_PARAM;
    }

    bytes_per_frame = im_spi_bytes_per_frame(dev->hal_handle.config.bits_per_word);
    if (transfer->frame_count > ((size_t)UINT32_MAX / bytes_per_frame)) {
        return IM_ERR_INVALID_PARAM;
    }

    len_bytes = transfer->frame_count * bytes_per_frame;
    if (len_bytes == 0U) {
        return IM_ERR_INVALID_PARAM;
    }

    *len_bytes_out = len_bytes;
    return IM_OK;
}

static error_code_t im_spi_dma_transfer_start(im_spi_t *dev,
                                              const im_spi_transfer_t *transfer,
                                              size_t len_bytes)
{
    uintptr_t tx_data_addr;
    uintptr_t rx_data_addr;
    uint32_t bytes_per_frame;
    uint32_t request_frames;
    uint32_t dma_request_mask;
    size_t prefill_frames;
    size_t tx_dma_frames;
    size_t tx_dma_bytes;
    const uint8_t *tx_buf;
    uint8_t *rx_buf;
    const uint8_t *tx_dma_buf;
    size_t index;
    error_code_t ret;

    tx_buf = (const uint8_t *)transfer->tx_buffer;
    rx_buf = (uint8_t *)transfer->rx_buffer;
    bytes_per_frame = im_spi_bytes_per_frame(dev->hal_handle.config.bits_per_word);

    ret = hal_spi_tx_dma_address_get(&dev->hal_handle, &tx_data_addr);
    if (ret != IM_OK) {
        goto fail;
    }
    ret = hal_spi_rx_dma_address_get(&dev->hal_handle, &rx_data_addr);
    if (ret != IM_OK) {
        goto fail;
    }

    request_frames = 1U;
    prefill_frames = im_spi_dma_prefill_frame_count(dev, transfer->frame_count);
    tx_dma_frames = transfer->frame_count - prefill_frames;
    tx_dma_bytes = tx_dma_frames * bytes_per_frame;
    tx_dma_buf = tx_buf + (prefill_frames * bytes_per_frame);
    dma_request_mask = (uint32_t)HAL_SPI_DMA_REQUEST_RX;
    if (tx_dma_frames != 0U) {
        dma_request_mask |= (uint32_t)HAL_SPI_DMA_REQUEST_TX;
    }

    dev->dma_rx_buf = rx_buf;
    dev->dma_rx_bytes = len_bytes;
    dev->dma_required_mask = IM_SPI_DMA_DONE_RX;

    if (dev->config.manage_dma_cache) {
        sys_cache_data_clean_by_addr(tx_buf, len_bytes);
        sys_cache_data_clean_invalidate_by_addr(rx_buf, len_bytes);
    }

    ret = hal_spi_threshold_config(&dev->hal_handle,
                                   im_spi_encode_tx_dma_threshold(request_frames),
                                   im_spi_encode_rx_dma_threshold(request_frames));
    if (ret != IM_OK) {
        goto fail;
    }

    ret = im_spi_chip_select_set(dev, true);
    if (ret != IM_OK) {
        goto fail;
    }

    for (index = 0U; index < prefill_frames; index++) {
        ret = hal_spi_fifo_write(&dev->hal_handle,
                                 im_spi_word_read(tx_buf, index, bytes_per_frame));
        if (ret != IM_OK) {
            goto fail;
        }
    }

    ret = im_dma_start(&dev->rx_dma, (const void *)rx_data_addr, rx_buf, (uint32_t)len_bytes);
    if (ret != IM_OK) {
        goto fail;
    }

    if (tx_dma_frames != 0U) {
        ret = im_dma_start(&dev->tx_dma, tx_dma_buf, (void *)tx_data_addr, (uint32_t)tx_dma_bytes);
        if (ret != IM_OK) {
            goto fail;
        }
    }

    ret = hal_spi_dma_request_config(&dev->hal_handle, dma_request_mask);
    if (ret != IM_OK) {
        goto fail;
    }

    ret = hal_spi_enable(&dev->hal_handle);
    if (ret != IM_OK) {
        goto fail;
    }

    return IM_OK;

fail:
    if (im_spi_dma_claim_finish(dev, 0U, true)) {
        (void)hal_spi_dma_request_config(&dev->hal_handle, 0U);
        im_spi_dma_stop(dev);
        im_spi_finish(dev, ret);
    }
    return ret;
}

static error_code_t im_spi_start_dma(im_spi_t *dev, const im_spi_transfer_t *transfer)
{
    size_t len_bytes;
    error_code_t ret;

    ret = im_spi_validate_dma_transfer(dev, transfer, &len_bytes);
    if (ret != IM_OK) {
        return ret;
    }

    ret = im_spi_dma_open(dev);
    if (ret != IM_OK) {
        return ret;
    }

    ret = im_spi_begin(dev, transfer);
    if (ret != IM_OK) {
        return ret;
    }

    ret = im_spi_dma_transfer_start(dev, transfer, len_bytes);
    if (ret != IM_OK) {
        return ret;
    }

    return IM_OK;
}

static void im_spi_abort_active(im_spi_t *dev)
{
    if ((dev->config.transfer_mode == IM_SPI_TRANSFER_DMA) && dev->dma_opened) {
        (void)hal_spi_dma_request_config(&dev->hal_handle, 0U);
        im_spi_dma_stop(dev);
    }
}

void im_spi_config_struct_init(im_spi_config_t *config)
{
    if (config == NULL) {
        return;
    }

    (void)memset(config, 0, sizeof(*config));
    hal_spi_config_struct_init(&config->hal_config);
    config->hal_config.tx_threshold = IM_SPI_DEFAULT_TX_THRESHOLD;
    config->hal_config.rx_threshold = IM_SPI_DEFAULT_RX_THRESHOLD;
    config->transfer_mode = IM_SPI_TRANSFER_POLLING;
    config->timeout_ms = IM_SPI_DEFAULT_TIMEOUT_MS;
    config->irq_name = IM_SPI_DEFAULT_IRQ_NAME;
    im_spi_cs_disable(config);
    config->dummy_data = IM_SPI_DUMMY_DATA;
    config->manage_dma_cache = true;
}

error_code_t im_spi_hardware_cs_config(
    im_spi_config_t *config,
    uint32_t hardware_index,
    im_spi_cs_active_level_t active_level,
    im_spi_cs_prepare_t prepare,
    void *context)
{
    if ((config == NULL) ||
        (hardware_index > HAL_SPI_HARDWARE_CHIP_SELECT_MAX) ||
        !im_spi_cs_active_level_is_valid(active_level)) {
        return IM_ERR_INVALID_PARAM;
    }

    (void)im_spi_chip_select_hardware_config(&config->chip_select,
                                             hardware_index, active_level,
                                             prepare, context);
    im_spi_chip_select_hal_config_apply(config);
    return IM_OK;
}

error_code_t im_spi_software_cs_config(
    im_spi_config_t *config,
    im_spi_cs_active_level_t active_level,
    im_spi_cs_prepare_t prepare,
    im_spi_cs_control_t control,
    void *context)
{
    if ((config == NULL) || (control == NULL) ||
        !im_spi_cs_active_level_is_valid(active_level)) {
        return IM_ERR_INVALID_PARAM;
    }

    (void)im_spi_chip_select_software_config(&config->chip_select,
                                             active_level, prepare, control,
                                             context);
    im_spi_chip_select_hal_config_apply(config);
    return IM_OK;
}

void im_spi_cs_disable(im_spi_config_t *config)
{
    if (config == NULL) {
        return;
    }

    im_spi_chip_select_disable(&config->chip_select);
    im_spi_chip_select_hal_config_apply(config);
}

error_code_t im_spi_init(im_spi_t *dev, const im_spi_config_t *config)
{
    error_code_t ret;

    if ((dev == NULL) || (config == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }

    (void)memset(dev, 0, sizeof(*dev));
    dev->config = *config;
    im_spi_chip_select_hal_config_apply(&dev->config);
    ret = im_spi_chip_select_validate(&dev->config);
    if (ret != IM_OK) {
        return ret;
    }

    dev->state = IM_SPI_STATE_RESET;
    dev->last_status = IM_ERR_NOT_READY;
    ret = hal_spi_init(&dev->hal_handle, &dev->config.hal_config);
    if (ret != IM_OK) {
        dev->last_status = ret;
        return ret;
    }

    if (dev->config.transfer_mode == IM_SPI_TRANSFER_IRQ) {
        ret = hal_spi_user_data_set(&dev->hal_handle, dev);
        if (ret != IM_OK) {
            (void)hal_spi_deinit(&dev->hal_handle);
            dev->last_status = ret;
            return ret;
        }

        ret = hal_spi_callback_register(&dev->hal_handle,
                                        HAL_SPI_CALLBACK_RX_READY,
                                        im_spi_irq_service);
        if (ret == IM_OK) {
            ret = hal_spi_callback_register(&dev->hal_handle,
                                            HAL_SPI_CALLBACK_TX_READY,
                                            im_spi_irq_service);
        }
        if (ret == IM_OK) {
            ret = hal_spi_callback_register(&dev->hal_handle,
                                            HAL_SPI_CALLBACK_END,
                                            im_spi_irq_end);
        }
        if (ret == IM_OK) {
            ret = hal_spi_callback_register(&dev->hal_handle,
                                            HAL_SPI_CALLBACK_ERROR,
                                            im_spi_irq_error);
        }
        if (ret != IM_OK) {
            (void)hal_spi_deinit(&dev->hal_handle);
            dev->last_status = ret;
            return ret;
        }
    }

    ret = im_spi_irq_open(dev);
    if (ret != IM_OK) {
        (void)hal_spi_deinit(&dev->hal_handle);
        dev->last_status = ret;
        return ret;
    }

    ret = im_spi_chip_select_prepare(dev);
    if (ret == IM_OK) {
        ret = im_spi_chip_select_set(dev, false);
    }
    if (ret != IM_OK) {
        im_spi_irq_close(dev);
        (void)hal_spi_deinit(&dev->hal_handle);
        dev->last_status = ret;
        return ret;
    }

    dev->state = IM_SPI_STATE_READY;
    dev->last_status = IM_OK;
    return IM_OK;
}

error_code_t im_spi_set_clock(im_spi_t *dev, uint32_t clock_hz)
{
    error_code_t ret;

    if (dev == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    if (dev->hal_handle.is_initialized == false) {
        return IM_ERR_NOT_READY;
    }
    if (dev->state == IM_SPI_STATE_BUSY) {
        return IM_ERR_BUSY;
    }

    ret = hal_spi_set_clock(&dev->hal_handle, clock_hz);
    if (ret == IM_OK) {
        dev->config.hal_config.clock_hz = clock_hz;
    }
    dev->last_status = ret;
    return ret;
}

error_code_t im_spi_start(im_spi_t *dev, const im_spi_transfer_t *transfer)
{
    if (dev == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    if (dev->config.transfer_mode == IM_SPI_TRANSFER_DMA) {
        return im_spi_start_dma(dev, transfer);
    }
    if (dev->config.transfer_mode == IM_SPI_TRANSFER_IRQ) {
        return im_spi_start_irq(dev, transfer);
    }

    return im_spi_start_polling(dev, transfer, dev->config.timeout_ms);
}

error_code_t im_spi_wait(im_spi_t *dev, uint32_t timeout_ms)
{
    uint64_t end_us;
    int wait_ret;

    if (dev == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    if (dev->state != IM_SPI_STATE_BUSY) {
        return dev->last_status;
    }

    timeout_ms = im_spi_effective_timeout(timeout_ms);
    end_us = sys_time_get_us() + (uint64_t)timeout_ms * 1000ULL;
    do {
        wait_ret = os_thread_waiter_wait_until(&dev->waiter, end_us);
    } while ((wait_ret != 0) && (sys_time_get_us() < end_us));

    if (wait_ret != 0) {
        if ((dev->config.transfer_mode == IM_SPI_TRANSFER_DMA) ?
            im_spi_dma_claim_finish(dev, 0U, true) :
            (dev->state == IM_SPI_STATE_BUSY)) {
            im_spi_abort_active(dev);
            im_spi_finish(dev, IM_ERR_TIMEOUT);
            return IM_ERR_TIMEOUT;
        }
    }

    return dev->last_status;
}

error_code_t im_spi_transfer(im_spi_t *dev, const im_spi_transfer_t *transfer, uint32_t timeout_ms)
{
    error_code_t ret;

    if (dev == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    timeout_ms = im_spi_effective_timeout(timeout_ms);

    if (dev->config.transfer_mode == IM_SPI_TRANSFER_POLLING) {
        return im_spi_start_polling(dev, transfer, timeout_ms);
    }

    ret = im_spi_start(dev, transfer);
    if (ret != IM_OK) {
        return ret;
    }

    return im_spi_wait(dev, timeout_ms);
}

error_code_t im_spi_deinit(im_spi_t *dev)
{
    error_code_t ret;
    error_code_t first_ret = IM_OK;

    if (dev == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    if ((dev->config.transfer_mode == IM_SPI_TRANSFER_DMA) ?
        im_spi_dma_claim_finish(dev, 0U, true) :
        (dev->state == IM_SPI_STATE_BUSY)) {
        im_spi_abort_active(dev);
        (void)hal_spi_irq_config(&dev->hal_handle, 0U);
        (void)hal_spi_dma_request_config(&dev->hal_handle, 0U);
    }

    ret = im_spi_chip_select_set(dev, false);
    if (ret != IM_OK) {
        first_ret = ret;
    }

    im_spi_irq_close(dev);

    ret = im_spi_dma_close(dev);
    if ((ret != IM_OK) && (first_ret == IM_OK)) {
        first_ret = ret;
    }

    ret = hal_spi_deinit(&dev->hal_handle);
    if ((ret != IM_OK) && (first_ret == IM_OK)) {
        first_ret = ret;
    }

    dev->state = IM_SPI_STATE_RESET;
    dev->last_status = first_ret;
    return first_ret;
}

static error_code_t im_spi_bus_hardware_configure(
    void *context,
    const im_spi_device_config_t *config)
{
    im_spi_t *dev = (im_spi_t *)context;

    if ((dev == NULL) || (config == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }

    dev->config.hal_config.clock_hz = config->clock_hz;
    dev->config.hal_config.bits_per_word = config->bits_per_word;
    dev->config.hal_config.clock_polarity =
        (config->clock_polarity == IM_SPI_CLOCK_POLARITY_HIGH) ?
        HAL_SPI_CLOCK_POLARITY_HIGH : HAL_SPI_CLOCK_POLARITY_LOW;
    dev->config.hal_config.clock_phase =
        (config->clock_phase == IM_SPI_CLOCK_PHASE_SECOND_EDGE) ?
        HAL_SPI_CLOCK_PHASE_SECOND_EDGE : HAL_SPI_CLOCK_PHASE_FIRST_EDGE;
    dev->config.hal_config.tx_endian =
        (config->tx_bit_order == IM_SPI_BIT_ORDER_LSB_FIRST) ?
        HAL_SPI_ENDIAN_LSB_FIRST : HAL_SPI_ENDIAN_MSB_FIRST;
    dev->config.hal_config.rx_endian =
        (config->rx_bit_order == IM_SPI_BIT_ORDER_LSB_FIRST) ?
        HAL_SPI_ENDIAN_LSB_FIRST : HAL_SPI_ENDIAN_MSB_FIRST;
    dev->config.chip_select = config->chip_select;
    dev->config.dummy_data = config->dummy_data;
    im_spi_chip_select_hal_config_apply(&dev->config);
    return im_spi_chip_select_validate(&dev->config);
}

static error_code_t im_spi_bus_hardware_init(void *context)
{
    im_spi_t *dev = (im_spi_t *)context;
    im_spi_config_t config;

    if (dev == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    config = dev->config;
    return im_spi_init(dev, &config);
}

static error_code_t im_spi_bus_hardware_deinit(void *context)
{
    return im_spi_deinit((im_spi_t *)context);
}

static error_code_t im_spi_bus_hardware_transfer(void *context,
                                                 const im_spi_transfer_t *transfer,
                                                 uint32_t timeout_ms)
{
    return im_spi_transfer((im_spi_t *)context, transfer, timeout_ms);
}

static const im_spi_bus_ops_t s_im_spi_bus_hardware_ops = {
    .configure = im_spi_bus_hardware_configure,
    .init = im_spi_bus_hardware_init,
    .deinit = im_spi_bus_hardware_deinit,
    .transfer = im_spi_bus_hardware_transfer,
};

error_code_t im_spi_bus_bind_hardware(im_spi_bus_t *bus,
                                      im_spi_t *dev,
                                      const im_spi_config_t *config)
{
    im_spi_config_t staged_config;

    if ((bus == NULL) || (dev == NULL) || (config == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }
    staged_config = *config;
    (void)memset(dev, 0, sizeof(*dev));
    dev->config = staged_config;
    dev->state = IM_SPI_STATE_RESET;
    dev->last_status = IM_ERR_NOT_READY;

    return im_spi_bus_bind(bus, &s_im_spi_bus_hardware_ops, dev);
}

im_spi_state_t im_spi_get_state(const im_spi_t *dev)
{
    if (dev == NULL) {
        return IM_SPI_STATE_RESET;
    }

    return dev->state;
}

error_code_t im_spi_get_last_status(const im_spi_t *dev)
{
    if (dev == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    return dev->last_status;
}

error_code_t im_spi_get_clock_info(const im_spi_t *dev, im_spi_clock_info_t *clock_info_out)
{
    if ((dev == NULL) || (clock_info_out == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }
    if (dev->hal_handle.is_initialized == false) {
        return IM_ERR_NOT_READY;
    }

    clock_info_out->module_clock_parent = dev->hal_handle.config.module_clock_parent;
    clock_info_out->module_clock_hz = dev->hal_handle.module_clock_hz;
    clock_info_out->sclk_hz = dev->hal_handle.actual_clock_hz;
    return IM_OK;
}
