#include "im_hash.h"

#include <limits.h>
#include <string.h>

#include "im_cache.h"
#include "im_irq.h"
#include "im_mmio.h"

#define HASH_DEFAULT_IRQ_NAME       "im_hash"
#define HASH_DEFAULT_TIMEOUT_MS     1000U

/*
 * The HAL callbacks below are deliberately small. They only publish the
 * completion result and wake the task that submitted the current DMA segment.
 * Tail handling, final padding, digest reads, and recovery stay in task
 * context in this middleware.
 */

static bool hash_is_ready_for_init(const im_hash_t *dev)
{
    return (dev != NULL) && !dev->in_use && (dev->state == IM_HASH_STATE_RESET);
}

static uint32_t hash_effective_timeout(const im_hash_t *dev)
{
    if ((dev != NULL) && (dev->active_timeout_ms != 0U)) {
        return dev->active_timeout_ms;
    }

    return HASH_DEFAULT_TIMEOUT_MS;
}

static void hash_waiter_reset(im_hash_t *dev)
{
    dev->completion_status = IM_ERR_NOT_READY;
}

/* DMA MRD marks completion of the middleware's in-flight input segment. */
static void hash_segment_done_callback(hal_hash_handle_t *handle,
                                       error_code_t status,
                                       void *user_data)
{
    im_hash_t *dev = (im_hash_t *)user_data;

    if ((dev == NULL) || (handle != &dev->hal_handle) ||
        !dev->irq_enabled || (dev->state != IM_HASH_STATE_WAITING)) {
        return;
    }

    dev->completion_status = status;
    os_thread_waiter_wakeup(&dev->waiter);
}

static void hash_irq_entry(uint32_t irq_id, void *user_data)
{
    im_hash_t *dev = (im_hash_t *)user_data;

    (void)irq_id;
    if ((dev == NULL) || !dev->irq_enabled ||
        (dev->state == IM_HASH_STATE_RESET)) {
        return;
    }

    hal_hash_irq_handler(&dev->hal_handle);
}

static error_code_t hash_irq_open(im_hash_t *dev)
{
    const char *irq_name;
    error_code_t ret;

    if (dev->config.irq_id != (uint32_t)IRQ_HASH) {
        return IM_ERR_INVALID_PARAM;
    }

    irq_name = (dev->config.irq_name != NULL) ?
               dev->config.irq_name : HASH_DEFAULT_IRQ_NAME;
    ret = sys_irq_request(dev->config.irq_id,
                         hash_irq_entry,
                         irq_name,
                         dev);
    if (ret != IM_OK) {
        return ret;
    }
    dev->irq_registered = true;

    ret = sys_irq_enable(dev->config.irq_id);
    if (ret != IM_OK) {
        (void)sys_irq_release(dev->config.irq_id);
        dev->irq_registered = false;
        return ret;
    }
    dev->irq_enabled = true;

    return IM_OK;
}

static void hash_irq_close(im_hash_t *dev)
{
    if (dev == NULL) {
        return;
    }

    dev->irq_enabled = false;
    if (dev->irq_registered) {
        (void)sys_irq_disable(dev->config.irq_id);
        (void)sys_irq_release(dev->config.irq_id);
        dev->irq_registered = false;
    }
}

static error_code_t hash_recover(im_hash_t *dev, error_code_t reason)
{
    error_code_t ret;

    if (dev == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    /* Callback paths reject TIMEOUT, while HAL abort closes local HASH IRQs. */
    dev->state = IM_HASH_STATE_TIMEOUT;
    dev->message_active = false;
    ret = hal_hash_abort(&dev->hal_handle);
    if (ret != IM_OK) {
        dev->state = IM_HASH_STATE_ERROR;
        dev->completion_status = ret;
        return ret;
    }

    dev->state = IM_HASH_STATE_READY;
    dev->completion_status = reason;
    dev->tail_size_bytes = 0U;
    dev->total_size_bytes = 0U;
    return reason;
}

static error_code_t hash_wait_segment(im_hash_t *dev)
{
    int wait_result;
    error_code_t status;

    wait_result = os_thread_waiter_wait_timeout(&dev->waiter,
                                             hash_effective_timeout(dev));
    if (wait_result != 0) {
        return hash_recover(dev, IM_ERR_TIMEOUT);
    }

    status = dev->completion_status;
    if (status != IM_OK) {
        return hash_recover(dev, status);
    }

    dev->state = IM_HASH_STATE_ACTIVE;
    return IM_OK;
}

static error_code_t hash_submit_dma_segment(im_hash_t *dev,
                                            const uint8_t *input,
                                            uint32_t size_bytes)
{
    error_code_t ret;

    if ((dev == NULL) || (input == NULL) || (size_bytes == 0U) ||
        ((size_bytes % dev->block_size_bytes) != 0U) ||
        ((size_bytes % HAL_HASH_DMA_BLOCK_BYTES) != 0U)) {
        return IM_ERR_INVALID_PARAM;
    }

    memcpy(dev->config.dma_buffer, input, size_bytes);
    sys_cache_data_clean_by_addr(dev->config.dma_buffer, size_bytes);

    /* Reset before start so an early MRD IRQ is latched, not lost. */
    hash_waiter_reset(dev);
    dev->state = IM_HASH_STATE_WAITING;
    ret = hal_hash_dma_segment_start(&dev->hal_handle,
                                     size_bytes / sizeof(uint32_t),
                                     size_bytes / HAL_HASH_DMA_BLOCK_BYTES);
    if (ret != IM_OK) {
        dev->state = IM_HASH_STATE_ACTIVE;
        return ret;
    }

    return hash_wait_segment(dev);
}

static error_code_t hash_submit_blocks(im_hash_t *dev,
                                       const uint8_t *blocks,
                                       size_t size_bytes)
{
    size_t offset;
    size_t transfer_size;
    error_code_t ret;

    if ((dev == NULL) || (blocks == NULL) || (size_bytes == 0U) ||
        ((size_bytes % dev->block_size_bytes) != 0U)) {
        return IM_ERR_INVALID_PARAM;
    }

    offset = 0U;
    while (offset < size_bytes) {
        transfer_size = dev->config.dma_buffer_size;
        if (transfer_size > (size_bytes - offset)) {
            transfer_size = size_bytes - offset;
        }
        transfer_size -= transfer_size % dev->block_size_bytes;
        if (transfer_size == 0U) {
            return IM_ERR_INVALID_PARAM;
        }

        ret = hash_submit_dma_segment(dev,
                                      &blocks[offset],
                                      (uint32_t)transfer_size);
        if (ret != IM_OK) {
            return ret;
        }
        offset += transfer_size;
    }

    return IM_OK;
}

static void hash_store_u64_le(uint8_t *output, uint64_t value)
{
    uint32_t index;

    for (index = 0U; index < 8U; index++) {
        output[index] = (uint8_t)(value >> (index * 8U));
    }
}

static void hash_store_u64_be(uint8_t *output, uint64_t value)
{
    uint32_t index;

    for (index = 0U; index < 8U; index++) {
        output[index] = (uint8_t)(value >> ((7U - index) * 8U));
    }
}

static void hash_write_length(im_hash_t *dev, uint8_t *block)
{
    uint64_t bit_length;
    uint64_t high_length;
    uint32_t offset;

    offset = dev->block_size_bytes - dev->length_size_bytes;
    bit_length = dev->total_size_bytes << 3U;

    if (dev->config.hal_config.alg == HAL_HASH_ALG_MD5) {
        hash_store_u64_le(&block[offset], bit_length);
        return;
    }

    if (dev->length_size_bytes == 16U) {
        high_length = dev->total_size_bytes >> 61U;
        hash_store_u64_be(&block[offset], high_length);
        hash_store_u64_be(&block[offset + 8U], bit_length);
    } else {
        hash_store_u64_be(&block[offset], bit_length);
    }
}

static void hash_words_to_digest(const uint32_t *words,
                                 uint32_t word_count,
                                 uint8_t *digest)
{
    uint32_t word_index;
    uint32_t byte_index;
    uint32_t word;

    for (word_index = 0U; word_index < word_count; word_index++) {
        word = words[word_index];
        for (byte_index = 0U; byte_index < sizeof(uint32_t); byte_index++) {
            digest[word_index * sizeof(uint32_t) + byte_index] =
                (uint8_t)(word >> ((sizeof(uint32_t) - 1U - byte_index) * 8U));
        }
    }
}

void im_hash_config_struct_init(im_hash_config_t *config)
{
    if (config == NULL) {
        return;
    }

    (void)memset(config, 0, sizeof(*config));
    config->hal_config.instance = HASH;
    config->hal_config.alg = HAL_HASH_ALG_SHA256;
    config->hal_config.mode = HAL_HASH_MODE_DMA;
    config->irq_id = (uint32_t)IRQ_HASH;
    config->irq_name = HASH_DEFAULT_IRQ_NAME;
}

error_code_t im_hash_init(im_hash_t *dev, const im_hash_config_t *config)
{
    hal_hash_alg_info_t alg_info;
    uintptr_t source_phys_addr;
    error_code_t ret;

    if ((dev == NULL) || (config == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }
    if (!hash_is_ready_for_init(dev)) {
        return IM_ERR_BUSY;
    }
    if ((config->hal_config.mode != HAL_HASH_MODE_DMA) ||
        (config->dma_buffer == NULL) ||
        (((uintptr_t)config->dma_buffer % IM_HASH_DMA_BUFFER_ALIGN_BYTES) != 0U) ||
        (config->irq_id != (uint32_t)IRQ_HASH) ||
        !hal_hash_alg_info_get(config->hal_config.alg, &alg_info)) {
        return IM_ERR_INVALID_PARAM;
    }

    if ((config->dma_buffer_size < alg_info.block_size_bytes) ||
        ((config->dma_buffer_size % alg_info.block_size_bytes) != 0U)) {
        return IM_ERR_INVALID_PARAM;
    }

    source_phys_addr = im_mmio_virt_to_phys(config->dma_buffer);
    if (source_phys_addr > UINT32_MAX) {
        return IM_ERR_INVALID_PARAM;
    }

    dev->config = *config;
    dev->config.hal_config.dma_source_phys_addr = source_phys_addr;
    dev->state = IM_HASH_STATE_RESET;
    dev->completion_status = IM_ERR_NOT_READY;
    dev->message_active = false;
    dev->total_size_bytes = 0U;
    dev->active_timeout_ms = HASH_DEFAULT_TIMEOUT_MS;
    dev->block_size_bytes = alg_info.block_size_bytes;
    dev->digest_size_bytes = alg_info.digest_size_bytes;
    dev->length_size_bytes = alg_info.length_size_bytes;
    dev->tail_size_bytes = 0U;
    os_thread_waiter_init(&dev->waiter);

    ret = hal_hash_init(&dev->hal_handle, &dev->config.hal_config);
    if (ret != IM_OK) {
        dev->state = IM_HASH_STATE_RESET;
        return ret;
    }

    ret = hal_hash_user_data_set(&dev->hal_handle, dev);
    if (ret != IM_OK) {
        (void)hal_hash_deinit(&dev->hal_handle);
        dev->state = IM_HASH_STATE_RESET;
        return ret;
    }

    ret = hal_hash_callback_register(&dev->hal_handle,
                                     HAL_HASH_CALLBACK_DMA_DONE,
                                     hash_segment_done_callback);
    if (ret != IM_OK) {
        (void)hal_hash_deinit(&dev->hal_handle);
        dev->state = IM_HASH_STATE_RESET;
        return ret;
    }

    ret = hash_irq_open(dev);
    if (ret != IM_OK) {
        (void)hal_hash_deinit(&dev->hal_handle);
        dev->state = IM_HASH_STATE_RESET;
        return ret;
    }

    dev->state = IM_HASH_STATE_READY;
    dev->in_use = true;
    return IM_OK;
}

error_code_t im_hash_begin(im_hash_t *dev)
{
    error_code_t ret;

    if ((dev == NULL) || !dev->in_use || (dev->state != IM_HASH_STATE_READY)) {
        return (dev == NULL) ? IM_ERR_INVALID_PARAM : IM_ERR_BUSY;
    }

    dev->total_size_bytes = 0U;
    dev->tail_size_bytes = 0U;
    dev->active_timeout_ms = HASH_DEFAULT_TIMEOUT_MS;
    dev->completion_status = IM_ERR_NOT_READY;
    dev->message_active = true;
    dev->state = IM_HASH_STATE_ACTIVE;

    ret = hal_hash_round_start(&dev->hal_handle);
    if (ret != IM_OK) {
        dev->message_active = false;
        dev->state = IM_HASH_STATE_READY;
    }
    return ret;
}

error_code_t im_hash_update(im_hash_t *dev,
                            const uint8_t *data,
                            size_t length)
{
    const uint8_t *cursor;
    size_t remaining;
    size_t copy_size;
    size_t full_size;
    error_code_t ret;

    if ((dev == NULL) || ((data == NULL) && (length != 0U))) {
        return IM_ERR_INVALID_PARAM;
    }
    if (!dev->in_use || !dev->message_active ||
        (dev->state != IM_HASH_STATE_ACTIVE)) {
        return IM_ERR_NOT_READY;
    }
    if (length == 0U) {
        return IM_OK;
    }
    if ((uint64_t)length > (UINT64_MAX - dev->total_size_bytes)) {
        return IM_ERR_INVALID_PARAM;
    }

    cursor = data;
    remaining = length;
    if (dev->tail_size_bytes != 0U) {
        copy_size = dev->block_size_bytes - dev->tail_size_bytes;
        if (copy_size > remaining) {
            copy_size = remaining;
        }
        memcpy(&dev->tail[dev->tail_size_bytes], cursor, copy_size);
        dev->tail_size_bytes += (uint32_t)copy_size;
        cursor += copy_size;
        remaining -= copy_size;

        if (dev->tail_size_bytes == dev->block_size_bytes) {
            ret = hash_submit_blocks(dev,
                                     dev->tail,
                                     dev->block_size_bytes);
            if (ret != IM_OK) {
                return ret;
            }
            dev->tail_size_bytes = 0U;
        }
    }

    full_size = remaining - (remaining % dev->block_size_bytes);
    if (full_size != 0U) {
        ret = hash_submit_blocks(dev, cursor, full_size);
        if (ret != IM_OK) {
            return ret;
        }
        cursor += full_size;
        remaining -= full_size;
    }

    if (remaining != 0U) {
        memcpy(dev->tail, cursor, remaining);
        dev->tail_size_bytes = (uint32_t)remaining;
    }
    dev->total_size_bytes += length;
    dev->state = IM_HASH_STATE_ACTIVE;
    return IM_OK;
}

error_code_t im_hash_final(im_hash_t *dev,
                           uint8_t *digest,
                           size_t digest_size)
{
    uint32_t length_size;
    uint32_t tail_size;
    error_code_t ret;

    if ((dev == NULL) || (digest == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }
    if (!dev->in_use || !dev->message_active ||
        (dev->state != IM_HASH_STATE_ACTIVE)) {
        return IM_ERR_NOT_READY;
    }
    if (digest_size != dev->digest_size_bytes) {
        return IM_ERR_INVALID_PARAM;
    }
    length_size = dev->length_size_bytes;
    tail_size = dev->tail_size_bytes;
    memset(&dev->tail[tail_size], 0, dev->block_size_bytes - tail_size);
    dev->tail[tail_size] = 0x80U;
    tail_size++;

    if (tail_size > (dev->block_size_bytes - length_size)) {
        ret = hash_submit_blocks(dev, dev->tail, dev->block_size_bytes);
        if (ret != IM_OK) {
            return ret;
        }
        memset(dev->tail, 0, dev->block_size_bytes);
    }
    hash_write_length(dev, dev->tail);

    ret = hash_submit_blocks(dev, dev->tail, dev->block_size_bytes);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_hash_digest_read(&dev->hal_handle,
                               dev->digest_words,
                               dev->digest_size_bytes / sizeof(uint32_t));
    if (ret != IM_OK) {
        return hash_recover(dev, ret);
    }
    hash_words_to_digest(dev->digest_words,
                         dev->digest_size_bytes / sizeof(uint32_t),
                         digest);

    dev->message_active = false;
    dev->tail_size_bytes = 0U;
    dev->total_size_bytes = 0U;
    dev->state = IM_HASH_STATE_READY;
    return IM_OK;
}

error_code_t im_hash_digest(im_hash_t *dev,
                            const uint8_t *data,
                            size_t length,
                            uint8_t *digest,
                            size_t digest_size,
                            uint32_t timeout_ms)
{
    error_code_t ret;

    if (dev == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    ret = im_hash_begin(dev);
    if (ret == IM_OK) {
        dev->active_timeout_ms = (timeout_ms != 0U) ?
                                 timeout_ms : HASH_DEFAULT_TIMEOUT_MS;
        ret = im_hash_update(dev, data, length);
    }
    if (ret == IM_OK) {
        ret = im_hash_final(dev, digest, digest_size);
    }
    dev->active_timeout_ms = HASH_DEFAULT_TIMEOUT_MS;
    return ret;
}

error_code_t im_hash_deinit(im_hash_t *dev)
{
    error_code_t ret;
    error_code_t cleanup_ret;
    error_code_t callback_ret;
    error_code_t user_data_ret;

    if (dev == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    if (!dev->in_use && (dev->state == IM_HASH_STATE_RESET)) {
        return IM_OK;
    }

    cleanup_ret = IM_OK;
    if (dev->message_active || (dev->state == IM_HASH_STATE_WAITING)) {
        cleanup_ret = hal_hash_abort(&dev->hal_handle);
        dev->message_active = false;
    }

    hash_irq_close(dev);
    user_data_ret = hal_hash_user_data_set(&dev->hal_handle, NULL);
    callback_ret = hal_hash_callback_register(&dev->hal_handle,
                                              HAL_HASH_CALLBACK_DMA_DONE,
                                              NULL);
    ret = hal_hash_deinit(&dev->hal_handle);
    if ((callback_ret != IM_OK) && (ret == IM_OK)) {
        ret = callback_ret;
    }
    if ((user_data_ret != IM_OK) && (ret == IM_OK)) {
        ret = user_data_ret;
    }
    if ((cleanup_ret != IM_OK) && (ret == IM_OK)) {
        ret = cleanup_ret;
    }
    if (ret != IM_OK) {
        dev->state = IM_HASH_STATE_ERROR;
        dev->completion_status = ret;
        return ret;
    }

    os_thread_waiter_init(&dev->waiter);
    dev->state = IM_HASH_STATE_RESET;
    dev->in_use = false;
    dev->completion_status = IM_ERR_NOT_READY;
    dev->message_active = false;
    dev->total_size_bytes = 0U;
    dev->active_timeout_ms = 0U;
    dev->block_size_bytes = 0U;
    dev->digest_size_bytes = 0U;
    dev->length_size_bytes = 0U;
    dev->tail_size_bytes = 0U;
    return IM_OK;
}
