#include "im_uart.h"

#include <string.h>

#include "im_cache.h"
#include "im_irq.h"
#include "im_mmio.h"
#include "im_time.h"
#include "v1_cpu.h"

#define IM_UART_DEFAULT_IRQ_NAME "im_uart"

static uint32_t im_uart_effective_timeout(uint32_t timeout_ms)
{
    return (timeout_ms == 0U) ? IM_UART_DEFAULT_TIMEOUT_MS : timeout_ms;
}

static uint32_t im_uart_timeout_resolve(const im_uart_t *dev, uint32_t timeout_ms)
{
    if (timeout_ms != 0U) {
        return timeout_ms;
    }

    return im_uart_effective_timeout(dev->config.timeout_ms);
}

static void im_uart_state_update(im_uart_t *dev)
{
    if (dev->tx_busy && dev->rx_busy) {
        dev->state = IM_UART_STATE_TX_RX_BUSY;
    } else if (dev->tx_busy) {
        dev->state = IM_UART_STATE_TX_BUSY;
    } else if (dev->rx_busy) {
        dev->state = IM_UART_STATE_RX_BUSY;
    } else if (dev->last_status == IM_OK) {
        dev->state = IM_UART_STATE_READY;
    } else {
        dev->state = IM_UART_STATE_ERROR;
    }
}

static void im_uart_event_emit(im_uart_t *dev, im_uart_event_t event, error_code_t status)
{
    if (dev->config.callback != NULL) {
        dev->config.callback(dev, event, status, dev->config.user_data);
    }
}

static error_code_t im_uart_irq_mask_update(im_uart_t *dev, uint32_t source_mask, bool enable)
{
    uintptr_t irq_state;
    error_code_t ret;

    irq_state = v1_cpu_irq_save();
    if (enable) {
        dev->irq_enable_mask |= source_mask;
    } else {
        dev->irq_enable_mask &= ~source_mask;
    }
    ret = hal_uart_irq_config(&dev->hal_handle, dev->irq_enable_mask);
    v1_cpu_irq_restore(irq_state);
    return ret;
}

static void im_uart_tx_complete(im_uart_t *dev, error_code_t status)
{
    uintptr_t irq_state;
    bool completed = false;

    irq_state = v1_cpu_irq_save();
    if (dev->tx_busy) {
        dev->tx_busy = false;
        dev->tx_status = status;
        dev->last_status = status;
        dev->irq_enable_mask &= ~(uint32_t)HAL_UART_IRQ_TX_READY;
        (void)hal_uart_irq_config(&dev->hal_handle, dev->irq_enable_mask);
        im_uart_state_update(dev);
        completed = true;
    }
    v1_cpu_irq_restore(irq_state);

    if (completed) {
        os_thread_waiter_wakeup(&dev->tx_waiter);
        im_uart_event_emit(dev, (status == IM_ERR_TIMEOUT) ?
                           IM_UART_EVENT_TX_TIMEOUT : IM_UART_EVENT_TX_DONE, status);
    }
}

static void im_uart_rx_complete(im_uart_t *dev, error_code_t status, im_uart_event_t event)
{
    uintptr_t irq_state;
    bool completed = false;

    irq_state = v1_cpu_irq_save();
    if (dev->rx_busy) {
        dev->rx_busy = false;
        dev->rx_status = status;
        dev->last_status = status;
        dev->irq_enable_mask &= ~((uint32_t)HAL_UART_IRQ_RX_READY |
                                  (uint32_t)HAL_UART_IRQ_RX_TIMEOUT |
                                  (uint32_t)HAL_UART_IRQ_LINE_STATUS);
        (void)hal_uart_irq_config(&dev->hal_handle, dev->irq_enable_mask);
        im_uart_state_update(dev);
        completed = true;
    }
    v1_cpu_irq_restore(irq_state);

    if (completed) {
        os_thread_waiter_wakeup(&dev->rx_waiter);
        im_uart_event_emit(dev, event, status);
    }
}

static void im_uart_tx_service(im_uart_t *dev)
{
    uint32_t status;
    error_code_t ret;

    while (dev->tx_position < dev->tx_length) {
        ret = hal_uart_fifo_write(&dev->hal_handle, dev->tx_buffer[dev->tx_position]);
        if (ret == IM_ERR_BUSY) {
            return;
        }
        if (ret != IM_OK) {
            im_uart_tx_complete(dev, ret);
            return;
        }
        dev->tx_position++;
    }

    ret = hal_uart_status_get(&dev->hal_handle, &status);
    if (ret != IM_OK) {
        im_uart_tx_complete(dev, ret);
    } else if ((status & (uint32_t)HAL_UART_STATUS_TX_IDLE) != 0U) {
        im_uart_tx_complete(dev, IM_OK);
    }
}

static void im_uart_rx_service(im_uart_t *dev)
{
    uint8_t data;
    error_code_t ret;

    while (dev->rx_position < dev->rx_length) {
        ret = hal_uart_fifo_read(&dev->hal_handle, &data);
        if (ret == IM_ERR_NOT_READY) {
            return;
        }
        if (ret != IM_OK) {
            im_uart_rx_complete(dev, ret, IM_UART_EVENT_LINE_ERROR);
            return;
        }
        dev->rx_buffer[dev->rx_position++] = data;
    }

    im_uart_rx_complete(dev, IM_OK, IM_UART_EVENT_RX_DONE);
}

static void im_uart_hal_callback(hal_uart_handle_t *handle,
                                 hal_uart_irq_source_t source,
                                 uint32_t status,
                                 void *user_data)
{
    im_uart_t *dev = (im_uart_t *)user_data;

    (void)handle;
    if (dev == NULL) {
        return;
    }

    if (source == HAL_UART_IRQ_TX_READY) {
        im_uart_tx_service(dev);
    } else if ((source == HAL_UART_IRQ_RX_READY) ||
               (source == HAL_UART_IRQ_RX_TIMEOUT)) {
        im_uart_rx_service(dev);
    } else if (source == HAL_UART_IRQ_LINE_STATUS) {
        if (dev->rx_busy) {
            im_uart_rx_complete(dev, IM_ERR_IO, IM_UART_EVENT_LINE_ERROR);
        } else {
            im_uart_event_emit(dev, IM_UART_EVENT_LINE_ERROR, (error_code_t)status);
        }
    }
}

static void im_uart_irq_entry(uint32_t irq_id, void *user_ctx)
{
    im_uart_t *dev = (im_uart_t *)user_ctx;

    (void)irq_id;
    if ((dev != NULL) && dev->hal_handle.is_initialized) {
        hal_uart_irq_handler(&dev->hal_handle);
    }
}

static void im_uart_irq_close(im_uart_t *dev)
{
    if (dev->irq_enabled) {
        (void)sys_irq_disable(dev->config.irq_id);
        dev->irq_enabled = false;
    }
    if (dev->irq_registered) {
        (void)sys_irq_release(dev->config.irq_id);
        dev->irq_registered = false;
    }
}

static error_code_t im_uart_irq_open(im_uart_t *dev)
{
    const char *name;
    error_code_t ret;

    if ((dev->config.tx_mode != IM_UART_TRANSFER_IRQ) &&
        (dev->config.rx_mode != IM_UART_TRANSFER_IRQ)) {
        return IM_OK;
    }
    if (dev->config.irq_id == 0U) {
        ret = hal_uart_irq_id_get(&dev->hal_handle, &dev->config.irq_id);
        if (ret != IM_OK) {
            return ret;
        }
    }

    name = (dev->config.irq_name != NULL) ? dev->config.irq_name : IM_UART_DEFAULT_IRQ_NAME;
    ret = sys_irq_request(dev->config.irq_id, im_uart_irq_entry, name, dev);
    if (ret != IM_OK) {
        return ret;
    }
    dev->irq_registered = true;
    ret = sys_irq_enable(dev->config.irq_id);
    if (ret != IM_OK) {
        im_uart_irq_close(dev);
        return ret;
    }
    dev->irq_enabled = true;
    return IM_OK;
}

static bool im_uart_timeout_expired(uint32_t start_ms, uint32_t timeout_ms)
{
    if (timeout_ms == IM_UART_TIMEOUT_FOREVER) {
        return false;
    }

    return (sys_time_get_ms() - start_ms) >= timeout_ms;
}

static error_code_t im_uart_wait_tx_idle(im_uart_t *dev, uint32_t timeout_ms)
{
    uint32_t start_ms = sys_time_get_ms();
    uint32_t status;
    error_code_t ret;

    while (true) {
        ret = hal_uart_status_get(&dev->hal_handle, &status);
        if (ret != IM_OK) {
            return ret;
        }
        if ((status & (uint32_t)HAL_UART_STATUS_TX_IDLE) != 0U) {
            return IM_OK;
        }
        if (im_uart_timeout_expired(start_ms, timeout_ms)) {
            return IM_ERR_TIMEOUT;
        }
    }
}

static error_code_t im_uart_write_poll(im_uart_t *dev,
                                       const uint8_t *data,
                                       size_t data_len,
                                       uint32_t timeout_ms)
{
    uint32_t start_ms;
    size_t position = 0U;
    error_code_t ret;

    start_ms = sys_time_get_ms();
    while (position < data_len) {
        ret = hal_uart_fifo_write(&dev->hal_handle, data[position]);
        if (ret == IM_OK) {
            position++;
            continue;
        }
        if (ret != IM_ERR_BUSY) {
            return ret;
        }
        if (im_uart_timeout_expired(start_ms, timeout_ms)) {
            return IM_ERR_TIMEOUT;
        }
    }

    return im_uart_wait_tx_idle(dev, timeout_ms);
}

static error_code_t im_uart_read_poll(im_uart_t *dev,
                                      uint8_t *data,
                                      size_t data_len,
                                      uint32_t timeout_ms,
                                      size_t *received_len_out)
{
    uint32_t start_ms;
    size_t position = 0U;
    error_code_t ret;

    start_ms = sys_time_get_ms();
    while (position < data_len) {
        ret = hal_uart_fifo_read(&dev->hal_handle, &data[position]);
        if (ret == IM_OK) {
            position++;
            continue;
        }
        if (ret != IM_ERR_NOT_READY) {
            if (received_len_out != NULL) {
                *received_len_out = position;
            }
            return ret;
        }
        if (im_uart_timeout_expired(start_ms, timeout_ms)) {
            if (received_len_out != NULL) {
                *received_len_out = position;
            }
            return IM_ERR_TIMEOUT;
        }
    }

    if (received_len_out != NULL) {
        *received_len_out = position;
    }
    return IM_OK;
}

void im_uart_config_struct_init(im_uart_config_t *config)
{
    if (config == NULL) {
        return;
    }

    (void)memset(config, 0, sizeof(*config));
    hal_uart_config_struct_init(&config->hal_config);
    config->tx_mode = IM_UART_TRANSFER_POLLING;
    config->rx_mode = IM_UART_TRANSFER_POLLING;
    config->timeout_ms = IM_UART_DEFAULT_TIMEOUT_MS;
}

error_code_t im_uart_init(im_uart_t *dev, const im_uart_config_t *config)
{
    error_code_t ret;

    if ((dev == NULL) || (config == NULL) ||
        (config->tx_mode > IM_UART_TRANSFER_IRQ) ||
        (config->rx_mode > IM_UART_TRANSFER_IRQ)) {
        return IM_ERR_INVALID_PARAM;
    }

    (void)memset(dev, 0, sizeof(*dev));
    dev->config = *config;
    dev->state = IM_UART_STATE_RESET;
    dev->last_status = IM_ERR_NOT_READY;
    os_thread_waiter_init(&dev->tx_waiter);
    os_thread_waiter_init(&dev->rx_waiter);

    ret = hal_uart_init(&dev->hal_handle, &dev->config.hal_config);
    if (ret != IM_OK) {
        dev->last_status = ret;
        return ret;
    }
    ret = hal_uart_callback_register(&dev->hal_handle, im_uart_hal_callback, dev);
    if (ret != IM_OK) {
        (void)hal_uart_deinit(&dev->hal_handle);
        dev->last_status = ret;
        return ret;
    }
    ret = im_uart_irq_open(dev);
    if (ret != IM_OK) {
        (void)hal_uart_deinit(&dev->hal_handle);
        dev->last_status = ret;
        return ret;
    }
    ret = hal_uart_enable(&dev->hal_handle);
    if (ret != IM_OK) {
        im_uart_irq_close(dev);
        (void)hal_uart_deinit(&dev->hal_handle);
        dev->last_status = ret;
        return ret;
    }

    dev->state = IM_UART_STATE_READY;
    dev->last_status = IM_OK;
    return IM_OK;
}

error_code_t im_uart_deinit(im_uart_t *dev)
{
    if ((dev == NULL) || !dev->hal_handle.is_initialized) {
        return IM_ERR_INVALID_PARAM;
    }

    im_uart_irq_close(dev);
    (void)im_uart_rx_stream_stop(dev);
    dev->tx_busy = false;
    dev->rx_busy = false;
    (void)hal_uart_deinit(&dev->hal_handle);
    dev->state = IM_UART_STATE_RESET;
    dev->last_status = IM_OK;
    return IM_OK;
}

static error_code_t im_uart_tx_start(im_uart_t *dev, const uint8_t *data, size_t data_len)
{
    uintptr_t irq_state;
    error_code_t ret;

    if ((dev == NULL) || (data == NULL) || (data_len == 0U) ||
        !dev->hal_handle.is_initialized) {
        return IM_ERR_INVALID_PARAM;
    }
    if (dev->config.tx_mode == IM_UART_TRANSFER_POLLING) {
        ret = im_uart_write_poll(dev, data, data_len,
                                 im_uart_effective_timeout(dev->config.timeout_ms));
        dev->last_status = ret;
        dev->state = (ret == IM_OK) ? IM_UART_STATE_READY : IM_UART_STATE_ERROR;
        if (ret == IM_OK) {
            im_uart_event_emit(dev, IM_UART_EVENT_TX_DONE, ret);
        }
        return ret;
    }

    irq_state = v1_cpu_irq_save();
    if (dev->tx_busy) {
        v1_cpu_irq_restore(irq_state);
        return IM_ERR_BUSY;
    }
    dev->tx_busy = true;
    dev->tx_buffer = data;
    dev->tx_length = data_len;
    dev->tx_position = 0U;
    dev->tx_status = IM_ERR_NOT_READY;
    os_thread_waiter_init(&dev->tx_waiter);
    im_uart_state_update(dev);
    v1_cpu_irq_restore(irq_state);

    im_uart_tx_service(dev);
    if (dev->tx_busy) {
        ret = im_uart_irq_mask_update(dev, (uint32_t)HAL_UART_IRQ_TX_READY, true);
        if (ret != IM_OK) {
            im_uart_tx_complete(dev, ret);
            return ret;
        }
    }
    return IM_OK;
}

static error_code_t im_uart_tx_wait(im_uart_t *dev, uint32_t timeout_ms)
{
    uint32_t status;
    error_code_t ret;

    if ((dev == NULL) || !dev->hal_handle.is_initialized) {
        return IM_ERR_INVALID_PARAM;
    }
    timeout_ms = im_uart_effective_timeout(timeout_ms);
    if (dev->tx_busy && (os_thread_waiter_wait_timeout(&dev->tx_waiter, timeout_ms) != 0)) {
        ret = hal_uart_status_get(&dev->hal_handle, &status);
        if ((ret == IM_OK) && (dev->tx_position == dev->tx_length) &&
            ((status & (uint32_t)HAL_UART_STATUS_TX_IDLE) != 0U)) {
            im_uart_tx_complete(dev, IM_OK);
        } else {
            im_uart_tx_complete(dev, IM_ERR_TIMEOUT);
            return IM_ERR_TIMEOUT;
        }
    }
    ret = dev->tx_status;
    if (ret != IM_OK) {
        return ret;
    }
    return im_uart_wait_tx_idle(dev, timeout_ms);
}

error_code_t im_uart_send_timeout(im_uart_t *dev,
                                  const uint8_t *data,
                                  size_t data_len,
                                  uint32_t timeout_ms)
{
    error_code_t ret;

    if ((dev == NULL) || (data == NULL) || (data_len == 0U)) {
        return IM_ERR_INVALID_PARAM;
    }
    timeout_ms = im_uart_timeout_resolve(dev, timeout_ms);
    if (dev->config.tx_mode == IM_UART_TRANSFER_POLLING) {
        ret = im_uart_write_poll(dev, data, data_len, timeout_ms);
        dev->last_status = ret;
        dev->state = (ret == IM_OK) ? IM_UART_STATE_READY : IM_UART_STATE_ERROR;
        if (ret == IM_OK) {
            im_uart_event_emit(dev, IM_UART_EVENT_TX_DONE, ret);
        }
        return ret;
    }

    ret = im_uart_tx_start(dev, data, data_len);
    return (ret == IM_OK) ? im_uart_tx_wait(dev, timeout_ms) : ret;
}

error_code_t im_uart_send(im_uart_t *dev, const uint8_t *data, size_t data_len)
{
    return im_uart_send_timeout(dev, data, data_len, IM_UART_TIMEOUT_FOREVER);
}

static error_code_t im_uart_rx_start(im_uart_t *dev, uint8_t *data, size_t data_len)
{
    uintptr_t irq_state;
    size_t received_len;
    error_code_t ret;

    if ((dev == NULL) || (data == NULL) || (data_len == 0U) ||
        !dev->hal_handle.is_initialized) {
        return IM_ERR_INVALID_PARAM;
    }
    if (dev->rx_dma_opened) {
        return IM_ERR_BUSY;
    }
    if (dev->config.rx_mode == IM_UART_TRANSFER_POLLING) {
        ret = im_uart_read_poll(dev, data, data_len,
                                im_uart_effective_timeout(dev->config.timeout_ms), &received_len);
        dev->last_status = ret;
        dev->state = (ret == IM_OK) ? IM_UART_STATE_READY : IM_UART_STATE_ERROR;
        if (ret == IM_OK) {
            im_uart_event_emit(dev, IM_UART_EVENT_RX_DONE, ret);
        }
        return ret;
    }

    irq_state = v1_cpu_irq_save();
    if (dev->rx_busy) {
        v1_cpu_irq_restore(irq_state);
        return IM_ERR_BUSY;
    }
    dev->rx_busy = true;
    dev->rx_buffer = data;
    dev->rx_length = data_len;
    dev->rx_position = 0U;
    dev->rx_status = IM_ERR_NOT_READY;
    os_thread_waiter_init(&dev->rx_waiter);
    im_uart_state_update(dev);
    v1_cpu_irq_restore(irq_state);

    im_uart_rx_service(dev);
    if (dev->rx_busy) {
        ret = im_uart_irq_mask_update(dev, (uint32_t)HAL_UART_IRQ_RX_READY |
                                      (uint32_t)HAL_UART_IRQ_RX_TIMEOUT |
                                      (uint32_t)HAL_UART_IRQ_LINE_STATUS, true);
        if (ret != IM_OK) {
            im_uart_rx_complete(dev, ret, IM_UART_EVENT_LINE_ERROR);
            return ret;
        }
    }
    return IM_OK;
}

static error_code_t im_uart_rx_wait(im_uart_t *dev, uint32_t timeout_ms)
{
    if ((dev == NULL) || !dev->hal_handle.is_initialized) {
        return IM_ERR_INVALID_PARAM;
    }
    timeout_ms = im_uart_effective_timeout(timeout_ms);
    if (dev->rx_busy && (os_thread_waiter_wait_timeout(&dev->rx_waiter, timeout_ms) != 0)) {
        im_uart_rx_complete(dev, IM_ERR_TIMEOUT, IM_UART_EVENT_RX_TIMEOUT);
    }
    return dev->rx_status;
}

error_code_t im_uart_receive_timeout(im_uart_t *dev,
                                     uint8_t *data,
                                     size_t data_len,
                                     uint32_t timeout_ms)
{
    error_code_t ret;

    if ((dev == NULL) || (data == NULL) || (data_len == 0U)) {
        return IM_ERR_INVALID_PARAM;
    }
    timeout_ms = im_uart_timeout_resolve(dev, timeout_ms);
    if (dev->config.rx_mode == IM_UART_TRANSFER_POLLING) {
        ret = im_uart_read_poll(dev, data, data_len, timeout_ms, NULL);
        dev->last_status = ret;
        dev->state = (ret == IM_OK) ? IM_UART_STATE_READY : IM_UART_STATE_ERROR;
        if (ret == IM_OK) {
            im_uart_event_emit(dev, IM_UART_EVENT_RX_DONE, ret);
        }
        return ret;
    }

    ret = im_uart_rx_start(dev, data, data_len);
    return (ret == IM_OK) ? im_uart_rx_wait(dev, timeout_ms) : ret;
}

error_code_t im_uart_receive(im_uart_t *dev, uint8_t *data, size_t data_len)
{
    return im_uart_receive_timeout(dev, data, data_len, IM_UART_TIMEOUT_FOREVER);
}

uint8_t im_uart_get_char_timeout(im_uart_t *dev, uint32_t timeout_ms)
{
    uint8_t data = 0U;

    (void)im_uart_receive_timeout(dev, &data, 1U, timeout_ms);
    return data;
}

uint8_t im_uart_get_char(im_uart_t *dev)
{
    return im_uart_get_char_timeout(dev, IM_UART_TIMEOUT_FOREVER);
}

error_code_t im_uart_rx_fifo_count_get(im_uart_t *dev, size_t *count_out)
{
    hal_uart_fifo_level_t level;
    error_code_t ret;

    if ((dev == NULL) || (count_out == NULL) || !dev->hal_handle.is_initialized) {
        return IM_ERR_INVALID_PARAM;
    }

    ret = hal_uart_fifo_level_get(&dev->hal_handle, &level);
    if (ret == IM_OK) {
        *count_out = level.rx_count;
    }
    return ret;
}

error_code_t im_uart_rx_stream_start(im_uart_t *dev, const im_uart_rx_stream_config_t *config)
{
    hal_dma_config_t dma_config;
    hal_dma_request_t request;
    uintptr_t address;
    error_code_t ret;

    if ((dev == NULL) || (config == NULL) || (config->buffer == NULL) ||
        (config->buffer_size < IM_UART_RX_DMA_MIN_BUFFER_SIZE) ||
        (((uintptr_t)config->buffer % IM_UART_RX_DMA_BUFFER_ALIGN) != 0U) ||
        ((config->buffer_size % IM_UART_RX_DMA_BUFFER_ALIGN) != 0U) ||
        dev->rx_dma_opened || dev->rx_busy) {
        return IM_ERR_INVALID_PARAM;
    }

    ret = hal_uart_rx_dma_request_get(&dev->hal_handle, &request);
    if (ret != IM_OK) {
        return ret;
    }
    ret = hal_uart_rx_dma_address_get(&dev->hal_handle, &address);
    if (ret != IM_OK) {
        return ret;
    }

    (void)memset(&dma_config, 0, sizeof(dma_config));
    dma_config.request = request;
    dma_config.bus_width = HAL_DMA_BUS_WIDTH_8BIT;
    dma_config.unit_size = 1U;
    dma_config.descriptor = dev->rx_dma_descriptor;
    dma_config.descriptor_capacity = 1U;
    ret = hal_dma_open(&dev->rx_dma, &dma_config);
    if (ret != IM_OK) {
        return ret;
    }
    if (config->manage_cache) {
        sys_cache_data_clean_invalidate_by_addr(config->buffer, config->buffer_size);
    }
    ret = hal_dma_start_cyclic(&dev->rx_dma, (void *)address, config->buffer,
                               (uint32_t)config->buffer_size, 1U);
    if (ret != IM_OK) {
        (void)hal_dma_close(&dev->rx_dma);
        return ret;
    }
    ret = hal_uart_rx_dma_config(&dev->hal_handle, true);
    if (ret != IM_OK) {
        (void)hal_dma_stop(&dev->rx_dma);
        (void)hal_dma_close(&dev->rx_dma);
        return ret;
    }

    dev->rx_dma_buffer = config->buffer;
    dev->rx_dma_buffer_size = config->buffer_size;
    dev->rx_dma_start_phys = im_mmio_virt_to_phys(config->buffer);
    dev->rx_dma_old_phys = dev->rx_dma_start_phys;
    dev->rx_dma_manage_cache = config->manage_cache;
    dev->rx_dma_opened = true;
    return IM_OK;
}

error_code_t im_uart_rx_stream_read(im_uart_t *dev,
                                    uint8_t *data,
                                    size_t data_len,
                                    size_t *read_len_out)
{
    uintptr_t now_phys;
    size_t pending;
    size_t first;
    error_code_t ret;

    if ((dev == NULL) || (data == NULL) || (read_len_out == NULL) || !dev->rx_dma_opened) {
        return IM_ERR_INVALID_PARAM;
    }
    *read_len_out = 0U;
    ret = hal_dma_get_dst_addr(&dev->rx_dma, &now_phys);
    if (ret != IM_OK) {
        return ret;
    }
    pending = (now_phys >= dev->rx_dma_old_phys) ?
              (size_t)(now_phys - dev->rx_dma_old_phys) :
              dev->rx_dma_buffer_size - (size_t)(dev->rx_dma_old_phys - now_phys);
    if (pending > data_len) {
        pending = data_len;
    }
    first = pending;
    if ((size_t)(dev->rx_dma_start_phys + dev->rx_dma_buffer_size - dev->rx_dma_old_phys) < first) {
        first = (size_t)(dev->rx_dma_start_phys + dev->rx_dma_buffer_size - dev->rx_dma_old_phys);
    }
    if (first != 0U) {
        size_t offset = (size_t)(dev->rx_dma_old_phys - dev->rx_dma_start_phys);

        if (dev->rx_dma_manage_cache) {
            sys_cache_data_invalidate_by_addr(&dev->rx_dma_buffer[offset], first);
        }
        (void)memcpy(data, &dev->rx_dma_buffer[offset], first);
    }
    if (first < pending) {
        size_t second = pending - first;

        if (dev->rx_dma_manage_cache) {
            sys_cache_data_invalidate_by_addr(dev->rx_dma_buffer, second);
        }
        (void)memcpy(&data[first], dev->rx_dma_buffer, second);
    }
    dev->rx_dma_old_phys = dev->rx_dma_start_phys +
        ((dev->rx_dma_old_phys - dev->rx_dma_start_phys + pending) % dev->rx_dma_buffer_size);
    *read_len_out = pending;
    return IM_OK;
}

error_code_t im_uart_rx_stream_stop(im_uart_t *dev)
{
    error_code_t ret;

    if ((dev == NULL) || !dev->rx_dma_opened) {
        return IM_OK;
    }

    ret = hal_uart_rx_dma_config(&dev->hal_handle, false);
    (void)hal_dma_stop(&dev->rx_dma);
    (void)hal_dma_close(&dev->rx_dma);
    dev->rx_dma_opened = false;
    dev->rx_dma_buffer = NULL;
    dev->rx_dma_buffer_size = 0U;
    return ret;
}

im_uart_state_t im_uart_get_state(const im_uart_t *dev)
{
    return (dev == NULL) ? IM_UART_STATE_RESET : dev->state;
}

error_code_t im_uart_get_last_status(const im_uart_t *dev)
{
    return (dev == NULL) ? IM_ERR_INVALID_PARAM : dev->last_status;
}
