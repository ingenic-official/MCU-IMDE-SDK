#include "im_sfc.h"

#include <string.h>

#include "hal_cpm.h"
#include "im_cache.h"
#include "im_check.h"
#include "im_config.h"
#include "im_irq.h"
#include "im_log.h"
#include "im_mmio.h"
#include "im_time.h"
#include "im_types.h"
#include "im_utils.h"
#include "os/os.h"

#define IM_SFC_FIFO_THRESHOLD_WORDS (32U)

/** One hardware SFC DMA descriptor entry owned by the middleware. */
struct im_sfc_dma_descriptor {
    uint32_t next_descriptor_address; /**< Physical address of the next descriptor; zero terminates the chain. */
    uint32_t memory_address;          /**< Physical address of the data buffer for this descriptor. */
    uint32_t transfer_length;         /**< Number of data bytes moved by this descriptor. */
    uint32_t link;                    /**< Zero marks the last descriptor in the chain. */
};

/* Buffer and segment rules shared by both command engines. */
static bool im_sfc_transfer_buffers_are_valid(const im_sfc_data_buffers_t *buffers,
                                              hal_sfc_direction_t direction,
                                              bool data_phase_enabled,
                                              const hal_sfc_data_transfer_config_t *data_transfer)
{
    uint32_t segment;

    if (data_transfer->dma.descriptor_enabled) {
        if (!data_phase_enabled ||
            (data_transfer->operation_mode != HAL_SFC_OPERATION_DMA) ||
            (buffers->dma_segments == NULL) ||
            (buffers->dma_segment_count == 0U) ||
            (buffers->dma_segment_count > IM_SFC_DMA_SEGMENT_MAX) ||
            (buffers->tx_buffer != NULL) || (buffers->rx_buffer != NULL)) {
            return false;
        }
        for (segment = 0U; segment < buffers->dma_segment_count; segment++) {
            if ((buffers->dma_segments[segment].buffer == NULL) ||
                (buffers->dma_segments[segment].length == 0U)) {
                return false;
            }
        }

        return true;
    }

    if ((buffers->dma_segments != NULL) ||
        (buffers->dma_segment_count != 0U)) {
        return false;
    }

    if (!data_phase_enabled) {
        return (data_transfer->transfer_length == 0U) &&
               (buffers->tx_buffer == NULL) && (buffers->rx_buffer == NULL);
    }
    if (data_transfer->transfer_length == 0U) {
        return false;
    }

    if (direction == HAL_SFC_DIRECTION_READ) {
        return (buffers->tx_buffer == NULL) && (buffers->rx_buffer != NULL);
    }

    return (buffers->tx_buffer != NULL) && (buffers->rx_buffer == NULL);
}

/* The caller leaves the raw DMA operands zero; DMA needs a data phase. */
static bool im_sfc_cdt_transfer_is_valid(const im_sfc_cdt_transfer_t *transfer)
{
    const hal_sfc_cdt_execution_config_t *execution = &transfer->execution;

    if ((execution->command_index > HAL_SFC_CDT_COMMAND_INDEX_MAX) ||
        (execution->direction < HAL_SFC_DIRECTION_READ) ||
        (execution->direction > HAL_SFC_DIRECTION_WRITE) ||
        (execution->data_transfer.operation_mode < HAL_SFC_OPERATION_CPU) ||
        (execution->data_transfer.operation_mode > HAL_SFC_OPERATION_DMA) ||
        (execution->data_transfer.dma.memory_address != 0U) ||
        (execution->data_transfer.dma.descriptor_address != 0U)) {
        return false;
    }

    if ((execution->data_transfer.operation_mode == HAL_SFC_OPERATION_DMA) &&
        !execution->data_enabled) {
        return false;
    }

    return im_sfc_transfer_buffers_are_valid(&transfer->buffers,
                                             execution->direction,
                                             execution->data_enabled,
                                             &execution->data_transfer);
}

/* The phase table is the HAL's subject, so the data-phase scan comes from it. */
static bool im_sfc_direct_transfer_is_valid(const im_sfc_direct_transfer_t *transfer)
{
    const hal_sfc_direct_transfer_config_t *execution = &transfer->execution;
    bool data_phase_enabled;

    if (!hal_sfc_phase_count_is_valid(execution->phase_count) ||
        (execution->direction < HAL_SFC_DIRECTION_READ) ||
        (execution->direction > HAL_SFC_DIRECTION_WRITE) ||
        (execution->data_transfer.operation_mode < HAL_SFC_OPERATION_CPU) ||
        (execution->data_transfer.operation_mode > HAL_SFC_OPERATION_DMA) ||
        (execution->data_transfer.dma.memory_address != 0U) ||
        (execution->data_transfer.dma.descriptor_address != 0U)) {
        return false;
    }

    data_phase_enabled = hal_sfc_direct_transfer_has_data(execution);
    if ((execution->data_transfer.operation_mode == HAL_SFC_OPERATION_DMA) &&
        !data_phase_enabled) {
        return false;
    }

    return im_sfc_transfer_buffers_are_valid(&transfer->buffers,
                                             execution->direction,
                                             data_phase_enabled,
                                             &execution->data_transfer);
}

static error_code_t im_sfc_dma_buffer_to_physical(const void *buffer,
                                                  uint32_t length,
                                                  uint32_t *physical_address_out)
{
    uintptr_t virtual_start;
    uintptr_t virtual_end;
    uintptr_t physical_start;
    uintptr_t physical_end;

    IM_PARAM_CHECK_RETURN(buffer != NULL, IM_ERR_INVALID_PARAM);
    IM_PARAM_CHECK_RETURN(length != 0U, IM_ERR_INVALID_PARAM);
    IM_PARAM_CHECK_RETURN(physical_address_out != NULL, IM_ERR_INVALID_PARAM);

    virtual_start = (uintptr_t)buffer;
    if (virtual_start > (UINTPTR_MAX - (uintptr_t)(length - 1U))) {
        return IM_ERR_INVALID_PARAM;
    }
    virtual_end = virtual_start + (uintptr_t)(length - 1U);
    physical_start = im_mmio_virt_to_phys(buffer);
    physical_end = im_mmio_virt_to_phys((const void *)virtual_end);
    if ((physical_end - physical_start) != (uintptr_t)(length - 1U)) {
        return IM_ERR_INVALID_PARAM;
    }

    *physical_address_out = (uint32_t)physical_start;

    return IM_OK;
}

/* Cache maintenance is line-granular: a caller buffer must own every line it
 * covers (start aligned, line-multiple length), while the bounce buffer owns its
 * whole allocation and needs the start check only. */
static bool im_sfc_dma_operand_is_aligned(const void *buffer)
{
    uintptr_t line_size = (uintptr_t)sys_cache_data_line_size_get();

    return (((uintptr_t)buffer % line_size) == 0U);
}

bool im_sfc_dma_buffer_alignment_is_valid(const void *buffer, uint32_t length)
{
    uintptr_t line_size = (uintptr_t)sys_cache_data_line_size_get();

    return im_sfc_dma_operand_is_aligned(buffer) &&
           (((uintptr_t)length % line_size) == 0U);
}

hal_sfc_operation_mode_t im_sfc_data_path_select(uint32_t length)
{
    return (length >= IM_SFC_DMA_MIN_LENGTH) ? HAL_SFC_OPERATION_DMA
                                             : HAL_SFC_OPERATION_CPU;
}

static error_code_t im_sfc_dma_descriptor_chain_prepare(im_sfc_t *sfc,
                                                        const im_sfc_dma_segment_t *segments,
                                                        uint32_t segment_count,
                                                        uint32_t *descriptor_address_out)
{
    error_code_t ret;
    uint32_t descriptor_base;
    uint32_t index;

    IM_PARAM_CHECK_RETURN(segments != NULL, IM_ERR_INVALID_PARAM);
    IM_PARAM_CHECK_RETURN((segment_count != 0U) &&
                          (segment_count <= IM_SFC_DMA_SEGMENT_MAX), IM_ERR_INVALID_PARAM);
    IM_PARAM_CHECK_RETURN(sfc->dma_descriptor != NULL, IM_ERR_INVALID_STATE);

    ret = im_sfc_dma_buffer_to_physical(sfc->dma_descriptor,
                                        segment_count * sizeof(*sfc->dma_descriptor),
                                        &descriptor_base);
    if (ret != IM_OK) {
        return ret;
    }

    for (index = 0U; index < segment_count; index++) {
        if (!im_sfc_dma_buffer_alignment_is_valid(segments[index].buffer,
                                                  segments[index].length)) {
            return IM_ERR_INVALID_PARAM;
        }
        ret = im_sfc_dma_buffer_to_physical(segments[index].buffer,
                                            segments[index].length,
                                            &sfc->dma_descriptor[index].memory_address);
        if (ret != IM_OK) {
            return ret;
        }
        sfc->dma_descriptor[index].transfer_length = segments[index].length;
        if (index < (segment_count - 1U)) {
            sfc->dma_descriptor[index].next_descriptor_address =
                descriptor_base + ((index + 1U) * sizeof(*sfc->dma_descriptor));
            sfc->dma_descriptor[index].link = 1U;
        } else {
            sfc->dma_descriptor[index].next_descriptor_address = 0U;
            sfc->dma_descriptor[index].link = 0U;
        }
    }

    sys_cache_data_clean_by_addr(sfc->dma_descriptor,
                                segment_count * sizeof(*sfc->dma_descriptor));
    *descriptor_address_out = descriptor_base;

    return IM_OK;
}

static void im_sfc_dma_cache_prepare(hal_sfc_direction_t direction,
                                     uint32_t transfer_length,
                                     const im_sfc_data_buffers_t *buffers)
{
    uint32_t index;

    if (buffers->dma_segment_count != 0U) {
        for (index = 0U; index < buffers->dma_segment_count; index++) {
            if (direction == HAL_SFC_DIRECTION_READ) {
                sys_cache_data_clean_invalidate_by_addr(buffers->dma_segments[index].buffer,
                                                       buffers->dma_segments[index].length);
            } else {
                sys_cache_data_clean_by_addr(buffers->dma_segments[index].buffer,
                                            buffers->dma_segments[index].length);
            }
        }

        return;
    }

    if (transfer_length == 0U) {
        return;
    }
    if (direction == HAL_SFC_DIRECTION_READ) {
        sys_cache_data_clean_invalidate_by_addr(buffers->rx_buffer, transfer_length);
    } else {
        sys_cache_data_clean_by_addr(buffers->tx_buffer, transfer_length);
    }
}

static void im_sfc_dma_cache_complete(hal_sfc_direction_t direction,
                                      uint32_t transfer_length,
                                      const im_sfc_data_buffers_t *buffers)
{
    uint32_t index;

    if (direction != HAL_SFC_DIRECTION_READ) {
        return;
    }

    if (buffers->dma_segment_count != 0U) {
        for (index = 0U; index < buffers->dma_segment_count; index++) {
            sys_cache_data_invalidate_by_addr(buffers->dma_segments[index].buffer,
                                             buffers->dma_segments[index].length);
        }

        return;
    }

    if (transfer_length == 0U) {
        return;
    }
    sys_cache_data_invalidate_by_addr(buffers->rx_buffer, transfer_length);
}

static error_code_t im_sfc_cpu_write_fifo(im_sfc_t *sfc)
{
    error_code_t ret;
    uint32_t fifo_count;
    uint32_t remaining;
    uint32_t word_count;
    uint32_t word;

    if ((sfc->transfer.operation_mode != HAL_SFC_OPERATION_CPU) ||
        (sfc->transfer.transferred_length > sfc->transfer.transfer_length)) {
        return IM_ERR_INVALID_STATE;
    }
    if ((sfc->transfer.transfer_length == 0U) || (sfc->transfer.tx_buffer == NULL)) {
        return IM_ERR_HARDWARE;
    }

    remaining = sfc->transfer.transfer_length - sfc->transfer.transferred_length;
    if (remaining == 0U) {
        return IM_OK;
    }

    ret = hal_sfc_get_fifo_word_count(&sfc->hal_handle, &fifo_count);
    if (ret != IM_OK) {
        return ret;
    }
    if (fifo_count > (HAL_SFC_FIFO_DEPTH_WORDS - IM_SFC_FIFO_THRESHOLD_WORDS)) {
        return IM_ERR_HARDWARE;
    }

    word_count = (remaining / sizeof(uint32_t)) +
                 ((remaining % sizeof(uint32_t)) != 0U);
    if (word_count > IM_SFC_FIFO_THRESHOLD_WORDS) {
        word_count = IM_SFC_FIFO_THRESHOLD_WORDS;
    }

    for (word = 0U; word < word_count; word++) {
        uint32_t data = 0U;
        uint32_t bytes = remaining;

        if (bytes > sizeof(data)) {
            bytes = sizeof(data);
        }
        memcpy(&data, &sfc->transfer.tx_buffer[sfc->transfer.transferred_length], bytes);
        ret = hal_sfc_data_write(&sfc->hal_handle, data);
        if (ret != IM_OK) {
            return ret;
        }
        sfc->transfer.transferred_length += bytes;
        remaining -= bytes;
    }

    return IM_OK;
}

static error_code_t im_sfc_cpu_read_fifo(im_sfc_t *sfc)
{
    uint8_t *dst;
    error_code_t ret;
    uint32_t fifo_count;
    uint32_t remaining;
    uint32_t word_count;
    uint32_t full_words;
    uint32_t tail_bytes;
    uint32_t word;

    if ((sfc->transfer.operation_mode != HAL_SFC_OPERATION_CPU) ||
        (sfc->transfer.transferred_length > sfc->transfer.transfer_length)) {
        return IM_ERR_INVALID_STATE;
    }
    if ((sfc->transfer.transfer_length == 0U) || (sfc->transfer.rx_buffer == NULL)) {
        return IM_ERR_HARDWARE;
    }

    remaining = sfc->transfer.transfer_length - sfc->transfer.transferred_length;
    if (remaining == 0U) {
        return IM_OK;
    }

    ret = hal_sfc_get_fifo_word_count(&sfc->hal_handle, &fifo_count);
    if (ret != IM_OK) {
        return ret;
    }
    if (fifo_count > HAL_SFC_FIFO_DEPTH_WORDS) {
        return IM_ERR_HARDWARE;
    }

    word_count = (remaining / sizeof(uint32_t)) + ((remaining % sizeof(uint32_t)) != 0U);
    if (word_count > IM_SFC_FIFO_THRESHOLD_WORDS) {
        word_count = IM_SFC_FIFO_THRESHOLD_WORDS;
    }
    if (fifo_count < word_count) {
        return IM_ERR_HARDWARE;
    }

    /* Pull whole FIFO words straight into the destination buffer; only the
     * trailing 1..3 bytes and unaligned buffers need a byte copy. The FIFO never
     * stays half-full, so the request rate - not the SFC - sets the throughput
     * of this data path. */
    dst = &sfc->transfer.rx_buffer[sfc->transfer.transferred_length];

    full_words = remaining / sizeof(uint32_t);
    if (full_words > word_count) {
        full_words = word_count;
    }
    if (full_words == word_count) {
        /* The whole request is consumed by whole words; any leftover bytes wait
         * for the next request. */
        tail_bytes = 0U;
    } else {
        tail_bytes = remaining % sizeof(uint32_t);
    }

    if ((full_words != 0U) &&
        ((((uintptr_t)dst) % sizeof(uint32_t)) == 0U)) {
        /* One HAL burst call drains the whole request: the handle is validated
         * once instead of once per word. */
        ret = hal_sfc_data_read_burst(&sfc->hal_handle, (uint32_t *)(void *)dst, full_words);
        if (ret != IM_OK) {
            return ret;
        }
    } else if (full_words != 0U) {
        /* Unaligned destination: word-by-word, byte copy only. */
        for (word = 0U; word < full_words; word++) {
            uint32_t data;

            ret = hal_sfc_data_read(&sfc->hal_handle, &data);
            if (ret != IM_OK) {
                return ret;
            }

            memcpy(&dst[word * sizeof(uint32_t)], &data, sizeof(uint32_t));
        }
    }

    if (tail_bytes != 0U) {
        uint32_t data;

        ret = hal_sfc_data_read(&sfc->hal_handle, &data);
        if (ret != IM_OK) {
            return ret;
        }

        memcpy(&dst[full_words * sizeof(uint32_t)], &data, tail_bytes);
    }

    sfc->transfer.transferred_length += (full_words * sizeof(uint32_t)) + tail_bytes;

    return IM_OK;
}

static void im_sfc_receive_request_callback(hal_sfc_handle_t *hsfc)
{
    im_sfc_t *sfc = (im_sfc_t *)hsfc->user_data;
    error_code_t ret;

    if (sfc->state != IM_SFC_STATE_WORKING) {
        (void)hal_sfc_set_interrupt_mask(hsfc, HAL_SFC_INTERRUPT_ALL);
        (void)hal_sfc_trigger_fifo_flush(hsfc);
        return;
    }

    ret = im_sfc_cpu_read_fifo(sfc);
    if (ret != IM_OK) {
        sfc->transfer.result = ret;
        (void)hal_sfc_set_interrupt_mask(hsfc, HAL_SFC_INTERRUPT_ALL);
        os_thread_waiter_wakeup(&sfc->waiter);
        return;
    }

    if (sfc->transfer.transferred_length == sfc->transfer.transfer_length) {
        (void)hal_sfc_interrupt_mask(hsfc, HAL_SFC_INTERRUPT_RECE_REQ);
    }
}

static void im_sfc_transmit_request_callback(hal_sfc_handle_t *hsfc)
{
    im_sfc_t *sfc = (im_sfc_t *)hsfc->user_data;
    error_code_t ret;

    if (sfc->state != IM_SFC_STATE_WORKING) {
        (void)hal_sfc_set_interrupt_mask(hsfc, HAL_SFC_INTERRUPT_ALL);
        (void)hal_sfc_trigger_fifo_flush(hsfc);
        return;
    }

    ret = im_sfc_cpu_write_fifo(sfc);
    if (ret != IM_OK) {
        sfc->transfer.result = ret;
        (void)hal_sfc_set_interrupt_mask(hsfc, HAL_SFC_INTERRUPT_ALL);
        os_thread_waiter_wakeup(&sfc->waiter);
        return;
    }

    if (sfc->transfer.transferred_length == sfc->transfer.transfer_length) {
        (void)hal_sfc_interrupt_mask(hsfc, HAL_SFC_INTERRUPT_TRAN_REQ);
    }
}

static void im_sfc_over_callback(hal_sfc_handle_t *hsfc)
{
    im_sfc_t *sfc = (im_sfc_t *)hsfc->user_data;

    if (sfc->state != IM_SFC_STATE_WORKING) {
        (void)hal_sfc_trigger_fifo_flush(hsfc);
        return;
    }

    sfc->transfer.error_status |= HAL_SFC_STATUS_OVER;
    sfc->transfer.result = IM_ERR_HARDWARE;
    os_thread_waiter_wakeup(&sfc->waiter);
}

static void im_sfc_under_callback(hal_sfc_handle_t *hsfc)
{
    im_sfc_t *sfc = (im_sfc_t *)hsfc->user_data;

    if (sfc->state != IM_SFC_STATE_WORKING) {
        (void)hal_sfc_trigger_fifo_flush(hsfc);
        return;
    }

    sfc->transfer.error_status |= HAL_SFC_STATUS_UNDER;
    sfc->transfer.result = IM_ERR_HARDWARE;
    os_thread_waiter_wakeup(&sfc->waiter);
}

static void im_sfc_end_callback(hal_sfc_handle_t *hsfc)
{
    im_sfc_t *sfc = (im_sfc_t *)hsfc->user_data;

    if (sfc->state != IM_SFC_STATE_WORKING) {
        return;
    }

    sfc->transfer.result = IM_OK;
    os_thread_waiter_wakeup(&sfc->waiter);
}

static error_code_t im_sfc_poll_transfer(im_sfc_t *sfc, uint32_t timeout_ms)
{
    uint32_t pending_status;
    uint32_t start_ms = sys_time_get_ms();
    error_code_t ret;

    for (;;) {
        ret = hal_sfc_get_pending_status(&sfc->hal_handle, &pending_status);
        if (ret != IM_OK) {
            return ret;
        }

        if (((pending_status & HAL_SFC_STATUS_RECE_REQ) != 0U) &&
            (sfc->transfer.transferred_length < sfc->transfer.transfer_length)) {
            ret = hal_sfc_clear_status(&sfc->hal_handle, HAL_SFC_STATUS_RECE_REQ);
            if (ret != IM_OK) {
                return ret;
            }
            ret = im_sfc_cpu_read_fifo(sfc);
            if (ret != IM_OK) {
                return ret;
            }
        } else if (((pending_status & HAL_SFC_STATUS_TRAN_REQ) != 0U) &&
                   (sfc->transfer.transferred_length < sfc->transfer.transfer_length)) {
            ret = hal_sfc_clear_status(&sfc->hal_handle, HAL_SFC_STATUS_TRAN_REQ);
            if (ret != IM_OK) {
                return ret;
            }
            ret = im_sfc_cpu_write_fifo(sfc);
            if (ret != IM_OK) {
                return ret;
            }
        } else if ((pending_status & HAL_SFC_STATUS_OVER) != 0U) {
            sfc->transfer.error_status |= HAL_SFC_STATUS_OVER;
            return IM_ERR_HARDWARE;
        } else if ((pending_status & HAL_SFC_STATUS_UNDER) != 0U) {
            sfc->transfer.error_status |= HAL_SFC_STATUS_UNDER;
            return IM_ERR_HARDWARE;
        } else if ((pending_status & HAL_SFC_STATUS_END) != 0U) {
            return IM_OK;
        }

        if ((sys_time_get_ms() - start_ms) >= timeout_ms) {
            return IM_ERR_TIMEOUT;
        }
    }
}

static bool im_sfc_transfer_use_irq(const im_sfc_t *sfc)
{
    return sfc->config.use_irq && sfc->irq_registered &&
           (os_is_running() != 0) && (os_in_handler_mode() == 0);
}

error_code_t im_sfc_config_default(im_sfc_config_t *config_out)
{
    IM_PARAM_CHECK(config_out != NULL);

    config_out->device_config.status_endian = HAL_SFC_ENDIAN_LSB_FIRST;
    config_out->device_config.sample_delay = IM_SFC_DEFAULT_SAMPLE_DELAY;
    config_out->device_config.command_type = HAL_SFC_COMMAND_1BYTE;
    config_out->device_config.status_type = HAL_SFC_STATUS_TYPE_1BYTE;
    config_out->device_config.ce_hold_time = HAL_SFC_CE_0P5_CYCLE;
    config_out->device_config.ce_setup_time = HAL_SFC_CE_0P5_CYCLE;
    config_out->device_config.ce_deselect_interval = HAL_SFC_CE_5_CYCLES;
    config_out->device_config.sample_on_even_edge = false;
    config_out->device_config.clock_active_low = false;
    config_out->device_config.ce_inactive_level = HAL_SFC_LEVEL_HIGH;
    config_out->device_config.hold_inactive_level = HAL_SFC_LEVEL_HIGH;
    config_out->device_config.wp_inactive_level = HAL_SFC_LEVEL_HIGH;
    hal_sfc_clock_default_get(&config_out->clock);
    config_out->poll_time = 0U;
#ifdef CONFIG_OS_BACKEND_FREERTOS
    config_out->use_irq = true;
#else
    config_out->use_irq = false;
#endif

    return IM_OK;
}

/* Descriptor chain and bounce buffer are reserved and released together. */
static void im_sfc_dma_resources_free(im_sfc_t *sfc)
{
    if (sfc->dma_descriptor != NULL) {
        sys_cache_free(sfc->dma_descriptor);
        sfc->dma_descriptor = NULL;
    }
    if (sfc->dma_bounce != NULL) {
        sys_cache_free(sfc->dma_bounce);
        sfc->dma_bounce = NULL;
    }
    sfc->dma_bounce_size = 0U;
}

static error_code_t im_sfc_dma_resources_alloc(im_sfc_t *sfc)
{
    sfc->dma_descriptor = sys_cache_aligned_malloc(IM_SFC_DMA_SEGMENT_MAX *
                                                  sizeof(*sfc->dma_descriptor));
    if (sfc->dma_descriptor == NULL) {
        return IM_ERR_NO_MEMORY;
    }
    sfc->dma_bounce = sys_cache_aligned_malloc(IM_SFC_DMA_BOUNCE_SIZE);
    if (sfc->dma_bounce == NULL) {
        im_sfc_dma_resources_free(sfc);

        return IM_ERR_NO_MEMORY;
    }
    sfc->dma_bounce_size = IM_SFC_DMA_BOUNCE_SIZE;

    return IM_OK;
}

/* One chunk must hold a whole NAND data phase, or a write is programmed twice. */
error_code_t im_sfc_dma_bounce_resize(im_sfc_t *sfc, uint32_t min_size)
{
    uintptr_t line_size;
    uint32_t size;
    uint8_t *buffer;

    IM_PARAM_CHECK(sfc != NULL);
    if (sfc->state == IM_SFC_STATE_UNINITIALIZED) {
        return IM_ERR_NOT_READY;
    }
    if (sfc->state != IM_SFC_STATE_READY) {
        return IM_ERR_BUSY;
    }
    if (min_size <= sfc->dma_bounce_size) {
        return IM_OK;
    }

    line_size = (uintptr_t)sys_cache_data_line_size_get();
    size = (uint32_t)IM_ALIGN_UP((uintptr_t)min_size, line_size);
    buffer = sys_cache_aligned_malloc(size);
    if (buffer == NULL) {
        return IM_ERR_NO_MEMORY;
    }
    if (sfc->dma_bounce != NULL) {
        sys_cache_free(sfc->dma_bounce);
    }
    sfc->dma_bounce = buffer;
    sfc->dma_bounce_size = size;

    return IM_OK;
}

error_code_t im_sfc_init(im_sfc_t *sfc, const im_sfc_config_t *config)
{
    hal_sfc_status_poll_config_t poll_config = {0};
    error_code_t ret;

    IM_PARAM_CHECK(sfc != NULL);
    IM_PARAM_CHECK(config != NULL);

    if (sfc->state == IM_SFC_STATE_ERROR) {
        return IM_ERR_INVALID_STATE;
    }
    if (sfc->state != IM_SFC_STATE_UNINITIALIZED) {
        return IM_ERR_BUSY;
    }

    if (sfc->irq_registered) {
        ret = sys_irq_release((uint32_t)IRQ_SFC);
        if (ret != IM_OK) {
            return ret;
        }
        sfc->irq_registered = false;
    }

    im_sfc_dma_resources_free(sfc);
    ret = im_sfc_dma_resources_alloc(sfc);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_sfc_handle_init(&sfc->hal_handle, SFC);
    if (ret != IM_OK) {
        goto out;
    }

    ret = hal_cpm_clk_enable(config->clock.clock_id);
    if (ret != IM_OK) {
        goto out;
    }
    if (config->clock.default_rate_hz != 0U) {
        ret = hal_cpm_clk_set_rate_hz(config->clock.clock_id,
                                      config->clock.default_rate_hz);
        if (ret != IM_OK) {
            goto out;
        }
    }
    ret = hal_cpm_clk_enable(config->clock.gate_id);
    if (ret != IM_OK) {
        goto out;
    }

    ret = hal_sfc_init(&sfc->hal_handle);
    if (ret != IM_OK) {
        goto out;
    }

    ret = hal_sfc_set_fifo_threshold(&sfc->hal_handle, IM_SFC_FIFO_THRESHOLD_WORDS);
    if (ret != IM_OK) {
        goto out;
    }

    ret = hal_sfc_device_config(&sfc->hal_handle, &config->device_config);
    if (ret != IM_OK) {
        goto out;
    }

    poll_config.poll_time = config->poll_time;
    ret = hal_sfc_status_poll_config(&sfc->hal_handle, &poll_config);
    if (ret != IM_OK) {
        goto out;
    }

    sfc->config = *config;
    sfc->transfer.error_status = 0U;

    if (config->use_irq) {
        os_thread_waiter_init(&sfc->waiter);

        ret = hal_sfc_register_irq_callback(&sfc->hal_handle,
                                            HAL_SFC_IRQ_TYPE_RECE_REQ,
                                            im_sfc_receive_request_callback);
        if (ret != IM_OK) {
            goto out;
        }
        ret = hal_sfc_register_irq_callback(&sfc->hal_handle,
                                            HAL_SFC_IRQ_TYPE_TRAN_REQ,
                                            im_sfc_transmit_request_callback);
        if (ret != IM_OK) {
            goto out;
        }
        ret = hal_sfc_register_irq_callback(&sfc->hal_handle,
                                            HAL_SFC_IRQ_TYPE_OVER,
                                            im_sfc_over_callback);
        if (ret != IM_OK) {
            goto out;
        }
        ret = hal_sfc_register_irq_callback(&sfc->hal_handle,
                                            HAL_SFC_IRQ_TYPE_UNDER,
                                            im_sfc_under_callback);
        if (ret != IM_OK) {
            goto out;
        }
        ret = hal_sfc_register_irq_callback(&sfc->hal_handle,
                                            HAL_SFC_IRQ_TYPE_END,
                                            im_sfc_end_callback);
        if (ret != IM_OK) {
            goto out;
        }

        sfc->hal_handle.user_data = sfc;

        ret = sys_irq_request((uint32_t)IRQ_SFC,
                             hal_sfc_irq_handler,
                             "im_sfc",
                             &sfc->hal_handle);
        if (ret != IM_OK) {
            goto out;
        }
        sfc->irq_registered = true;

        ret = sys_irq_enable((uint32_t)IRQ_SFC);
        if (ret != IM_OK) {
            goto out;
        }
    }

    sfc->state = IM_SFC_STATE_READY;

    return IM_OK;

out:
    if (sfc->irq_registered) {
        if (sys_irq_release((uint32_t)IRQ_SFC) == IM_OK) {
            sfc->irq_registered = false;
        }
    }
    hal_sfc_deinit(&sfc->hal_handle);
    im_sfc_dma_resources_free(sfc);
    sfc->state = IM_SFC_STATE_UNINITIALIZED;

    return ret;
}

static uint8_t im_sfc_ce_code_from_ns(uint32_t time_ns,
                                      uint32_t clock_hz,
                                      uint8_t max_code)
{
    /* CE encodings step in 0.5 clock cycles; code 0 means 0.5 cycle. */
    uint64_t half_cycles = (((uint64_t)time_ns * clock_hz) + 500000000ULL - 1U) /
                           500000000ULL;

    if (half_cycles == 0U) {
        return 0U;
    }
    if (half_cycles > ((uint64_t)max_code + 1U)) {
        return max_code;
    }

    return (uint8_t)(half_cycles - 1U);
}

error_code_t im_sfc_clock_config(im_sfc_t *sfc,
                                 uint32_t rate_hz,
                                 const im_sfc_clock_timing_t *timing,
                                 uint32_t *actual_hz_out)
{
    hal_sfc_device_config_t device_config;
    uint32_t actual_hz = 0U;
    error_code_t ret;

    IM_PARAM_CHECK(sfc != NULL);

    if (sfc->state == IM_SFC_STATE_UNINITIALIZED) {
        return IM_ERR_NOT_READY;
    }
    if (sfc->state == IM_SFC_STATE_ERROR) {
        return IM_ERR_INVALID_STATE;
    }
    if (sfc->state != IM_SFC_STATE_READY) {
        return IM_ERR_BUSY;
    }

    sfc->state = IM_SFC_STATE_BUSY;

    if (rate_hz != 0U) {
        ret = hal_cpm_clk_set_rate_hz(sfc->config.clock.clock_id, rate_hz);
        if (ret != IM_OK) {
            goto out;
        }
    }

#ifdef CONFIG_CPM_ENABLE_STUB
    actual_hz = (rate_hz != 0U) ? rate_hz : HAL_SFC_DEFAULT_CLOCK_HZ;
#else
    ret = hal_cpm_clk_get_rate_hz(sfc->config.clock.clock_id, &actual_hz);
    if (ret != IM_OK) {
        goto out;
    }
    if (actual_hz == 0U) {
        ret = IM_ERR_NOT_READY;
        goto out;
    }
#endif

    if (timing != NULL) {
        device_config = sfc->config.device_config;
        device_config.ce_hold_time =
            (hal_sfc_ce_cycles_t)im_sfc_ce_code_from_ns(timing->hold_ns, actual_hz,
                                                        (uint8_t)HAL_SFC_CE_2_CYCLES);
        device_config.ce_setup_time =
            (hal_sfc_ce_cycles_t)im_sfc_ce_code_from_ns(timing->setup_ns, actual_hz,
                                                        (uint8_t)HAL_SFC_CE_2_CYCLES);
        device_config.ce_deselect_interval =
            (hal_sfc_ce_cycles_t)im_sfc_ce_code_from_ns(timing->deselect_ns, actual_hz,
                                                        (uint8_t)HAL_SFC_CE_8_CYCLES);
        device_config.sample_delay = timing->sample_delay;

        ret = hal_sfc_device_config(&sfc->hal_handle, &device_config);
        if (ret != IM_OK) {
            goto out;
        }
        sfc->config.device_config = device_config;
    }

    if (actual_hz_out != NULL) {
        *actual_hz_out = actual_hz;
    }
    ret = IM_OK;

out:
    sfc->state = IM_SFC_STATE_READY;

    return ret;
}

error_code_t im_sfc_cdt_entry_config(im_sfc_t *sfc,
                                     uint8_t entry_index,
                                     const hal_sfc_cdt_entry_config_t *config)
{
    error_code_t ret;

    IM_PARAM_CHECK(sfc != NULL);
    IM_PARAM_CHECK(config != NULL);

    if (sfc->state == IM_SFC_STATE_UNINITIALIZED) {
        return IM_ERR_NOT_READY;
    }
    if (sfc->state == IM_SFC_STATE_ERROR) {
        return IM_ERR_INVALID_STATE;
    }
    if (sfc->state != IM_SFC_STATE_READY) {
        return IM_ERR_BUSY;
    }

    sfc->state = IM_SFC_STATE_BUSY;
    ret = hal_sfc_cdt_entry_config(&sfc->hal_handle, entry_index, config);
    sfc->state = IM_SFC_STATE_READY;

    return ret;
}

/* Both engines run this, then program their own command chain. */
static error_code_t im_sfc_data_path_prepare(im_sfc_t *sfc,
                                             hal_sfc_data_transfer_config_t *data_transfer,
                                             hal_sfc_direction_t direction,
                                             const im_sfc_data_buffers_t *buffers)
{
    const uint8_t *dma_buffer;
    uint32_t buffer_address;
    uint32_t descriptor_address;
    uint32_t segment_index;
    uint32_t total_length;
    error_code_t ret;

    if (data_transfer->operation_mode == HAL_SFC_OPERATION_DMA) {
        if (data_transfer->dma.descriptor_enabled) {
            total_length = 0U;
            for (segment_index = 0U; segment_index < buffers->dma_segment_count; segment_index++) {
                if (total_length > (UINT32_MAX - buffers->dma_segments[segment_index].length)) {
                    return IM_ERR_INVALID_PARAM;
                }
                total_length += buffers->dma_segments[segment_index].length;
            }
            data_transfer->transfer_length = total_length;
            ret = im_sfc_dma_descriptor_chain_prepare(sfc,
                                                      buffers->dma_segments,
                                                      buffers->dma_segment_count,
                                                      &descriptor_address);
            if (ret != IM_OK) {
                return ret;
            }
            data_transfer->dma.descriptor_address = descriptor_address;
        } else {
            if (direction == HAL_SFC_DIRECTION_READ) {
                dma_buffer = buffers->rx_buffer;
            } else {
                dma_buffer = buffers->tx_buffer;
            }
            if ((dma_buffer == sfc->dma_bounce) ?
                !im_sfc_dma_operand_is_aligned(dma_buffer) :
                !im_sfc_dma_buffer_alignment_is_valid(
                    dma_buffer, data_transfer->transfer_length)) {
                return IM_ERR_INVALID_PARAM;
            }
            ret = im_sfc_dma_buffer_to_physical(dma_buffer,
                                                data_transfer->transfer_length,
                                                &buffer_address);
            if (ret != IM_OK) {
                return ret;
            }
            data_transfer->dma.memory_address = buffer_address;
        }
    }

    ret = hal_sfc_set_interrupt_mask(&sfc->hal_handle, HAL_SFC_INTERRUPT_ALL);
    if (ret != IM_OK) {
        sfc->state = IM_SFC_STATE_ERROR;
        return ret;
    }
    ret = hal_sfc_clear_status(&sfc->hal_handle, HAL_SFC_STATUS_ALL);
    if (ret != IM_OK) {
        sfc->state = IM_SFC_STATE_ERROR;
        return ret;
    }
    ret = hal_sfc_trigger_fifo_flush(&sfc->hal_handle);
    if (ret != IM_OK) {
        sfc->state = IM_SFC_STATE_ERROR;
        return ret;
    }

    sfc->transfer.tx_buffer = buffers->tx_buffer;
    sfc->transfer.rx_buffer = buffers->rx_buffer;
    sfc->transfer.transfer_length = data_transfer->transfer_length;
    sfc->transfer.transferred_length = 0U;
    sfc->transfer.operation_mode = data_transfer->operation_mode;
    sfc->transfer.error_status = 0U;

    if (data_transfer->operation_mode == HAL_SFC_OPERATION_DMA) {
        im_sfc_dma_cache_prepare(direction, data_transfer->transfer_length, buffers);
    }

    return IM_OK;
}

static error_code_t im_sfc_finish_transfer(im_sfc_t *sfc,
                                           hal_sfc_direction_t direction,
                                           const im_sfc_data_buffers_t *buffers,
                                           bool use_irq,
                                           error_code_t ret,
                                           int waiter_ret)
{
    bool dma_access_complete;
    error_code_t cleanup_ret = IM_OK;
    error_code_t step_ret;

    sfc->state = IM_SFC_STATE_BUSY;

    if (use_irq) {
        cleanup_ret = hal_sfc_set_interrupt_mask(&sfc->hal_handle, HAL_SFC_INTERRUPT_ALL);
    }
    if ((ret == IM_OK) && use_irq) {
        ret = (waiter_ret != 0) ? IM_ERR_TIMEOUT : sfc->transfer.result;
    }
    if ((ret == IM_OK) &&
        (sfc->transfer.operation_mode == HAL_SFC_OPERATION_CPU) &&
        (sfc->transfer.transferred_length != sfc->transfer.transfer_length)) {
        ret = IM_ERR_IO;
    }
    sfc->transfer.result = ret;
    dma_access_complete = (ret == IM_OK);

    if (ret != IM_OK) {
        step_ret = hal_sfc_trigger_stop(&sfc->hal_handle);
        if (step_ret == IM_OK) {
            dma_access_complete = true;
        }
        if (cleanup_ret == IM_OK) {
            cleanup_ret = step_ret;
        }
    }
    step_ret = hal_sfc_clear_status(&sfc->hal_handle, HAL_SFC_STATUS_ALL);
    if (cleanup_ret == IM_OK) {
        cleanup_ret = step_ret;
    }
    if (ret != IM_OK) {
        step_ret = hal_sfc_trigger_fifo_flush(&sfc->hal_handle);
        if (cleanup_ret == IM_OK) {
            cleanup_ret = step_ret;
        }
    }
    if (dma_access_complete &&
        (sfc->transfer.operation_mode == HAL_SFC_OPERATION_DMA)) {
        im_sfc_dma_cache_complete(direction, sfc->transfer.transfer_length, buffers);
    }
    if (waiter_ret != 0) {
        os_thread_waiter_init(&sfc->waiter);
    }
    if (cleanup_ret != IM_OK) {
        sfc->state = IM_SFC_STATE_ERROR;

        return cleanup_ret;
    }
    sfc->state = IM_SFC_STATE_READY;

    return ret;
}

/* Shared by every engine: unmask completion interrupts, start, wait. */
static error_code_t im_sfc_transfer_execute(im_sfc_t *sfc,
                                            hal_sfc_direction_t direction,
                                            const im_sfc_data_buffers_t *buffers,
                                            bool use_irq,
                                            uint32_t timeout_ms)
{
    error_code_t ret = IM_OK;
    uint32_t interrupts;
    int waiter_ret = 0;

    sfc->state = IM_SFC_STATE_WORKING;

    if (use_irq) {
        interrupts = HAL_SFC_INTERRUPT_END | HAL_SFC_INTERRUPT_OVER | HAL_SFC_INTERRUPT_UNDER;
        if ((sfc->transfer.transfer_length != 0U) && 
            (sfc->transfer.operation_mode == HAL_SFC_OPERATION_CPU)) {
            interrupts |= (direction == HAL_SFC_DIRECTION_READ) ?
                          HAL_SFC_INTERRUPT_RECE_REQ : HAL_SFC_INTERRUPT_TRAN_REQ;
        }
        ret = hal_sfc_interrupt_unmask(&sfc->hal_handle, interrupts);
    }

    if (ret == IM_OK) {
        ret = hal_sfc_trigger_start(&sfc->hal_handle);
    }
    if (ret == IM_OK) {
        if (use_irq) {
            waiter_ret = os_thread_waiter_wait_timeout(&sfc->waiter, timeout_ms);
        } else {
            ret = im_sfc_poll_transfer(sfc, timeout_ms);
        }
    }

    return im_sfc_finish_transfer(sfc, direction, buffers, use_irq, ret, waiter_ret);
}

error_code_t im_sfc_cdt_transfer(im_sfc_t *sfc,
                                 const im_sfc_cdt_transfer_t *transfer,
                                 uint32_t timeout_ms)
{
    hal_sfc_cdt_execution_config_t effective;
    error_code_t ret;
    bool use_irq;

    IM_PARAM_CHECK(sfc != NULL);
    IM_PARAM_CHECK(transfer != NULL);
    IM_PARAM_CHECK(im_sfc_cdt_transfer_is_valid(transfer));

    if (sfc->state == IM_SFC_STATE_UNINITIALIZED) {
        return IM_ERR_NOT_READY;
    }
    if (sfc->state == IM_SFC_STATE_ERROR) {
        return IM_ERR_INVALID_STATE;
    }
    if (sfc->state != IM_SFC_STATE_READY) {
        return IM_ERR_BUSY;
    }

    use_irq = im_sfc_transfer_use_irq(sfc);
    if (!use_irq && !sys_time_is_initialized()) {
        return IM_ERR_NOT_READY;
    }

    timeout_ms = (timeout_ms == 0U) ? IM_SFC_DEFAULT_TIMEOUT_MS : timeout_ms;
    sfc->state = IM_SFC_STATE_BUSY;

    effective = transfer->execution;
    ret = im_sfc_data_path_prepare(sfc,
                                   &effective.data_transfer,
                                   transfer->execution.direction,
                                   &transfer->buffers);
    if (ret != IM_OK) {
        if (sfc->state != IM_SFC_STATE_ERROR) {
            sfc->state = IM_SFC_STATE_READY;
        }

        return ret;
    }

    ret = hal_sfc_cdt_execution_config(&sfc->hal_handle, &effective);
    if (ret != IM_OK) {
        sfc->state = IM_SFC_STATE_READY;

        return ret;
    }

    return im_sfc_transfer_execute(sfc,
                                   transfer->execution.direction,
                                   &transfer->buffers,
                                   use_irq,
                                   timeout_ms);
}

error_code_t im_sfc_direct_transfer(im_sfc_t *sfc,
                                    const im_sfc_direct_transfer_t *transfer,
                                    uint32_t timeout_ms)
{
    hal_sfc_direct_transfer_config_t effective;
    error_code_t ret;
    bool use_irq;

    IM_PARAM_CHECK(sfc != NULL);
    IM_PARAM_CHECK(transfer != NULL);
    IM_PARAM_CHECK(im_sfc_direct_transfer_is_valid(transfer));

    if (sfc->state == IM_SFC_STATE_UNINITIALIZED) {
        return IM_ERR_NOT_READY;
    }
    if (sfc->state == IM_SFC_STATE_ERROR) {
        return IM_ERR_INVALID_STATE;
    }
    if (sfc->state != IM_SFC_STATE_READY) {
        return IM_ERR_BUSY;
    }

    use_irq = im_sfc_transfer_use_irq(sfc);
    if (!use_irq && !sys_time_is_initialized()) {
        return IM_ERR_NOT_READY;
    }

    timeout_ms = (timeout_ms == 0U) ? IM_SFC_DEFAULT_TIMEOUT_MS : timeout_ms;
    sfc->state = IM_SFC_STATE_BUSY;

    effective = transfer->execution;
    ret = im_sfc_data_path_prepare(sfc,
                                   &effective.data_transfer,
                                   transfer->execution.direction,
                                   &transfer->buffers);
    if (ret != IM_OK) {
        if (sfc->state != IM_SFC_STATE_ERROR) {
            sfc->state = IM_SFC_STATE_READY;
        }

        return ret;
    }

    ret = hal_sfc_direct_transfer_config(&sfc->hal_handle, &effective);
    if (ret != IM_OK) {
        sfc->state = IM_SFC_STATE_READY;

        return ret;
    }

    return im_sfc_transfer_execute(sfc,
                                   transfer->execution.direction,
                                   &transfer->buffers,
                                   use_irq,
                                   timeout_ms);
}

error_code_t im_sfc_xip_config_default(im_sfc_xip_config_t *config_out)
{
    IM_PARAM_CHECK(config_out != NULL);

    (void)memset(config_out, 0, sizeof(*config_out));
    config_out->mode_bits = 0xA0U;
    config_out->exit_command = 0xFFU;
    config_out->read_phase.phase.command_enabled = true;
    config_out->read_phase.phase.command = IM_SFC_XIP_DEFAULT_COMMAND;
    config_out->read_phase.phase.dummy_cycles = IM_SFC_XIP_DEFAULT_DUMMY_CYCLES;
    config_out->read_phase.phase.data_enabled = true;
    config_out->read_phase.phase.transfer_mode = HAL_SFC_TRANSFER_QUAD_IO_SPI;

    return IM_OK;
}

/** Number of bytes received and discarded by the re-entry preset transaction. */
#define IM_SFC_XIP_PRESET_BYTES (16U)

/** Settling delay between the XIP exit frame and the controller restore steps. */
#define IM_SFC_XIP_EXIT_DELAY_US (500U)

static void im_sfc_xip_fence(void)
{
    __asm__ __volatile__("fence iorw, iorw" ::: "memory");
}

/* Re-entry preset: with XIP_EN off the hardware does not append MODE_BIT, so
 * the mode byte is supplied in the last column-address byte. The received bytes
 * are discarded; the Flash stays in continuous-read mode until XIP takes over. */
static error_code_t im_sfc_xip_continuous_read_preset(im_sfc_t *sfc,
                                                      const im_sfc_xip_config_t *config,
                                                      uint32_t timeout_ms)
{
    im_sfc_cdt_transfer_t transfer = {0};
    uint32_t discard_words[IM_SFC_XIP_PRESET_BYTES / sizeof(uint32_t)] = {0};

    transfer.execution.command_index = config->preset_cdt_index;
    transfer.execution.data_enabled = true;
    transfer.execution.direction = HAL_SFC_DIRECTION_READ;
    transfer.execution.column_address = config->mode_bits;
    transfer.execution.data_transfer.operation_mode = HAL_SFC_OPERATION_CPU;
    transfer.execution.data_transfer.transfer_length = sizeof(discard_words);
    transfer.buffers.rx_buffer = (uint8_t *)discard_words;

    return im_sfc_cdt_transfer(sfc, &transfer, timeout_ms);
}

error_code_t im_sfc_xip_enable(im_sfc_t *sfc, const im_sfc_xip_config_t *config)
{
    hal_sfc_direct_transfer_config_t direct_config = {0};
    hal_sfc_cdt_entry_config_t preset_entry = {0};
    hal_sfc_xip_mode_config_t xip_config;
    error_code_t ret;

    IM_PARAM_CHECK(sfc != NULL);
    IM_PARAM_CHECK(config != NULL);
    if ((config->read_phase.phase.address_width == 0U) ||
        (config->read_phase.phase.address_width >= HAL_SFC_PHASE_ADDRESS_WIDTH_MAX)) {
        return IM_ERR_INVALID_PARAM;
    }
    if ((config->preset_cdt_index == 0U) ||
        (config->preset_cdt_index > HAL_SFC_CDT_COMMAND_INDEX_MAX)) {
        return IM_ERR_INVALID_PARAM;
    }
    if ((sfc->config.device_config.command_type == HAL_SFC_COMMAND_1BYTE) &&
        (config->read_phase.phase.command > UINT8_MAX)) {
        return IM_ERR_INVALID_PARAM;
    }

    if (sfc->state == IM_SFC_STATE_UNINITIALIZED) {
        return IM_ERR_NOT_READY;
    }
    if (sfc->state == IM_SFC_STATE_ERROR) {
        return IM_ERR_INVALID_STATE;
    }
    if (sfc->state != IM_SFC_STATE_READY) {
        return IM_ERR_BUSY;
    }
    if (!im_sfc_transfer_use_irq(sfc) && !sys_time_is_initialized()) {
        return IM_ERR_NOT_READY;
    }

    /* Rebuilt from this config, so a re-entry never runs a stale slot. */
    preset_entry.address_kind = HAL_SFC_CDT_ADDRESS_COLUMN;
    preset_entry.phase.command_enabled = true;
    preset_entry.phase.command = config->read_phase.phase.command;
    /* address_width includes the mode byte, sent as the last column byte. */
    preset_entry.phase.address_width = config->read_phase.phase.address_width;
    preset_entry.phase.dummy_cycles = config->read_phase.phase.dummy_cycles;
    preset_entry.phase.data_enabled = true;
    preset_entry.phase.transfer_mode = config->read_phase.phase.transfer_mode;

    ret = im_sfc_cdt_entry_config(sfc, config->preset_cdt_index, &preset_entry);
    if (ret != IM_OK) {
        return ret;
    }

    if (sfc->xip_reentry) {
        ret = im_sfc_xip_continuous_read_preset(sfc, config,
                                                IM_SFC_DEFAULT_TIMEOUT_MS);
        if (ret != IM_OK) {
            sfc->state = IM_SFC_STATE_ERROR;

            return ret;
        }
    }

    direct_config.direction = HAL_SFC_DIRECTION_READ;
    direct_config.phase_count = 1U;
    direct_config.phases[0] = config->read_phase;

    sfc->state = IM_SFC_STATE_BUSY;

    ret = hal_sfc_set_interrupt_mask(&sfc->hal_handle, HAL_SFC_INTERRUPT_ALL);
    if (ret != IM_OK) {
        sfc->state = IM_SFC_STATE_ERROR;

        return ret;
    }
    ret = hal_sfc_clear_status(&sfc->hal_handle, HAL_SFC_STATUS_ALL);
    if (ret != IM_OK) {
        sfc->state = IM_SFC_STATE_ERROR;

        return ret;
    }
    ret = hal_sfc_direct_transfer_config(&sfc->hal_handle, &direct_config);
    if (ret != IM_OK) {
        sfc->state = IM_SFC_STATE_READY;

        return ret;
    }
    ret = hal_sfc_xip_cpu_burst_config(&sfc->hal_handle, true);
    if (ret != IM_OK) {
        sfc->state = IM_SFC_STATE_READY;

        return ret;
    }

    xip_config.mode_bits = config->mode_bits;
    xip_config.enabled = true;
    ret = hal_sfc_xip_mode_config(&sfc->hal_handle, &xip_config);
    if (ret != IM_OK) {
        if (hal_sfc_xip_cpu_burst_config(&sfc->hal_handle, false) != IM_OK) {
            IM_LOGE("sfc xip: cpu burst rollback failed");
        }
        sfc->state = IM_SFC_STATE_READY;

        return ret;
    }

    ret = hal_sfc_trigger_start(&sfc->hal_handle);
    if (ret != IM_OK) {
        xip_config.enabled = false;
        if (hal_sfc_xip_mode_config(&sfc->hal_handle, &xip_config) != IM_OK) {
            sfc->state = IM_SFC_STATE_ERROR;

            return ret;
        }
        if (hal_sfc_xip_cpu_burst_config(&sfc->hal_handle, false) != IM_OK) {
            IM_LOGE("sfc xip: cpu burst rollback failed");
        }
        sfc->state = IM_SFC_STATE_READY;

        return ret;
    }

    sfc->xip_config = *config;
    sfc->state = IM_SFC_STATE_XIP;

    return IM_OK;
}

static error_code_t im_sfc_xip_wait_end(im_sfc_t *sfc, uint32_t timeout_ms)
{
    error_code_t ret;
    int waiter_ret;
    uint32_t pending_status;
    uint32_t start_ms;

    if (im_sfc_transfer_use_irq(sfc)) {
        sfc->transfer.result = IM_ERR_TIMEOUT;
        ret = hal_sfc_interrupt_unmask(&sfc->hal_handle, HAL_SFC_INTERRUPT_END);
        if (ret != IM_OK) {
            return ret;
        }
        waiter_ret = os_thread_waiter_wait_timeout(&sfc->waiter, timeout_ms);
        if (waiter_ret != 0) {
            os_thread_waiter_init(&sfc->waiter);
        }
        ret = hal_sfc_set_interrupt_mask(&sfc->hal_handle, HAL_SFC_INTERRUPT_ALL);
        if (ret != IM_OK) {
            return ret;
        }
        if (waiter_ret != 0) {
            return IM_ERR_TIMEOUT;
        }

        return sfc->transfer.result;
    }

    start_ms = sys_time_get_ms();
    for (;;) {
        ret = hal_sfc_get_pending_status(&sfc->hal_handle, &pending_status);
        if (ret != IM_OK) {
            return ret;
        }
        if ((pending_status & (HAL_SFC_STATUS_OVER | HAL_SFC_STATUS_UNDER)) != 0U) {
            return IM_ERR_HARDWARE;
        }
        if ((pending_status & HAL_SFC_STATUS_END) != 0U) {
            return IM_OK;
        }
        if ((sys_time_get_ms() - start_ms) >= timeout_ms) {
            return IM_ERR_TIMEOUT;
        }
    }
}

error_code_t im_sfc_xip_disable(im_sfc_t *sfc, uint32_t timeout_ms)
{
    hal_sfc_direct_transfer_config_t exit_config = {0};
    hal_sfc_xip_mode_config_t xip_config;
    bool command_type_borrowed = false;
    bool xip_enabled;
    uint32_t start_ms;
    error_code_t ret;

    IM_PARAM_CHECK(sfc != NULL);

    if (sfc->state == IM_SFC_STATE_UNINITIALIZED) {
        return IM_ERR_NOT_READY;
    }
    if (sfc->state == IM_SFC_STATE_ERROR) {
        return IM_ERR_INVALID_STATE;
    }
    if (sfc->state != IM_SFC_STATE_XIP) {
        return IM_ERR_BUSY;
    }
    if (!im_sfc_transfer_use_irq(sfc) && !sys_time_is_initialized()) {
        return IM_ERR_NOT_READY;
    }

    timeout_ms = (timeout_ms == 0U) ? IM_SFC_DEFAULT_TIMEOUT_MS : timeout_ms;
    sfc->state = IM_SFC_STATE_BUSY;

    im_sfc_xip_fence();
    ret = hal_sfc_trigger_fifo_flush(&sfc->hal_handle);
    if (ret != IM_OK) {
        sfc->state = IM_SFC_STATE_XIP;

        return ret;
    }
    ret = hal_sfc_trigger_stop(&sfc->hal_handle);
    if (ret != IM_OK) {
        sfc->state = IM_SFC_STATE_XIP;

        return ret;
    }

    xip_config.mode_bits = sfc->xip_config.mode_bits;
    xip_config.enabled = false;
    ret = hal_sfc_xip_mode_config(&sfc->hal_handle, &xip_config);
    if (ret != IM_OK) {
        sfc->state = IM_SFC_STATE_XIP;

        return ret;
    }

    start_ms = sys_time_get_ms();
    for (;;) {
        ret = hal_sfc_is_xip_enabled(&sfc->hal_handle, &xip_enabled);
        if (ret != IM_OK) {
            sfc->state = IM_SFC_STATE_XIP;

            return ret;
        }
        if (!xip_enabled) {
            break;
        }
        if ((sys_time_get_ms() - start_ms) >= timeout_ms) {
            sfc->state = IM_SFC_STATE_XIP;

            return IM_ERR_TIMEOUT;
        }
    }

    sfc->state = IM_SFC_STATE_WORKING;
    ret = im_sfc_xip_wait_end(sfc, timeout_ms);
    if (ret != IM_OK) {
        sfc->state = IM_SFC_STATE_XIP;

        return ret;
    }
    sfc->state = IM_SFC_STATE_BUSY;
    ret = hal_sfc_clear_status(&sfc->hal_handle, HAL_SFC_STATUS_END);
    if (ret != IM_OK) {
        sfc->state = IM_SFC_STATE_ERROR;

        return ret;
    }

    /* Exit frame: keep the XIP transfer mode and the READ direction, clear the
     * address bytes and reuse the XIP read phase address-field width, so the
     * trailing mode byte 0x00 releases the Flash from continuous-read mode
     * (Boot ROM sends 0xFF plus four zero address bytes). The verified flow keeps
     * the quad transfer mode here; SPEC 1.1.8.6 g) lists a standard-SPI variant
     * that this controller/flash combination does not use. */
    exit_config.direction = HAL_SFC_DIRECTION_READ;
    exit_config.phase_count = 1U;
    exit_config.phases[0].phase.command_enabled = true;
    exit_config.phases[0].phase.command = sfc->xip_config.exit_command;
    exit_config.phases[0].device_address = 0U;
    exit_config.phases[0].phase.address_width = sfc->xip_config.read_phase.phase.address_width;
    exit_config.phases[0].phase.dummy_cycles = 0U;
    exit_config.phases[0].phase.data_enabled = false;
    exit_config.phases[0].phase.transfer_mode = sfc->xip_config.read_phase.phase.transfer_mode;

    if (sfc->xip_config.exit_command > UINT8_MAX) {
        hal_sfc_device_config_t device_config = sfc->config.device_config;

        /* Two-byte exit commands need CMD_TYPE temporarily switched; restore
         * the device configuration after the frame completes. */
        device_config.command_type = HAL_SFC_COMMAND_2BYTE;
        ret = hal_sfc_device_config(&sfc->hal_handle, &device_config);
        if (ret != IM_OK) {
            sfc->state = IM_SFC_STATE_ERROR;

            return ret;
        }
        command_type_borrowed = true;
    }

    ret = hal_sfc_direct_transfer_config(&sfc->hal_handle, &exit_config);
    if (ret != IM_OK) {
        goto xip_exit_restore;
    }

    ret = hal_sfc_trigger_start(&sfc->hal_handle);
    if (ret != IM_OK) {
        goto xip_exit_restore;
    }

    sfc->state = IM_SFC_STATE_WORKING;
    ret = im_sfc_xip_wait_end(sfc, timeout_ms);
    if (ret != IM_OK) {
        goto xip_exit_restore;
    }
    sfc->state = IM_SFC_STATE_BUSY;
    ret = hal_sfc_clear_status(&sfc->hal_handle, HAL_SFC_STATUS_END);
    if (ret != IM_OK) {
        goto xip_exit_restore;
    }

    sys_time_delay_us(IM_SFC_XIP_EXIT_DELAY_US);

xip_exit_restore:
    {
        error_code_t restore_ret = IM_OK;

        if (command_type_borrowed) {
            restore_ret = hal_sfc_device_config(&sfc->hal_handle,
                                                &sfc->config.device_config);
        }
        if ((restore_ret == IM_OK) && (ret == IM_OK)) {
            restore_ret = hal_sfc_set_interrupt_mask(&sfc->hal_handle,
                                                     HAL_SFC_INTERRUPT_ALL);
        }
        if ((restore_ret == IM_OK) && (ret == IM_OK)) {
            restore_ret = hal_sfc_clear_status(&sfc->hal_handle,
                                               HAL_SFC_STATUS_ALL);
        }
        if (restore_ret == IM_OK) {
            restore_ret = hal_sfc_xip_cpu_burst_config(&sfc->hal_handle, false);
        }
        if ((ret == IM_OK) && (restore_ret != IM_OK)) {
            ret = restore_ret;
        }
    }
    if (ret == IM_OK) {
        sfc->xip_reentry = true;
        sfc->state = IM_SFC_STATE_READY;
    } else {
        sfc->state = IM_SFC_STATE_ERROR;
    }

    return ret;
}

error_code_t im_sfc_deinit(im_sfc_t *sfc)
{
    hal_sfc_xip_mode_config_t xip_config;
    error_code_t irq_restore_ret;
    error_code_t ret;
    im_sfc_state_t previous_state;

    IM_PARAM_CHECK(sfc != NULL);

    if (sfc->state == IM_SFC_STATE_UNINITIALIZED) {
        return IM_ERR_NOT_READY;
    }
    if ((sfc->state != IM_SFC_STATE_READY) &&
        (sfc->state != IM_SFC_STATE_ERROR) &&
        (sfc->state != IM_SFC_STATE_XIP)) {
        return IM_ERR_BUSY;
    }

    if (sfc->state == IM_SFC_STATE_XIP) {
        xip_config.mode_bits = sfc->xip_config.mode_bits;
        xip_config.enabled = false;
        ret = hal_sfc_xip_mode_config(&sfc->hal_handle, &xip_config);
        if (ret != IM_OK) {
            return ret;
        }
        ret = hal_sfc_xip_cpu_burst_config(&sfc->hal_handle, false);
        if (ret != IM_OK) {
            return ret;
        }
    }

    previous_state = sfc->state;
    sfc->state = IM_SFC_STATE_BUSY;

    if (sfc->irq_registered) {
        ret = sys_irq_disable((uint32_t)IRQ_SFC);
        if (ret != IM_OK) {
            sfc->state = previous_state;

            return ret;
        }
    }

    ret = hal_sfc_deinit(&sfc->hal_handle);
    if (ret != IM_OK) {
        if (sfc->irq_registered) {
            irq_restore_ret = sys_irq_enable((uint32_t)IRQ_SFC);
            if (irq_restore_ret != IM_OK) {
                sfc->state = IM_SFC_STATE_ERROR;

                return irq_restore_ret;
            }
        }
        sfc->state = previous_state;

        return ret;
    }

    if (sfc->irq_registered) {
        ret = sys_irq_release((uint32_t)IRQ_SFC);
        if (ret == IM_OK) {
            sfc->irq_registered = false;
        }
    }

    im_sfc_dma_resources_free(sfc);
    sfc->xip_reentry = false;
    sfc->state = IM_SFC_STATE_UNINITIALIZED;

    return ret;
}

im_sfc_state_t im_sfc_get_state(const im_sfc_t *sfc)
{
    return (sfc != NULL) ? (im_sfc_state_t)sfc->state
                         : IM_SFC_STATE_UNINITIALIZED;
}
