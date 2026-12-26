#include "im_spi_slv.h"

#include <stdint.h>
#include <string.h>

#include "im_cache.h"
#include "im_irq.h"
#include "im_time.h"
#include "irqflags.h"

#define IM_SPI_SLV_IRQ_CHUNK_FRAMES            32U
#define IM_SPI_SLV_IRQ_SERVICE_BUDGET          8U
#define IM_SPI_SLV_DEFAULT_RX_THRESHOLD        (IM_SPI_SLV_IRQ_CHUNK_FRAMES - 1U)
#define IM_SPI_SLV_DEFAULT_TX_THRESHOLD        (IM_SPI_SLV_IRQ_CHUNK_FRAMES - 1U)
/* Hardware threshold encoding 0 also asserts on an empty FIFO; use the minimum usable value. */
#define IM_SPI_SLV_DMA_REQUEST_THRESHOLD       1U
#define IM_SPI_SLV_DMA_DONE_TX                 (1U << 0U)
#define IM_SPI_SLV_DMA_DONE_RX                 (1U << 1U)
#define IM_SPI_SLV_DEFAULT_IRQ_NAME            "im_spi_slv"
#define IM_SPI_SLV_ERROR_IRQ_MASK              ((uint32_t)HAL_SPI_SLV_IRQ_READ_EMPTY_ERR | \
                                                (uint32_t)HAL_SPI_SLV_IRQ_WRITE_FULL_ERR)
#define IM_SPI_SLV_RX_IRQ_MASK                 ((uint32_t)HAL_SPI_SLV_IRQ_READ_FLAG | \
                                                IM_SPI_SLV_ERROR_IRQ_MASK)
#define IM_SPI_SLV_TX_ERROR_STATUS_MASK        ((uint32_t)HAL_SPI_SLV_STATUS_TX_READ_EMPTY_ERR | \
                                                (uint32_t)HAL_SPI_SLV_STATUS_TX_WRITE_FULL_ERR)
#define IM_SPI_SLV_RX_ERROR_STATUS_MASK        ((uint32_t)HAL_SPI_SLV_STATUS_RX_READ_EMPTY_ERR | \
                                                (uint32_t)HAL_SPI_SLV_STATUS_RX_WRITE_FULL_ERR)

static void im_spi_slv_irq_entry(uint32_t irq_id, void *user_ctx);

static error_code_t im_spi_slv_irq_close(im_spi_slv_t *dev)
{
    error_code_t ret;

    if (dev == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    if (dev->irq_enabled) {
        ret = sys_irq_disable(dev->config.irq_id);
        if (ret != IM_OK) {
            return ret;
        }
        dev->irq_enabled = false;
    }
    if (dev->irq_registered) {
        ret = sys_irq_release(dev->config.irq_id);
        if (ret != IM_OK) {
            return ret;
        }
        dev->irq_registered = false;
    }

    return IM_OK;
}

static error_code_t im_spi_slv_irq_open(im_spi_slv_t *dev)
{
    const char *irq_name;
    error_code_t close_ret;
    error_code_t ret;

    if (dev == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    if (dev->config.transfer_mode != IM_SPI_SLV_TRANSFER_IRQ) {
        return IM_OK;
    }

    if ((dev->config.irq_id <= (uint32_t)IRQ_PLIC_START) ||
        (dev->config.irq_id >= (uint32_t)IRQ_NUMS)) {
        return IM_ERR_INVALID_PARAM;
    }

    irq_name = (dev->config.irq_name != NULL) ?
               dev->config.irq_name : IM_SPI_SLV_DEFAULT_IRQ_NAME;
    ret = sys_irq_request(dev->config.irq_id,
                         im_spi_slv_irq_entry,
                         irq_name,
                         dev);
    if (ret != IM_OK) {
        return ret;
    }
    dev->irq_registered = true;

    ret = sys_irq_enable(dev->config.irq_id);
    if (ret != IM_OK) {
        close_ret = im_spi_slv_irq_close(dev);
        return (close_ret != IM_OK) ? close_ret : ret;
    }
    dev->irq_enabled = true;
    return IM_OK;
}

static uint32_t im_spi_slv_effective_timeout(const im_spi_slv_t *dev, uint32_t timeout_ms)
{
    if (timeout_ms != 0U) {
        return timeout_ms;
    }
    if ((dev != NULL) && (dev->config.timeout_ms != 0U)) {
        return dev->config.timeout_ms;
    }

    return IM_SPI_SLV_DEFAULT_TIMEOUT_MS;
}

static uint32_t im_spi_slv_bytes_per_frame(uint32_t bits_per_word)
{
    if (bits_per_word <= 8U) {
        return 1U;
    }
    if (bits_per_word <= 16U) {
        return 2U;
    }

    return 4U;
}

static uint32_t im_spi_slv_pack_word_from_bytes(const uint8_t *buf, uint32_t bytes_per_frame)
{
    uint32_t byte_index;
    uint32_t value = 0U;

    for (byte_index = 0U; byte_index < bytes_per_frame; byte_index++) {
        value |= (uint32_t)buf[byte_index] << (byte_index * 8U);
    }

    return value;
}

static void im_spi_slv_unpack_word_to_bytes(uint8_t *buf,
                                            uint32_t bytes_per_frame,
                                            uint32_t value)
{
    uint32_t byte_index;

    for (byte_index = 0U; byte_index < bytes_per_frame; byte_index++) {
        buf[byte_index] = (uint8_t)((value >> (byte_index * 8U)) & 0xFFU);
    }
}

static bool im_spi_slv_is_tx_only(const im_spi_slv_t *dev)
{
    return dev->direction == (uint32_t)HAL_SPI_SLV_DIRECTION_TX;
}

static void im_spi_slv_emit_event(im_spi_slv_t *dev, error_code_t status)
{
    im_spi_slv_event_t event;

    if (dev->config.callback == NULL) {
        return;
    }

    if (status == IM_OK) {
        event = im_spi_slv_is_tx_only(dev) ?
                IM_SPI_SLV_EVENT_TX_QUEUED : IM_SPI_SLV_EVENT_TRANSFER_DONE;
    } else if (status == IM_ERR_TIMEOUT) {
        event = IM_SPI_SLV_EVENT_TRANSFER_TIMEOUT;
    } else {
        event = IM_SPI_SLV_EVENT_TRANSFER_ERROR;
    }

    dev->config.callback(dev, event, dev->config.user_data);
}

static error_code_t im_spi_slv_prepare_transfer(im_spi_slv_t *dev,
                                                const im_spi_slv_transfer_t *transfer)
{
    uint32_t direction = (uint32_t)HAL_SPI_SLV_DIRECTION_NONE;

    if ((dev == NULL) || (transfer == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }
    if ((transfer->frame_count == 0U) ||
        (transfer->frame_count > (size_t)UINT32_MAX) ||
        ((transfer->tx_buffer == NULL) && (transfer->rx_buffer == NULL))) {
        return IM_ERR_INVALID_PARAM;
    }

    if (transfer->tx_buffer != NULL) {
        direction |= (uint32_t)HAL_SPI_SLV_DIRECTION_TX;
    }
    if (transfer->rx_buffer != NULL) {
        direction |= (uint32_t)HAL_SPI_SLV_DIRECTION_RX;
    }

    dev->tx_buf = (const uint8_t *)transfer->tx_buffer;
    dev->rx_buf = (uint8_t *)transfer->rx_buffer;
    dev->tx_remaining = (transfer->tx_buffer != NULL) ? transfer->frame_count : 0U;
    dev->rx_remaining = (transfer->rx_buffer != NULL) ? transfer->frame_count : 0U;
    dev->tx_queued = 0U;
    dev->rx_completed = 0U;
    dev->frame_count = transfer->frame_count;
    dev->tx_bytes_per_frame = im_spi_slv_bytes_per_frame(dev->hal_handle.init.tx_bitwidth);
    dev->rx_bytes_per_frame = im_spi_slv_bytes_per_frame(dev->hal_handle.init.rx_bitwidth);
    dev->direction = direction;
    dev->last_status = IM_ERR_NOT_READY;
    return IM_OK;
}

static error_code_t im_spi_slv_check_hw_error(im_spi_slv_t *dev)
{
    uint32_t status;
    uint32_t fatal_status;
    error_code_t ret;

    ret = hal_spi_slv_status_get(&dev->hal_handle, &status);
    if (ret != IM_OK) {
        return ret;
    }

    /*
     * The FIFO error flags are latched while the data path is enabled. Once
     * every requested frame has been queued (TX) or received (RX), a flag
     * seen afterwards describes the idle tail after the last frame and must
     * not fail an otherwise complete transfer; the caller verifies the data.
     */
    fatal_status = 0U;
    if (dev->tx_remaining != 0U) {
        fatal_status |= status & IM_SPI_SLV_TX_ERROR_STATUS_MASK;
    }
    if (dev->rx_remaining != 0U) {
        fatal_status |= status & IM_SPI_SLV_RX_ERROR_STATUS_MASK;
    }
    if (fatal_status == 0U) {
        return IM_OK;
    }

    return IM_ERR_IO;
}

static error_code_t im_spi_slv_copy_rx_fifo_to_buffer(im_spi_slv_t *dev, uint32_t available_frames)
{
    uint32_t value;
    error_code_t ret;

    while ((available_frames != 0U) && (dev->rx_remaining != 0U)) {
        ret = hal_spi_slv_fifo_read(&dev->hal_handle, &value);
        if (ret != IM_OK) {
            return ret;
        }

        im_spi_slv_unpack_word_to_bytes(dev->rx_buf, dev->rx_bytes_per_frame, value);
        dev->rx_buf += dev->rx_bytes_per_frame;
        dev->rx_remaining--;
        dev->rx_completed++;
        available_frames--;
    }

    return IM_OK;
}

static error_code_t im_spi_slv_tx_fifo_fill(im_spi_slv_t *dev, uint32_t available_frames)
{
    error_code_t ret;

    while ((available_frames != 0U) && (dev->tx_remaining != 0U)) {
        ret = hal_spi_slv_fifo_write(
            &dev->hal_handle,
            im_spi_slv_pack_word_from_bytes(dev->tx_buf, dev->tx_bytes_per_frame));
        if (ret != IM_OK) {
            return ret;
        }

        dev->tx_buf += dev->tx_bytes_per_frame;
        dev->tx_remaining--;
        dev->tx_queued++;
        available_frames--;
    }

    return IM_OK;
}

static error_code_t im_spi_slv_tx_prefill(im_spi_slv_t *dev)
{
    hal_spi_slv_fifo_level_t level;
    uint32_t available_frames;
    error_code_t ret;

    if ((dev->direction & (uint32_t)HAL_SPI_SLV_DIRECTION_TX) == 0U) {
        return IM_OK;
    }

    ret = hal_spi_slv_fifo_level_get(&dev->hal_handle, &level);
    if (ret != IM_OK) {
        return ret;
    }

    available_frames = level.tx_available_count;
    if (available_frames > HAL_SPI_SLV_FIFO_DEPTH) {
        available_frames = HAL_SPI_SLV_FIFO_DEPTH;
    }

    ret = im_spi_slv_tx_fifo_fill(dev, available_frames);
    if (ret != IM_OK) {
        return ret;
    }

    return IM_OK;
}

static uint8_t im_spi_slv_rx_irq_threshold(size_t remaining_frames)
{
    size_t request_frames;

    if (remaining_frames == 0U) {
        return 0U;
    }

    request_frames = (remaining_frames < IM_SPI_SLV_IRQ_CHUNK_FRAMES) ?
                     remaining_frames : IM_SPI_SLV_IRQ_CHUNK_FRAMES;
    /* RX_RDFLAG asserts when the FIFO count is greater than this raw value. */
    return (uint8_t)(request_frames - 1U);
}

static uint8_t im_spi_slv_tx_irq_threshold(size_t remaining_frames)
{
    size_t request_frames;

    if (remaining_frames == 0U) {
        return 0U;
    }

    request_frames = (remaining_frames < IM_SPI_SLV_IRQ_CHUNK_FRAMES) ?
                     remaining_frames : IM_SPI_SLV_IRQ_CHUNK_FRAMES;
    /* TX_WRFLAG asserts when FIFO space is greater than this raw value. */
    return (uint8_t)(request_frames - 1U);
}

static error_code_t im_spi_slv_irq_transfer_config(im_spi_slv_t *dev, uint8_t aggregate_irq_enable)
{
    uint32_t rx_irq_mask = 0U;
    uint32_t tx_irq_mask = 0U;
    error_code_t ret;

    if ((dev->direction & (uint32_t)HAL_SPI_SLV_DIRECTION_RX) != 0U) {
        rx_irq_mask = IM_SPI_SLV_ERROR_IRQ_MASK;
        if (dev->rx_remaining != 0U) {
            rx_irq_mask |= (uint32_t)HAL_SPI_SLV_IRQ_READ_FLAG;
        }
    }
    if ((dev->direction & (uint32_t)HAL_SPI_SLV_DIRECTION_TX) != 0U) {
        tx_irq_mask = IM_SPI_SLV_ERROR_IRQ_MASK;
        if (dev->tx_remaining != 0U) {
            tx_irq_mask |= (uint32_t)HAL_SPI_SLV_IRQ_WRITE_FLAG;
        }
    }

    ret = hal_spi_slv_threshold_config(&dev->hal_handle,
                                       im_spi_slv_rx_irq_threshold(dev->rx_remaining),
                                       dev->config.hal_config.rx_write_threshold,
                                       dev->config.hal_config.tx_read_threshold,
                                       im_spi_slv_tx_irq_threshold(dev->tx_remaining));
    if (ret != IM_OK) {
        return ret;
    }

    return hal_spi_slv_irq_config(&dev->hal_handle,
                                  rx_irq_mask,
                                  tx_irq_mask,
                                  aggregate_irq_enable);
}

static bool im_spi_slv_transfer_is_complete(const im_spi_slv_t *dev)
{
    if ((dev->direction & (uint32_t)HAL_SPI_SLV_DIRECTION_RX) != 0U) {
        return (dev->rx_remaining == 0U) && (dev->tx_remaining == 0U);
    }

    return dev->tx_remaining == 0U;
}

static void im_spi_slv_finish(im_spi_slv_t *dev, error_code_t status)
{
    (void)hal_spi_slv_irq_config(&dev->hal_handle, 0U, 0U, 0U);

    if ((status != IM_OK) || !im_spi_slv_is_tx_only(dev)) {
        (void)hal_spi_slv_disable(&dev->hal_handle, dev->direction);
    }

    dev->last_status = status;
    if (status == IM_OK) {
        dev->state = IM_SPI_SLV_STATE_READY;
    } else if (status == IM_ERR_TIMEOUT) {
        dev->state = IM_SPI_SLV_STATE_TIMEOUT;
    } else {
        dev->state = IM_SPI_SLV_STATE_ERROR;
    }

    if (dev->config.transfer_mode != IM_SPI_SLV_TRANSFER_POLLING) {
        os_thread_waiter_wakeup(&dev->waiter);
    }
    im_spi_slv_emit_event(dev, status);
}

static error_code_t im_spi_slv_begin(im_spi_slv_t *dev,
                                     const im_spi_slv_transfer_t *transfer)
{
    uint32_t rx_count;
    uint32_t tx_count;
    error_code_t ret;

    if ((dev == NULL) || (transfer == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }
    if ((dev->state == IM_SPI_SLV_STATE_BUSY) ||
        (dev->state == IM_SPI_SLV_STATE_LISTENING)) {
        return IM_ERR_BUSY;
    }
    if (dev->state == IM_SPI_SLV_STATE_RESET) {
        return IM_ERR_NOT_READY;
    }

    ret = im_spi_slv_prepare_transfer(dev, transfer);
    if (ret != IM_OK) {
        return ret;
    }

    if (dev->config.transfer_mode != IM_SPI_SLV_TRANSFER_POLLING) {
        os_thread_waiter_init(&dev->waiter);
    }
    dev->state = IM_SPI_SLV_STATE_BUSY;

    ret = hal_spi_slv_reset(&dev->hal_handle);
    if (ret != IM_OK) {
        im_spi_slv_finish(dev, ret);
        return ret;
    }

    rx_count = ((dev->direction & (uint32_t)HAL_SPI_SLV_DIRECTION_RX) != 0U) ?
               (uint32_t)transfer->frame_count : 0U;
    tx_count = ((dev->direction & (uint32_t)HAL_SPI_SLV_DIRECTION_TX) != 0U) ?
               (uint32_t)transfer->frame_count : 0U;
    ret = hal_spi_slv_transfer_count_set(&dev->hal_handle, rx_count, tx_count);
    if (ret != IM_OK) {
        im_spi_slv_finish(dev, ret);
        return ret;
    }

    return IM_OK;
}

static error_code_t im_spi_slv_service_fifo(im_spi_slv_t *dev)
{
    hal_spi_slv_fifo_level_t level;
    error_code_t ret;

    ret = im_spi_slv_check_hw_error(dev);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_spi_slv_fifo_level_get(&dev->hal_handle, &level);
    if (ret != IM_OK) {
        return ret;
    }

    if ((dev->direction & (uint32_t)HAL_SPI_SLV_DIRECTION_RX) != 0U) {
        ret = im_spi_slv_copy_rx_fifo_to_buffer(dev, level.rx_fill_count);
        if (ret != IM_OK) {
            return ret;
        }
    }
    if ((dev->direction & (uint32_t)HAL_SPI_SLV_DIRECTION_TX) != 0U) {
        ret = im_spi_slv_tx_fifo_fill(dev, level.tx_available_count);
        if (ret != IM_OK) {
            return ret;
        }
    }

    return IM_OK;
}


static error_code_t im_spi_slv_start_polling(im_spi_slv_t *dev,
                                             const im_spi_slv_transfer_t *transfer)
{
    error_code_t ret;

    ret = im_spi_slv_begin(dev, transfer);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_spi_slv_enable(&dev->hal_handle, dev->direction);
    if (ret == IM_OK) {
        ret = im_spi_slv_tx_prefill(dev);
    }
    if (ret != IM_OK) {
        im_spi_slv_finish(dev, ret);
        return ret;
    }

    if (im_spi_slv_transfer_is_complete(dev)) {
        im_spi_slv_finish(dev, IM_OK);
    }
    return IM_OK;
}

static error_code_t im_spi_slv_wait_polling(im_spi_slv_t *dev, uint32_t timeout_ms)
{
    uint64_t start_us = sys_time_get_us();
    const uint64_t timeout_us = (uint64_t)timeout_ms * 1000ULL;
    error_code_t ret;

    while (dev->state == IM_SPI_SLV_STATE_BUSY) {
        ret = im_spi_slv_service_fifo(dev);
        if (ret != IM_OK) {
            im_spi_slv_finish(dev, ret);
            return ret;
        }
        if (im_spi_slv_transfer_is_complete(dev)) {
            im_spi_slv_finish(dev, IM_OK);
            break;
        }
        if ((sys_time_get_us() - start_us) >= timeout_us) {
            im_spi_slv_finish(dev, IM_ERR_TIMEOUT);
            return IM_ERR_TIMEOUT;
        }
    }

    return dev->last_status;
}

static void im_spi_slv_irq_service(hal_spi_slv_handle_t *hal_handle, void *user_data)
{
    im_spi_slv_t *dev = (im_spi_slv_t *)user_data;
    error_code_t ret;

    (void)hal_handle;
    if (dev == NULL) {
        return;
    }
    if (dev->state == IM_SPI_SLV_STATE_LISTENING) {
        if (dev->config.callback != NULL) {
            dev->config.callback(dev,
                                 IM_SPI_SLV_EVENT_RX_READY,
                                 dev->config.user_data);
        }
        return;
    }
    if (dev->state != IM_SPI_SLV_STATE_BUSY) {
        return;
    }

    ret = im_spi_slv_service_fifo(dev);
    if (ret == IM_OK) {
        if (im_spi_slv_transfer_is_complete(dev)) {
            im_spi_slv_finish(dev, IM_OK);
            return;
        }

        ret = im_spi_slv_irq_transfer_config(dev, 0U);
    }

    if (ret != IM_OK) {
        im_spi_slv_finish(dev, ret);
    }
}

static void im_spi_slv_irq_error(hal_spi_slv_handle_t *hal_handle, void *user_data)
{
    im_spi_slv_t *dev = (im_spi_slv_t *)user_data;

    (void)hal_handle;
    if ((dev != NULL) &&
        ((dev->state == IM_SPI_SLV_STATE_BUSY) ||
         (dev->state == IM_SPI_SLV_STATE_LISTENING))) {
        im_spi_slv_finish(dev, IM_ERR_IO);
    }
}

static bool im_spi_slv_irq_source_is_pending(const im_spi_slv_t *dev, uint32_t status)
{
    if ((dev->direction & (uint32_t)HAL_SPI_SLV_DIRECTION_TX) != 0U) {
        if ((status & IM_SPI_SLV_TX_ERROR_STATUS_MASK) != 0U) {
            return true;
        }
        if ((dev->state == IM_SPI_SLV_STATE_BUSY) &&
            (dev->tx_remaining != 0U) &&
            ((status & HAL_SPI_SLV_STATUS_TX_WRITE_FLAG) != 0U)) {
            return true;
        }
    }

    if ((dev->direction & (uint32_t)HAL_SPI_SLV_DIRECTION_RX) != 0U) {
        if ((status & IM_SPI_SLV_RX_ERROR_STATUS_MASK) != 0U) {
            return true;
        }
        if ((dev->state == IM_SPI_SLV_STATE_BUSY) &&
            (dev->rx_remaining != 0U) &&
            ((status & HAL_SPI_SLV_STATUS_RX_READ_FLAG) != 0U)) {
            return true;
        }
    }

    return false;
}

static void im_spi_slv_irq_fail(im_spi_slv_t *dev, error_code_t status)
{
    if (dev->state == IM_SPI_SLV_STATE_BUSY) {
        im_spi_slv_finish(dev, status);
    }
}

static void im_spi_slv_irq_entry(uint32_t irq_id, void *user_ctx)
{
    im_spi_slv_t *dev = (im_spi_slv_t *)user_ctx;
    uint32_t service_count = 0U;
    uint32_t status;
    bool source_pending;
    error_code_t ret;

    (void)irq_id;
    if ((dev == NULL) || (dev->hal_handle.is_initialized == false)) {
        return;
    }

    hal_spi_slv_irq_handler(&dev->hal_handle);
    if (dev->state != IM_SPI_SLV_STATE_BUSY) {
        return;
    }

    for (;;) {
        ret = hal_spi_slv_status_get(&dev->hal_handle, &status);
        if (ret != IM_OK) {
            im_spi_slv_irq_fail(dev, ret);
            return;
        }

        source_pending = im_spi_slv_irq_source_is_pending(dev, status);
        if (source_pending) {
            im_spi_slv_irq_service(&dev->hal_handle, dev);
            if (dev->state != IM_SPI_SLV_STATE_BUSY) {
                return;
            }
            service_count++;
            if (service_count < IM_SPI_SLV_IRQ_SERVICE_BUDGET) {
                continue;
            }
        } else {
            ret = hal_spi_slv_irq_clear(&dev->hal_handle);
            if (ret != IM_OK) {
                im_spi_slv_irq_fail(dev, ret);
                return;
            }
        }

        ret = im_spi_slv_irq_transfer_config(dev, 1U);
        if (ret != IM_OK) {
            im_spi_slv_irq_fail(dev, ret);
            return;
        }
        ret = hal_spi_slv_status_get(&dev->hal_handle, &status);
        if (ret != IM_OK) {
            im_spi_slv_irq_fail(dev, ret);
            return;
        }

        source_pending = im_spi_slv_irq_source_is_pending(dev, status);
        if ((!source_pending &&
             ((status & HAL_SPI_SLV_STATUS_IRQ) == 0U)) ||
            (source_pending &&
             ((status & HAL_SPI_SLV_STATUS_IRQ) != 0U))) {
            return;
        }

        ret = im_spi_slv_irq_transfer_config(dev, 0U);
        if (ret != IM_OK) {
            im_spi_slv_irq_fail(dev, ret);
            return;
        }
        service_count = 0U;
    }
}

static error_code_t im_spi_slv_start_irq(im_spi_slv_t *dev, const im_spi_slv_transfer_t *transfer)
{
    error_code_t ret;

    ret = im_spi_slv_begin(dev, transfer);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_spi_slv_irq_config(&dev->hal_handle, 0U, 0U, 0U);
    if (ret == IM_OK) {
        ret = hal_spi_slv_enable(&dev->hal_handle, dev->direction);
    }
    if (ret == IM_OK) {
        ret = im_spi_slv_tx_prefill(dev);
    }
    if (ret != IM_OK) {
        im_spi_slv_finish(dev, ret);
        return ret;
    }

    if (im_spi_slv_transfer_is_complete(dev)) {
        im_spi_slv_finish(dev, IM_OK);
        return IM_OK;
    }

    ret = im_spi_slv_irq_transfer_config(dev, 1U);
    if (ret != IM_OK) {
        im_spi_slv_finish(dev, ret);
    }
    return ret;
}

static im_dma_bus_width_t im_spi_slv_dma_bus_width(uint32_t bytes_per_frame)
{
    if (bytes_per_frame == 1U) {
        return IM_DMA_BUS_WIDTH_8BIT;
    }
    if (bytes_per_frame == 2U) {
        return IM_DMA_BUS_WIDTH_16BIT;
    }

    return IM_DMA_BUS_WIDTH_32BIT;
}

static bool im_spi_slv_dma_buffer_is_aligned(const void *buf)
{
    return (buf != NULL) &&(((uintptr_t)buf % IM_SPI_SLV_DMA_BUFFER_ALIGN) == 0U);
}

static void im_spi_slv_dma_stop_one(im_dma_t *dma)
{
    im_dma_state_t state;

    if ((im_dma_get_state(dma, &state) == IM_OK) && (state == IM_DMA_STATE_BUSY)) {
        (void)im_dma_stop(dma);
    }
}

static void im_spi_slv_dma_stop(im_spi_slv_t *dev)
{
    if ((dev == NULL) || !dev->dma_opened) {
        return;
    }

    im_spi_slv_dma_stop_one(&dev->tx_dma);
    im_spi_slv_dma_stop_one(&dev->rx_dma);
}

static void im_spi_slv_dma_callback(im_dma_t *dma, error_code_t status, void *user_ctx)
{
    im_spi_slv_t *dev = (im_spi_slv_t *)user_ctx;
    im_dma_state_t dma_state;

    if ((dev == NULL) || (dev->state != IM_SPI_SLV_STATE_BUSY)) {
        return;
    }

    if (status != IM_OK) {
        im_spi_slv_dma_stop(dev);
        im_spi_slv_finish(dev, status);
        return;
    }

    status = im_dma_get_state(dma, &dma_state);
    if (status != IM_OK) {
        im_spi_slv_dma_stop(dev);
        im_spi_slv_finish(dev, status);
        return;
    }
    if (dma_state == IM_DMA_STATE_BUSY) {
        return;
    }
    if (dma_state != IM_DMA_STATE_READY) {
        im_spi_slv_dma_stop(dev);
        im_spi_slv_finish(dev, IM_ERR_IO);
        return;
    }

    if (dma == &dev->tx_dma) {
        dev->tx_queued += dev->tx_remaining;
        dev->tx_buf += dev->tx_remaining * dev->tx_bytes_per_frame;
        dev->tx_remaining = 0U;
        dev->dma_done_mask |= IM_SPI_SLV_DMA_DONE_TX;
    } else if (dma == &dev->rx_dma) {
        dev->rx_completed = dev->frame_count;
        dev->rx_remaining = 0U;
        dev->dma_done_mask |= IM_SPI_SLV_DMA_DONE_RX;
        if (dev->config.manage_dma_cache &&
            (dev->dma_rx_buf != NULL) && (dev->dma_rx_bytes != 0U)) {
            sys_cache_data_invalidate_by_addr(dev->dma_rx_buf, dev->dma_rx_bytes);
        }
    } else {
        return;
    }

    if ((dev->dma_done_mask & dev->dma_required_mask) != dev->dma_required_mask) {
        return;
    }

    status = im_spi_slv_check_hw_error(dev);
    im_spi_slv_finish(dev, status);
}

static error_code_t im_spi_slv_dma_release(im_dma_t *dma)
{
    im_dma_state_t state;
    error_code_t ret;

    ret = im_dma_get_state(dma, &state);
    if (ret != IM_OK) {
        return ret;
    }

    return (state == IM_DMA_STATE_RELEASED) ? IM_OK : im_dma_release(dma);
}

static error_code_t im_spi_slv_dma_open(im_spi_slv_t *dev)
{
    hal_dma_request_t rx_request;
    hal_dma_request_t tx_request;
    error_code_t cleanup_ret;
    error_code_t ret;

    if (dev->dma_opened) {
        return IM_OK;
    }

    ret = hal_spi_slv_dma_request_get(&dev->hal_handle,
                                      (uint32_t)HAL_SPI_SLV_DIRECTION_TX,
                                      &tx_request);
    if (ret != IM_OK) {
        return ret;
    }

    ret = im_dma_request(&dev->tx_dma,
                         tx_request,
                         im_spi_slv_dma_bus_width(dev->tx_bytes_per_frame),
                         dev->tx_bytes_per_frame,
                         im_spi_slv_dma_callback,
                         dev);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_spi_slv_dma_request_get(&dev->hal_handle,
                                      (uint32_t)HAL_SPI_SLV_DIRECTION_RX,
                                      &rx_request);
    if (ret != IM_OK) {
        cleanup_ret = im_spi_slv_dma_release(&dev->tx_dma);
        return (cleanup_ret != IM_OK) ? cleanup_ret : ret;
    }

    ret = im_dma_request(&dev->rx_dma,
                         rx_request,
                         im_spi_slv_dma_bus_width(dev->rx_bytes_per_frame),
                         dev->rx_bytes_per_frame,
                         im_spi_slv_dma_callback,
                         dev);
    if (ret != IM_OK) {
        cleanup_ret = im_spi_slv_dma_release(&dev->tx_dma);
        return (cleanup_ret != IM_OK) ? cleanup_ret : ret;
    }

    dev->dma_opened = true;
    return IM_OK;
}

static error_code_t im_spi_slv_dma_close(im_spi_slv_t *dev)
{
    error_code_t first_ret = IM_OK;
    error_code_t ret;

    if (!dev->dma_opened) {
        return IM_OK;
    }

    ret = im_spi_slv_dma_release(&dev->tx_dma);
    if (ret != IM_OK) {
        first_ret = ret;
    }
    ret = im_spi_slv_dma_release(&dev->rx_dma);
    if ((ret != IM_OK) && (first_ret == IM_OK)) {
        first_ret = ret;
    }
    dev->dma_opened = (first_ret != IM_OK);
    return first_ret;
}

static error_code_t im_spi_slv_validate_dma_transfer(const im_spi_slv_t *dev,
                                                     const im_spi_slv_transfer_t *transfer,
                                                     size_t *tx_bytes_out,
                                                     size_t *rx_bytes_out)
{
    size_t tx_bytes = 0U;
    size_t rx_bytes = 0U;

    if ((dev == NULL) || (transfer == NULL) ||
        (tx_bytes_out == NULL) || (rx_bytes_out == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }
    if ((transfer->frame_count == 0U) ||
        (transfer->frame_count > (size_t)UINT32_MAX) ||
        ((transfer->tx_buffer == NULL) && (transfer->rx_buffer == NULL))) {
        return IM_ERR_INVALID_PARAM;
    }

    if (transfer->tx_buffer != NULL) {
        if (!im_spi_slv_dma_buffer_is_aligned(transfer->tx_buffer) ||
            (transfer->frame_count > ((size_t)UINT32_MAX / dev->tx_bytes_per_frame))) {
            return IM_ERR_INVALID_PARAM;
        }
        tx_bytes = transfer->frame_count * dev->tx_bytes_per_frame;
    }
    if (transfer->rx_buffer != NULL) {
        if (!im_spi_slv_dma_buffer_is_aligned(transfer->rx_buffer) ||
            (transfer->frame_count > ((size_t)UINT32_MAX / dev->rx_bytes_per_frame))) {
            return IM_ERR_INVALID_PARAM;
        }
        rx_bytes = transfer->frame_count * dev->rx_bytes_per_frame;
    }

    *tx_bytes_out = tx_bytes;
    *rx_bytes_out = rx_bytes;
    return IM_OK;
}

static error_code_t im_spi_slv_start_dma(im_spi_slv_t *dev, const im_spi_slv_transfer_t *transfer)
{
    uintptr_t tx_data_address = 0U;
    uintptr_t rx_data_address = 0U;
    size_t tx_bytes;
    size_t rx_bytes;
    size_t tx_dma_bytes;
    error_code_t ret;

    if ((dev->state == IM_SPI_SLV_STATE_BUSY) ||
        (dev->state == IM_SPI_SLV_STATE_LISTENING)) {
        return IM_ERR_BUSY;
    }
    if (dev->state == IM_SPI_SLV_STATE_RESET) {
        return IM_ERR_NOT_READY;
    }

    dev->tx_bytes_per_frame = im_spi_slv_bytes_per_frame(dev->hal_handle.init.tx_bitwidth);
    dev->rx_bytes_per_frame = im_spi_slv_bytes_per_frame(dev->hal_handle.init.rx_bitwidth);
    ret = im_spi_slv_validate_dma_transfer(dev, transfer, &tx_bytes, &rx_bytes);
    if (ret != IM_OK) {
        return ret;
    }

    ret = im_spi_slv_dma_open(dev);
    if (ret != IM_OK) {
        return ret;
    }
    ret = im_spi_slv_begin(dev, transfer);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_spi_slv_threshold_config(&dev->hal_handle,
                                       IM_SPI_SLV_DMA_REQUEST_THRESHOLD,
                                       dev->config.hal_config.rx_write_threshold,
                                       dev->config.hal_config.tx_read_threshold,
                                       IM_SPI_SLV_DMA_REQUEST_THRESHOLD);
    if (ret == IM_OK) {
        ret = hal_spi_slv_irq_config(&dev->hal_handle, 0U, 0U, 0U);
    }
    if ((ret == IM_OK) && (transfer->tx_buffer != NULL)) {
        ret = hal_spi_slv_tx_dma_address_get(&dev->hal_handle, &tx_data_address);
    }
    if ((ret == IM_OK) && (transfer->rx_buffer != NULL)) {
        ret = hal_spi_slv_rx_dma_address_get(&dev->hal_handle, &rx_data_address);
    }
    if (ret != IM_OK) {
        im_spi_slv_finish(dev, ret);
        return ret;
    }

    dev->dma_done_mask = 0U;
    dev->dma_required_mask = 0U;
    dev->dma_rx_buf = transfer->rx_buffer;
    dev->dma_rx_bytes = rx_bytes;
    if (transfer->tx_buffer != NULL) {
        dev->dma_required_mask |= IM_SPI_SLV_DMA_DONE_TX;
        if (dev->config.manage_dma_cache) {
            sys_cache_data_clean_by_addr(transfer->tx_buffer, tx_bytes);
        }
    }
    if (transfer->rx_buffer != NULL) {
        dev->dma_required_mask |= IM_SPI_SLV_DMA_DONE_RX;
        if (dev->config.manage_dma_cache) {
            sys_cache_data_clean_invalidate_by_addr(transfer->rx_buffer, rx_bytes);
        }
    }

    ret = hal_spi_slv_enable(&dev->hal_handle, dev->direction);
    if (ret != IM_OK) {
        goto fail;
    }

    /*
     * Match the IRQ and polling paths: arm the data path before preloading
     * TX. Preloading while TX_EN is clear leaves the first transmitted bit
     * stale, which was observed as only the MSB of frame 0 being wrong.
     */
    if (transfer->tx_buffer != NULL) {
        ret = im_spi_slv_tx_prefill(dev);
        if (ret != IM_OK) {
            goto fail;
        }
        if (dev->tx_remaining == 0U) {
            dev->dma_done_mask |= IM_SPI_SLV_DMA_DONE_TX;
        }
    }

    if (transfer->rx_buffer != NULL) {
        ret = im_dma_start(&dev->rx_dma,
                           (const void *)rx_data_address,
                           transfer->rx_buffer,
                           (uint32_t)rx_bytes);
        if (ret != IM_OK) {
            goto fail;
        }
    }

    if ((transfer->tx_buffer != NULL) && (dev->tx_remaining != 0U)) {
        tx_dma_bytes = dev->tx_remaining * dev->tx_bytes_per_frame;
        ret = im_dma_start(&dev->tx_dma,
                           dev->tx_buf,
                           (void *)tx_data_address,
                           (uint32_t)tx_dma_bytes);
        if (ret != IM_OK) {
            goto fail;
        }
    }

    if ((dev->dma_done_mask & dev->dma_required_mask) == dev->dma_required_mask) {
        im_spi_slv_finish(dev, im_spi_slv_check_hw_error(dev));
    }
    return IM_OK;

fail:
    im_spi_slv_dma_stop(dev);
    im_spi_slv_finish(dev, ret);
    return ret;
}

static void im_spi_slv_abort_active(im_spi_slv_t *dev)
{
    if (dev->config.transfer_mode == IM_SPI_SLV_TRANSFER_DMA) {
        im_spi_slv_dma_stop(dev);
    }
    (void)hal_spi_slv_irq_config(&dev->hal_handle, 0U, 0U, 0U);
    (void)hal_spi_slv_disable(&dev->hal_handle, dev->direction);
}

void im_spi_slv_config_struct_init(im_spi_slv_config_t *config)
{
    if (config == NULL) {
        return;
    }

    (void)memset(config, 0, sizeof(*config));
    config->instance = IM_SPI_SLV_INSTANCE_0;
    (void)hal_spi_slv_init_config_default(&config->hal_config);
    config->hal_config.rx_read_threshold = IM_SPI_SLV_DEFAULT_RX_THRESHOLD;
    config->hal_config.tx_write_threshold = IM_SPI_SLV_DEFAULT_TX_THRESHOLD;
    config->transfer_mode = IM_SPI_SLV_TRANSFER_POLLING;
    config->timeout_ms = IM_SPI_SLV_DEFAULT_TIMEOUT_MS;
    config->irq_name = IM_SPI_SLV_DEFAULT_IRQ_NAME;
    config->manage_dma_cache = true;
}

error_code_t im_spi_slv_init(im_spi_slv_t *dev, const im_spi_slv_config_t *config)
{
    error_code_t cleanup_ret;
    error_code_t ret;
    spi_slv_regs_t *instance;

    if ((dev == NULL) || (config == NULL) ||
        (config->transfer_mode < IM_SPI_SLV_TRANSFER_POLLING) ||
        (config->transfer_mode > IM_SPI_SLV_TRANSFER_DMA)) {
        return IM_ERR_INVALID_PARAM;
    }
    ret = hal_spi_slv_instance_get((uint32_t)config->instance, &instance);
    if (ret != IM_OK) {
        return ret;
    }

    (void)memset(dev, 0, sizeof(*dev));
    dev->config = *config;
    dev->state = IM_SPI_SLV_STATE_RESET;
    dev->last_status = IM_ERR_NOT_READY;
    ret = hal_spi_slv_handle_init(&dev->hal_handle, instance);
    if (ret != IM_OK) {
        dev->last_status = ret;
        return ret;
    }
    dev->hal_handle.init = dev->config.hal_config;
    ret = hal_spi_slv_init(&dev->hal_handle);
    if (ret != IM_OK) {
        dev->last_status = ret;
        return ret;
    }

    if (dev->config.transfer_mode == IM_SPI_SLV_TRANSFER_IRQ) {
        ret = hal_spi_slv_user_data_set(&dev->hal_handle, dev);
        if (ret == IM_OK) {
            ret = hal_spi_slv_callback_register(&dev->hal_handle,
                                                HAL_SPI_SLV_CALLBACK_TX_READY,
                                                im_spi_slv_irq_service);
        }
        if (ret == IM_OK) {
            ret = hal_spi_slv_callback_register(&dev->hal_handle,
                                                HAL_SPI_SLV_CALLBACK_RX_READY,
                                                im_spi_slv_irq_service);
        }
        if (ret == IM_OK) {
            ret = hal_spi_slv_callback_register(&dev->hal_handle,
                                                HAL_SPI_SLV_CALLBACK_ERROR,
                                                im_spi_slv_irq_error);
        }
        if (ret == IM_OK) {
            ret = im_spi_slv_irq_open(dev);
        }
        if (ret != IM_OK) {
            cleanup_ret = im_spi_slv_irq_close(dev);
            if (cleanup_ret == IM_OK) {
                cleanup_ret = hal_spi_slv_deinit(&dev->hal_handle);
            }
            dev->state = (cleanup_ret == IM_OK) ?
                         IM_SPI_SLV_STATE_RESET : IM_SPI_SLV_STATE_ERROR;
            dev->last_status = (cleanup_ret != IM_OK) ? cleanup_ret : ret;
            return dev->last_status;
        }
    }

    dev->state = IM_SPI_SLV_STATE_READY;
    dev->last_status = IM_OK;
    return IM_OK;
}

error_code_t im_spi_slv_start(im_spi_slv_t *dev, const im_spi_slv_transfer_t *transfer)
{
    if (dev == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    if (dev->config.transfer_mode == IM_SPI_SLV_TRANSFER_DMA) {
        return im_spi_slv_start_dma(dev, transfer);
    }
    if (dev->config.transfer_mode == IM_SPI_SLV_TRANSFER_IRQ) {
        return im_spi_slv_start_irq(dev, transfer);
    }

    return im_spi_slv_start_polling(dev, transfer);
}

error_code_t im_spi_slv_wait(im_spi_slv_t *dev, uint32_t timeout_ms)
{
    uint64_t end_us;
    int wait_ret;

    if (dev == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    if (dev->state == IM_SPI_SLV_STATE_LISTENING) {
        return IM_ERR_BUSY;
    }
    if (dev->state != IM_SPI_SLV_STATE_BUSY) {
        return dev->last_status;
    }

    timeout_ms = im_spi_slv_effective_timeout(dev, timeout_ms);
    if (dev->config.transfer_mode == IM_SPI_SLV_TRANSFER_POLLING) {
        return im_spi_slv_wait_polling(dev, timeout_ms);
    }

    end_us = sys_time_get_us() + (uint64_t)timeout_ms * 1000ULL;
    do {
        wait_ret = os_thread_waiter_wait_until(&dev->waiter, end_us);
    } while ((wait_ret != 0) && (sys_time_get_us() < end_us));

    if (wait_ret != 0) {
        if (dev->state == IM_SPI_SLV_STATE_BUSY) {
            im_spi_slv_abort_active(dev);
            im_spi_slv_finish(dev, IM_ERR_TIMEOUT);
            return IM_ERR_TIMEOUT;
        }
    }
    return dev->last_status;
}

error_code_t im_spi_slv_transfer(im_spi_slv_t *dev,
                                 const im_spi_slv_transfer_t *transfer,
                                 uint32_t timeout_ms)
{
    error_code_t ret;

    ret = im_spi_slv_start(dev, transfer);
    if (ret != IM_OK) {
        return ret;
    }
    return im_spi_slv_wait(dev, im_spi_slv_effective_timeout(dev, timeout_ms));
}

error_code_t im_spi_slv_listen_start(im_spi_slv_t *dev, size_t watermark_frames)
{
    uint8_t listen_threshold;
    error_code_t ret;

    if ((dev == NULL) || (watermark_frames == 0U) ||
        (watermark_frames > HAL_SPI_SLV_FIFO_DEPTH)) {
        return IM_ERR_INVALID_PARAM;
    }
    ret = hal_spi_slv_listen_threshold_get((uint32_t)watermark_frames, &listen_threshold);
    if (ret != IM_OK) {
        return ret;
    }
    if (dev->config.transfer_mode != IM_SPI_SLV_TRANSFER_IRQ) {
        return IM_ERR_UNSUPPORTED;
    }
    if (dev->config.callback == NULL) {
        return IM_ERR_NOT_READY;
    }
    if ((dev->state == IM_SPI_SLV_STATE_BUSY) ||
        (dev->state == IM_SPI_SLV_STATE_LISTENING)) {
        return IM_ERR_BUSY;
    }
    if (dev->state == IM_SPI_SLV_STATE_RESET) {
        return IM_ERR_NOT_READY;
    }

    ret = hal_spi_slv_reset(&dev->hal_handle);
    if (ret != IM_OK) {
        dev->state = IM_SPI_SLV_STATE_ERROR;
        dev->last_status = ret;
        return ret;
    }

    dev->direction = (uint32_t)HAL_SPI_SLV_DIRECTION_RX;
    dev->frame_count = 0U;
    dev->tx_remaining = 0U;
    dev->rx_remaining = 0U;
    dev->tx_queued = 0U;
    dev->rx_completed = 0U;
    dev->rx_bytes_per_frame = im_spi_slv_bytes_per_frame(dev->hal_handle.init.rx_bitwidth);
    dev->listen_threshold = listen_threshold;
    dev->last_status = IM_ERR_NOT_READY;
    os_thread_waiter_init(&dev->waiter);

    ret = hal_spi_slv_transfer_count_set(&dev->hal_handle, UINT32_MAX, 0U);
    if (ret == IM_OK) {
        ret = hal_spi_slv_threshold_config(&dev->hal_handle,
                                           dev->listen_threshold,
                                           dev->config.hal_config.rx_write_threshold,
                                           dev->config.hal_config.tx_read_threshold,
                                           dev->config.hal_config.tx_write_threshold);
    }
    if (ret == IM_OK) {
        ret = hal_spi_slv_irq_config(&dev->hal_handle, 0U, 0U, 0U);
    }
    if (ret == IM_OK) {
        ret = hal_spi_slv_enable(&dev->hal_handle, dev->direction);
    }
    if (ret == IM_OK) {
        dev->state = IM_SPI_SLV_STATE_LISTENING;
        ret = hal_spi_slv_irq_config(&dev->hal_handle,
                                     IM_SPI_SLV_RX_IRQ_MASK,
                                     0U,
                                     1U);
    }
    if (ret != IM_OK) {
        (void)hal_spi_slv_disable(&dev->hal_handle, dev->direction);
        dev->state = IM_SPI_SLV_STATE_ERROR;
        dev->last_status = ret;
        return ret;
    }

    return IM_OK;
}

error_code_t im_spi_slv_read_available(im_spi_slv_t *dev,
                                       void *buffer_out,
                                       size_t frame_capacity,
                                       size_t *frame_count_out)
{
    hal_spi_slv_fifo_level_t level;
    uint8_t *buffer = (uint8_t *)buffer_out;
    size_t frame_count;
    size_t index;
    uint32_t value;
    error_code_t ret;

    if ((dev == NULL) || (buffer_out == NULL) ||
        (frame_capacity == 0U) || (frame_count_out == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }
    if (dev->state != IM_SPI_SLV_STATE_LISTENING) {
        return IM_ERR_NOT_READY;
    }

    ret = hal_spi_slv_fifo_level_get(&dev->hal_handle, &level);
    if (ret != IM_OK) {
        return ret;
    }
    frame_count = level.rx_fill_count;
    if (frame_count > frame_capacity) {
        frame_count = frame_capacity;
    }

    for (index = 0U; index < frame_count; index++) {
        ret = hal_spi_slv_fifo_read(&dev->hal_handle, &value);
        if (ret != IM_OK) {
            return ret;
        }
        im_spi_slv_unpack_word_to_bytes(
            buffer + (index * dev->rx_bytes_per_frame),
            dev->rx_bytes_per_frame,
            value);
    }

    dev->rx_completed += frame_count;
    *frame_count_out = frame_count;
    return IM_OK;
}

error_code_t im_spi_slv_listen_stop(im_spi_slv_t *dev)
{
    error_code_t ret;

    if (dev == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    if (dev->state == IM_SPI_SLV_STATE_RESET) {
        return IM_ERR_NOT_READY;
    }
    if (dev->state != IM_SPI_SLV_STATE_LISTENING) {
        return IM_OK;
    }

    (void)hal_spi_slv_irq_config(&dev->hal_handle, 0U, 0U, 0U);
    (void)hal_spi_slv_disable(&dev->hal_handle, (uint32_t)HAL_SPI_SLV_DIRECTION_RX);
    ret = hal_spi_slv_reset(&dev->hal_handle);
    dev->last_status = ret;
    dev->state = (ret == IM_OK) ? IM_SPI_SLV_STATE_READY : IM_SPI_SLV_STATE_ERROR;
    return ret;
}

error_code_t im_spi_slv_abort(im_spi_slv_t *dev)
{
    error_code_t ret;

    if (dev == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    if (dev->state == IM_SPI_SLV_STATE_RESET) {
        return IM_ERR_NOT_READY;
    }
    if ((dev->state != IM_SPI_SLV_STATE_BUSY) &&
        (dev->state != IM_SPI_SLV_STATE_LISTENING)) {
        return IM_OK;
    }

    im_spi_slv_abort_active(dev);
    ret = hal_spi_slv_reset(&dev->hal_handle);
    dev->last_status = (ret == IM_OK) ? IM_ERR_NOT_READY : ret;
    dev->state = (ret == IM_OK) ? IM_SPI_SLV_STATE_READY : IM_SPI_SLV_STATE_ERROR;
    if (dev->config.transfer_mode != IM_SPI_SLV_TRANSFER_POLLING) {
        os_thread_waiter_wakeup(&dev->waiter);
    }
    if (dev->config.callback != NULL) {
        dev->config.callback(dev,
                             IM_SPI_SLV_EVENT_TRANSFER_ABORTED,
                             dev->config.user_data);
    }
    return ret;
}


error_code_t im_spi_slv_deinit(im_spi_slv_t *dev)
{
    error_code_t ret;

    if (dev == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    if ((dev->state == IM_SPI_SLV_STATE_BUSY) ||
        (dev->state == IM_SPI_SLV_STATE_LISTENING)) {
        im_spi_slv_abort_active(dev);
    }

    ret = im_spi_slv_irq_close(dev);
    if (ret != IM_OK) {
        dev->state = IM_SPI_SLV_STATE_ERROR;
        dev->last_status = ret;
        return ret;
    }

    ret = im_spi_slv_dma_close(dev);
    if (ret != IM_OK) {
        dev->state = IM_SPI_SLV_STATE_ERROR;
        dev->last_status = ret;
        return ret;
    }

    if (dev->hal_handle.is_initialized) {
        ret = hal_spi_slv_deinit(&dev->hal_handle);
        if (ret != IM_OK) {
            dev->state = IM_SPI_SLV_STATE_ERROR;
            dev->last_status = ret;
            return ret;
        }
    }

    dev->state = IM_SPI_SLV_STATE_RESET;
    dev->last_status = IM_OK;
    return IM_OK;
}

im_spi_slv_state_t im_spi_slv_get_state(const im_spi_slv_t *dev)
{
    return (dev != NULL) ? dev->state : IM_SPI_SLV_STATE_RESET;
}

error_code_t im_spi_slv_get_last_status(const im_spi_slv_t *dev)
{
    return (dev != NULL) ? dev->last_status : IM_ERR_INVALID_PARAM;
}

error_code_t im_spi_slv_get_clock_info(const im_spi_slv_t *dev,
                                       im_spi_slv_clock_info_t *clock_info_out)
{
    if ((dev == NULL) || (clock_info_out == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }
    if (dev->hal_handle.is_initialized == false) {
        return IM_ERR_NOT_READY;
    }

    clock_info_out->module_clock_parent =
        dev->hal_handle.init.module_clock_parent;
    clock_info_out->module_clock_hz = dev->hal_handle.module_clock_hz;
    return IM_OK;
}

error_code_t im_spi_slv_get_progress(const im_spi_slv_t *dev,
                                   im_spi_slv_progress_t *progress_out)
{
    irq_flags_t irq_flags;

    if ((dev == NULL) || (progress_out == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }

    local_irq_save(irq_flags);
    progress_out->frame_count = dev->frame_count;
    progress_out->tx_frames_queued = dev->tx_queued;
    progress_out->rx_frames_completed = dev->rx_completed;
    progress_out->tx_frames_remaining = dev->tx_remaining;
    progress_out->rx_frames_remaining = dev->rx_remaining;
    local_irq_restore(irq_flags);
    return IM_OK;
}
