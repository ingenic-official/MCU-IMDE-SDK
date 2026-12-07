#include "im_aes.h"

#include <limits.h>
#include <string.h>

#include "im_cache.h"
#include "im_config.h"
#include "im_irq.h"
#include "im_log.h"
#include "im_mmio.h"

#define AES_DEFAULT_IRQ_NAME       "im_aes"
#define AES_DEFAULT_TIMEOUT_MS     100U

static bool aes_is_ready_for_init(const im_aes_t *dev)
{
    return (dev != NULL) && !dev->in_use && (dev->state == IM_AES_STATE_RESET);
}

static uint32_t aes_effective_timeout(const im_aes_t *dev)
{
    if ((dev != NULL) && (dev->active_timeout_ms != 0U)) {
        return dev->active_timeout_ms;
    }

    return AES_DEFAULT_TIMEOUT_MS;
}

static uint32_t aes_timeout_ms_to_us(uint32_t timeout_ms)
{
    if (timeout_ms > (UINT32_MAX / 1000U)) {
        return UINT32_MAX;
    }

    return timeout_ms * 1000U;
}

static hal_aes_key_length_t aes_key_length_from_bytes(size_t key_size_bytes)
{
    switch (key_size_bytes) {
    case 16U:
        return HAL_AES_KEY_LENGTH_128;
    case 24U:
        return HAL_AES_KEY_LENGTH_192;
    case 32U:
        return HAL_AES_KEY_LENGTH_256;
    default:
        return HAL_AES_KEY_LENGTH_128;
    }
}

static void aes_waiter_reset(im_aes_t *dev)
{
    dev->completion_status = IM_ERR_NOT_READY;
}

static void aes_done_callback(hal_aes_handle_t *haes,
                              error_code_t status,
                              void *user_data)
{
    im_aes_t *dev = (im_aes_t *)user_data;

    if ((dev == NULL) || (haes != &dev->hal_handle) ||
        !dev->irq_enabled || !dev->request_active ||
        (dev->state != IM_AES_STATE_WAITING)) {
        return;
    }

    dev->completion_status = status;
    os_thread_waiter_wakeup(&dev->waiter);
}

static void aes_irq_entry(uint32_t irq_id, void *user_data)
{
    im_aes_t *dev = (im_aes_t *)user_data;

    (void)irq_id;
    if ((dev == NULL) || !dev->irq_enabled ||
        (dev->state == IM_AES_STATE_RESET)) {
        return;
    }

    hal_aes_irq_handler(&dev->hal_handle);
}

static error_code_t aes_irq_open(im_aes_t *dev)
{
    const char *irq_name;
    error_code_t ret;

    if (dev->config.irq_id != (uint32_t)IRQ_AES) {
        return IM_ERR_INVALID_PARAM;
    }

    irq_name = (dev->config.irq_name != NULL) ?
               dev->config.irq_name : AES_DEFAULT_IRQ_NAME;
    ret = sys_irq_request(dev->config.irq_id,
                         aes_irq_entry,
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

static void aes_irq_close(im_aes_t *dev)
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

static error_code_t aes_recover(im_aes_t *dev, error_code_t reason)
{
    error_code_t ret;

    if (dev == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    dev->state = IM_AES_STATE_TIMEOUT;
    dev->request_active = false;
    ret = hal_aes_abort(&dev->hal_handle);
    if (ret != IM_OK) {
        dev->state = IM_AES_STATE_ERROR;
        dev->completion_status = ret;
        return ret;
    }

    dev->state = IM_AES_STATE_READY;
    dev->completion_status = reason;
    return reason;
}

static error_code_t aes_wait_phase(im_aes_t *dev)
{
    int wait_result;
    error_code_t status;

    wait_result = os_thread_waiter_wait_timeout(&dev->waiter,
                                             aes_effective_timeout(dev));
    if (wait_result != 0) {
        return aes_recover(dev, IM_ERR_TIMEOUT);
    }

    status = dev->completion_status;
    if (status != IM_OK) {
        return aes_recover(dev, status);
    }

    dev->state = IM_AES_STATE_READY;
    return IM_OK;
}

static bool aes_direction_is_valid(im_aes_direction_t direction)
{
    return (direction == IM_AES_DIRECTION_ENCRYPT) ||
           (direction == IM_AES_DIRECTION_DECRYPT);
}

static bool aes_mode_is_valid(im_aes_mode_t mode)
{
    return (mode == IM_AES_MODE_ECB) ||
           (mode == IM_AES_MODE_CBC) ||
           (mode == IM_AES_MODE_CTR);
}

static bool aes_key_source_is_valid(im_aes_key_source_t key_source)
{
    return (key_source == IM_AES_KEY_SOURCE_SOFTWARE) ||
           (key_source == IM_AES_KEY_SOURCE_EFUSE);
}

static error_code_t aes_request_validate(const im_aes_request_t *request)
{
    if ((request == NULL) ||
        !aes_direction_is_valid(request->direction) ||
        !aes_mode_is_valid(request->mode) ||
        !aes_key_source_is_valid(request->key_source)) {
        return IM_ERR_INVALID_PARAM;
    }

    if (request->segments != NULL) {
        uint32_t index;

        if (request->segment_count == 0U) {
            return IM_ERR_INVALID_PARAM;
        }
        for (index = 0U; index < request->segment_count; index++) {
            const im_aes_segment_t *segment = &request->segments[index];

            if ((segment->input == NULL) || (segment->output == NULL) ||
                (segment->length_bytes == 0U) ||
                ((segment->length_bytes % IM_AES_BLOCK_SIZE_BYTES) != 0U)) {
                return IM_ERR_INVALID_PARAM;
            }
        }
    } else if ((request->input == NULL) || (request->output == NULL) ||
               (request->length_bytes == 0U) ||
               ((request->length_bytes % IM_AES_BLOCK_SIZE_BYTES) != 0U)) {
        return IM_ERR_INVALID_PARAM;
    }

    if ((request->mode == IM_AES_MODE_CBC) && (request->iv == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }

    if (request->key_source == IM_AES_KEY_SOURCE_SOFTWARE) {
        if ((request->key == NULL) ||
            ((request->key_size_bytes != 16U) &&
             (request->key_size_bytes != 24U) &&
             (request->key_size_bytes != 32U))) {
            return IM_ERR_INVALID_PARAM;
        }
    } else {
        if ((request->key_size_bytes == 0U) && (request->key != NULL)) {
            return IM_ERR_INVALID_PARAM;
        }
        if ((request->key != NULL) && (request->key_size_bytes != 16U)) {
            return IM_ERR_INVALID_PARAM;
        }
        if ((request->key == NULL) &&
            (request->key_size_bytes != 16U) &&
            (request->key_size_bytes != 24U) &&
            (request->key_size_bytes != 32U)) {
            return IM_ERR_INVALID_PARAM;
        }
    }

    return IM_OK;
}

static error_code_t aes_request_snapshot(im_aes_t *dev,
                                         const im_aes_request_t *request,
                                         uint32_t timeout_ms)
{
    error_code_t ret;

    ret = aes_request_validate(request);
    if (ret != IM_OK) {
        return ret;
    }

    dev->input = request->input;
    dev->output = request->output;
    dev->total_bytes = request->length_bytes;
    dev->segments = request->segments;
    dev->segment_count = request->segment_count;
    dev->segment_index = 0U;
    dev->offset_bytes = 0U;
    dev->direction = request->direction;
    dev->mode = request->mode;
    dev->key_source = request->key_source;
    dev->key_size_bytes = request->key_size_bytes;
    dev->efuse_key_mode = request->efuse_key_mode;
    dev->id_fusion_enable = request->id_fusion_enable;
    dev->efuse_reg_key_enable = (request->key_source == IM_AES_KEY_SOURCE_EFUSE) &&
                                (request->key != NULL) &&
                                (request->key_size_bytes == 16U);
    dev->active_timeout_ms = (timeout_ms != 0U) ? timeout_ms : AES_DEFAULT_TIMEOUT_MS;
    dev->completion_status = IM_ERR_NOT_READY;
    dev->request_active = true;

    (void)memset(dev->key, 0, sizeof(dev->key));
    if (request->key_source == IM_AES_KEY_SOURCE_SOFTWARE) {
        (void)memcpy(dev->key, request->key, request->key_size_bytes);
    } else if (dev->efuse_reg_key_enable) {
        (void)memcpy(dev->key, request->key, request->key_size_bytes);
    }
    if (request->mode == IM_AES_MODE_CBC) {
        (void)memcpy(dev->working_iv, request->iv, IM_AES_IV_SIZE_BYTES);
    } else {
        (void)memset(dev->working_iv, 0, sizeof(dev->working_iv));
    }

    dev->ctr_nonce = NULL;
    dev->working_ctr_address = 0U;
    if (request->mode == IM_AES_MODE_CTR) {
        dev->ctr_nonce = request->nonce;
        dev->working_ctr_address = request->ctr_address;
    }

    return IM_OK;
}

static error_code_t aes_start_efuse_key_read(im_aes_t *dev)
{
    hal_aes_efuse_request_t request;
    error_code_t ret;

    request.efuse_key_mode = dev->efuse_key_mode;
    request.id_fusion_enable = dev->id_fusion_enable;
    request.use_efuse_key = true;

    aes_waiter_reset(dev);
    dev->state = IM_AES_STATE_WAITING;
    ret = hal_aes_efuse_key_read_start(&dev->hal_handle, &request);
    if (ret != IM_OK) {
        dev->state = IM_AES_STATE_READY;
        return ret;
    }

    return aes_wait_phase(dev);
}

static error_code_t aes_start_efuse_id_read(im_aes_t *dev)
{
    hal_aes_efuse_request_t request;
    error_code_t ret;

    request.efuse_key_mode = dev->efuse_key_mode;
    request.id_fusion_enable = true;
    request.use_efuse_key = true;

    aes_waiter_reset(dev);
    dev->state = IM_AES_STATE_WAITING;
    ret = hal_aes_efuse_id_read_start(&dev->hal_handle, &request);
    if (ret != IM_OK) {
        dev->state = IM_AES_STATE_READY;
        return ret;
    }

    return aes_wait_phase(dev);
}

static error_code_t aes_prepare_efuse_state(im_aes_t *dev)
{
    error_code_t ret;

    if (dev->key_source != IM_AES_KEY_SOURCE_EFUSE) {
        return IM_OK;
    }

    /*
     * Do not issue ASCR.CLR on the EFUSE reset-read path. On this hardware
     * ASCR.CLR also invalidates the reset-loaded EKEY state; the next wait
     * for EKEY_RSTD would then time out even though ASSR.EKEY_RSTD was set
     * before the operation.
     */
    ret = hal_aes_efuse_reset_read_wait(&dev->hal_handle,
                                        aes_timeout_ms_to_us(aes_effective_timeout(dev)));
    if (ret == IM_OK) {
        /* Reset-read has loaded both user_key and chip_id when requested. */
        return IM_OK;
    }
    if ((ret != IM_ERR_NOT_READY) && (ret != IM_ERR_TIMEOUT)) {
        return ret;
    }

    /* After EKEY_CLR or reset-read timeout, use the explicit EFUSE-read path. */
    ret = aes_start_efuse_key_read(dev);
    if (ret != IM_OK) {
        return ret;
    }

    if (dev->id_fusion_enable) {
        ret = aes_start_efuse_id_read(dev);
        if (ret != IM_OK) {
            return ret;
        }
    }

    return IM_OK;
}

static void aes_copy_dma_words(uint8_t *dst,
                               const uint8_t *src,
                               size_t size_bytes,
                               hal_aes_endian_t endian)
{
    size_t offset;

    if (endian == HAL_AES_ENDIAN_LITTLE) {
        (void)memcpy(dst, src, size_bytes);
        return;
    }

    for (offset = 0U; offset < size_bytes; offset += sizeof(uint32_t)) {
        dst[offset] = src[offset + 3U];
        dst[offset + 1U] = src[offset + 2U];
        dst[offset + 2U] = src[offset + 1U];
        dst[offset + 3U] = src[offset];
    }
}

static void aes_update_cbc_iv(im_aes_t *dev, uint32_t size_bytes)
{
    const uint8_t *next_iv;

    if (dev->mode != IM_AES_MODE_CBC) {
        return;
    }

    if (dev->direction == IM_AES_DIRECTION_ENCRYPT) {
        next_iv = &dev->output[dev->offset_bytes + size_bytes - IM_AES_IV_SIZE_BYTES];
    } else {
        next_iv = &dev->input[dev->offset_bytes + size_bytes - IM_AES_IV_SIZE_BYTES];
    }
    (void)memcpy(dev->working_iv, next_iv, IM_AES_IV_SIZE_BYTES);
}

/*
 * CTR has no chaining state, but ASADDR is written once per DMA segment: the
 * next segment has to continue where this one stopped, otherwise the counter
 * restarts and the keystream is reused. ASADDR advances by one AES block per
 * processed block, so the segment's byte count is exactly the delta.
 */
static void aes_update_ctr_address(im_aes_t *dev, uint32_t size_bytes)
{
    if (dev->mode != IM_AES_MODE_CTR) {
        return;
    }

    dev->working_ctr_address += size_bytes;
}

/** @brief Fill the HAL segment descriptor from the active request parameters. */
static void aes_build_segment(im_aes_t *dev,
                              uintptr_t src_phys_addr,
                              uintptr_t dst_phys_addr,
                              uint32_t size_bytes,
                              hal_aes_dma_segment_t *segment)
{
    (void)memset(segment, 0, sizeof(*segment));
    segment->direction = (dev->direction == IM_AES_DIRECTION_DECRYPT) ?
                         HAL_AES_DIRECTION_DECRYPT : HAL_AES_DIRECTION_ENCRYPT;
    segment->mode = (dev->mode == IM_AES_MODE_CBC) ? HAL_AES_MODE_CBC : HAL_AES_MODE_ECB;
    if (dev->mode == IM_AES_MODE_CTR) {
        segment->mode = HAL_AES_MODE_CTR;
    }
    segment->key_source = (dev->key_source == IM_AES_KEY_SOURCE_EFUSE) ?
                          HAL_AES_KEY_SOURCE_EFUSE : HAL_AES_KEY_SOURCE_SOFTWARE;
    if ((dev->key_source == IM_AES_KEY_SOURCE_EFUSE) && dev->efuse_reg_key_enable) {
        /* EFUSE key plus the 128-bit register key forms AES-256. */
        segment->key_length = HAL_AES_KEY_LENGTH_256;
        segment->key = dev->key;
        segment->key_size_bytes = 16U;
    } else if (dev->key_source == IM_AES_KEY_SOURCE_SOFTWARE) {
        segment->key_length = aes_key_length_from_bytes(dev->key_size_bytes);
        segment->key = dev->key;
        segment->key_size_bytes = dev->key_size_bytes;
    } else {
        /* Pure EFUSE mode uses the key selected in the AES hardware. */
        segment->key_length = aes_key_length_from_bytes(dev->key_size_bytes);
        segment->key = NULL;
        segment->key_size_bytes = 0U;
    }
    segment->efuse_key_mode = dev->efuse_key_mode;
    segment->id_fusion_enable = dev->id_fusion_enable;
    segment->iv = (dev->mode == IM_AES_MODE_CBC) ? dev->working_iv : NULL;
    hal_aes_dma_segment_set_ctr_params(
        segment,
        (dev->mode == IM_AES_MODE_CTR) ? dev->ctr_nonce : NULL,
        dev->working_ctr_address);
    segment->src_phys_addr = src_phys_addr;
    segment->dst_phys_addr = dst_phys_addr;
    segment->byte_count = size_bytes;
}

#if CONFIG_MIDDLEWARE_AES_REG_WINDOW_PDMA
static void aes_dma_window_done(im_dma_t *dma,
                                error_code_t status,
                                void *user_data)
{
    im_aes_t *dev = (im_aes_t *)user_data;

    (void)dma;
    if (dev == NULL) {
        return;
    }

    dev->dma_status = status;
    os_thread_waiter_wakeup(&dev->dma_waiter);
}

static error_code_t aes_wait_dma_window(im_aes_t *dev)
{
    if (os_thread_waiter_wait_timeout(&dev->dma_waiter,
                                   aes_effective_timeout(dev)) != 0) {
        return IM_ERR_TIMEOUT;
    }

    return (error_code_t)dev->dma_status;
}
#endif /* CONFIG_MIDDLEWARE_AES_REG_WINDOW_PDMA */

/**
 * @brief Start one segment and wait for it.
 *
 * hal_aes_dma_segment_prepare() arms the AES block and hands back the
 * ASSA/ASSTC/ASDA/ASDTC/ASBNUM window. With MIDDLEWARE_AES_REG_WINDOW_PDMA the
 * IM DMA (PDMA) middleware writes that window in register order and this task
 * waits for the PDMA completion; without it the CPU writes the same window
 * through hal_aes_dma_segment_window_write(). Either way the window is complete
 * before hal_aes_dma_segment_kick() starts the AES DMA engine, and the AES
 * DMA-done interrupt then completes the phase through the middleware waiter.
 */
static error_code_t aes_start_segment(im_aes_t *dev,
                                      const hal_aes_dma_segment_t *segment)
{
    error_code_t ret;

    ret = hal_aes_dma_segment_prepare(&dev->hal_handle, segment, &dev->dma_window);
    if (ret != IM_OK) {
        return ret;
    }

#if CONFIG_MIDDLEWARE_AES_REG_WINDOW_PDMA
    dev->dma_status = IM_ERR_NOT_READY;
    sys_cache_data_clean_by_addr(dev->dma_window.words,
                                sizeof(dev->dma_window.words));
    ret = im_dma_start(&dev->dma,
                       dev->dma_window.words,
                       (void *)dev->dma_window.address,
                       HAL_AES_DMA_SEGMENT_WINDOW_BYTES);
    if (ret == IM_OK) {
        ret = aes_wait_dma_window(dev);
    }
    if (ret != IM_OK) {
        (void)im_dma_stop(&dev->dma);
        return ret;
    }
#else
    /*
     * No PDMA: the window is handed to HAL and written by the CPU directly
     * (register order, ADDR before TC), with HAL issuing the write barrier as
     * well, so the middleware touches no registers and embeds no barrier
     * instruction. It is only five words, cheaper than starting a DMA, and it
     * stops claiming a PDMA channel.
     */
    ret = hal_aes_dma_segment_window_write(&dev->hal_handle, &dev->dma_window);
    if (ret != IM_OK) {
        return ret;
    }
#endif /* CONFIG_MIDDLEWARE_AES_REG_WINDOW_PDMA */

    aes_waiter_reset(dev);
    dev->state = IM_AES_STATE_WAITING;
    ret = hal_aes_dma_segment_kick(&dev->hal_handle);
    if (ret != IM_OK) {
        dev->state = IM_AES_STATE_READY;
        return ret;
    }

    return aes_wait_phase(dev);
}

static error_code_t aes_submit_dma_segment(im_aes_t *dev, uint32_t size_bytes)
{
    hal_aes_dma_segment_t segment;
    uintptr_t src_phys_addr;
    uintptr_t dst_phys_addr;
    error_code_t ret;

    if ((dev == NULL) || (size_bytes == 0U) ||
        ((size_bytes % IM_AES_BLOCK_SIZE_BYTES) != 0U)) {
        return IM_ERR_INVALID_PARAM;
    }

    aes_copy_dma_words(dev->config.dma_input_buffer,
                       &dev->input[dev->offset_bytes],
                       size_bytes,
                       dev->config.hal_config.input_endian);
    sys_cache_data_clean_by_addr(dev->config.dma_input_buffer, size_bytes);
    sys_cache_data_clean_invalidate_by_addr(dev->config.dma_output_buffer, size_bytes);

    src_phys_addr = im_mmio_virt_to_phys(dev->config.dma_input_buffer);
    dst_phys_addr = im_mmio_virt_to_phys(dev->config.dma_output_buffer);
    if ((src_phys_addr != (uintptr_t)(uint32_t)src_phys_addr) ||
        (dst_phys_addr != (uintptr_t)(uint32_t)dst_phys_addr)) {
        return IM_ERR_INVALID_PARAM;
    }

    aes_build_segment(dev, src_phys_addr, dst_phys_addr, size_bytes, &segment);
    ret = aes_start_segment(dev, &segment);
    if (ret != IM_OK) {
        return ret;
    }

    sys_cache_data_invalidate_by_addr(dev->config.dma_output_buffer, size_bytes);
    aes_copy_dma_words(&dev->output[dev->offset_bytes],
                       dev->config.dma_output_buffer,
                       size_bytes,
                       dev->config.hal_config.output_endian);
    aes_update_cbc_iv(dev, size_bytes);
    aes_update_ctr_address(dev, size_bytes);
    dev->offset_bytes += size_bytes;
    return IM_OK;
}

static void aes_update_cbc_iv_from_dma_buffer(im_aes_t *dev,
                                              const uint8_t *buffer,
                                              size_t size_bytes,
                                              hal_aes_endian_t endian)
{
    const uint8_t *tail;
    size_t offset;

    if (dev->mode != IM_AES_MODE_CBC) {
        return;
    }

    tail = &buffer[size_bytes - IM_AES_IV_SIZE_BYTES];
    if (endian == HAL_AES_ENDIAN_LITTLE) {
        (void)memcpy(dev->working_iv, tail, IM_AES_IV_SIZE_BYTES);
        return;
    }

    for (offset = 0U; offset < IM_AES_IV_SIZE_BYTES; offset += sizeof(uint32_t)) {
        dev->working_iv[offset] = tail[offset + 3U];
        dev->working_iv[offset + 1U] = tail[offset + 2U];
        dev->working_iv[offset + 2U] = tail[offset + 1U];
        dev->working_iv[offset + 3U] = tail[offset];
    }
}

/** @brief Run one scatter segment directly on caller-owned DMA buffers. */
static error_code_t aes_submit_scatter_segment(im_aes_t *dev,
                                               const im_aes_segment_t *scatter)
{
    hal_aes_dma_segment_t segment;
    uintptr_t src_phys_addr;
    uintptr_t dst_phys_addr;
    error_code_t ret;

    src_phys_addr = im_mmio_virt_to_phys(scatter->input);
    dst_phys_addr = im_mmio_virt_to_phys(scatter->output);
    if ((src_phys_addr != (uintptr_t)(uint32_t)src_phys_addr) ||
        (dst_phys_addr != (uintptr_t)(uint32_t)dst_phys_addr)) {
        return IM_ERR_INVALID_PARAM;
    }

    /* The AES DMA reads the input and writes the output directly. */
    sys_cache_data_clean_by_addr(scatter->input, scatter->length_bytes);
    sys_cache_data_clean_invalidate_by_addr(scatter->output, scatter->length_bytes);

    aes_build_segment(dev, src_phys_addr, dst_phys_addr,
                      (uint32_t)scatter->length_bytes, &segment);
    ret = aes_start_segment(dev, &segment);
    if (ret != IM_OK) {
        return ret;
    }

    sys_cache_data_invalidate_by_addr(scatter->output, scatter->length_bytes);
    if (dev->direction == IM_AES_DIRECTION_DECRYPT) {
        aes_update_cbc_iv_from_dma_buffer(dev, scatter->input,
                                          scatter->length_bytes,
                                          dev->config.hal_config.input_endian);
    } else {
        aes_update_cbc_iv_from_dma_buffer(dev, scatter->output,
                                          scatter->length_bytes,
                                          dev->config.hal_config.output_endian);
    }
    aes_update_ctr_address(dev, (uint32_t)scatter->length_bytes);
    return IM_OK;
}

/** @brief Walk a scatter request segment by segment. */
static error_code_t aes_process_scatter_request(im_aes_t *dev)
{
    error_code_t ret;

    for (dev->segment_index = 0U; dev->segment_index < dev->segment_count;
         dev->segment_index++) {
        ret = aes_submit_scatter_segment(dev, &dev->segments[dev->segment_index]);
        if (ret != IM_OK) {
            if ((ret != IM_ERR_INVALID_PARAM) && (ret != IM_ERR_UNSUPPORTED)) {
                IM_LOGE("im_aes: segment %u failed ret=%d",
                        (unsigned int)dev->segment_index, (int)ret);
            }
            return ret;
        }
    }

    return IM_OK;
}

static error_code_t aes_process_request(im_aes_t *dev)
{
    size_t remaining;
    uint32_t transfer_size;
    error_code_t ret;

    ret = aes_prepare_efuse_state(dev);
    if (ret != IM_OK) {
        return ret;
    }

    if (dev->segments != NULL) {
        return aes_process_scatter_request(dev);
    }

    while (dev->offset_bytes < dev->total_bytes) {
        remaining = dev->total_bytes - dev->offset_bytes;
        transfer_size = dev->config.dma_buffer_size;
        if ((size_t)transfer_size > remaining) {
            transfer_size = (uint32_t)remaining;
        }
        transfer_size -= transfer_size % IM_AES_BLOCK_SIZE_BYTES;
        if (transfer_size == 0U) {
            return IM_ERR_INVALID_PARAM;
        }

        ret = aes_submit_dma_segment(dev, transfer_size);
        if (ret != IM_OK) {
            if ((ret != IM_ERR_INVALID_PARAM) && (ret != IM_ERR_UNSUPPORTED)) {
                IM_LOGE("im_aes: segment %u failed ret=%d",
                        (unsigned int)(dev->offset_bytes /
                                       dev->config.dma_buffer_size), (int)ret);
            }
            return ret;
        }
    }

    return IM_OK;
}

void im_aes_config_struct_init(im_aes_config_t *config)
{
    if (config == NULL) {
        return;
    }

    (void)memset(config, 0, sizeof(*config));
    hal_aes_config_struct_init(&config->hal_config);
    config->dma_buffer_size = IM_AES_DEFAULT_DMA_BUFFER_SIZE;
    config->irq_id = (uint32_t)IRQ_AES;
    config->irq_name = AES_DEFAULT_IRQ_NAME;
}

error_code_t im_aes_init(im_aes_t *dev, const im_aes_config_t *config)
{
    error_code_t ret;

    if ((dev == NULL) || (config == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }
    if (!aes_is_ready_for_init(dev)) {
        return IM_ERR_BUSY;
    }
    if ((config->dma_input_buffer == NULL) ||
        (config->dma_output_buffer == NULL) ||
        (config->dma_buffer_size < IM_AES_BLOCK_SIZE_BYTES) ||
        ((config->dma_buffer_size % IM_AES_BLOCK_SIZE_BYTES) != 0U) ||
        (((uintptr_t)config->dma_input_buffer % IM_AES_DMA_BUFFER_ALIGN_BYTES) != 0U) ||
        (((uintptr_t)config->dma_output_buffer % IM_AES_DMA_BUFFER_ALIGN_BYTES) != 0U) ||
        (config->irq_id != (uint32_t)IRQ_AES)) {
        return IM_ERR_INVALID_PARAM;
    }

    dev->config = *config;
    dev->state = IM_AES_STATE_RESET;
    dev->completion_status = IM_ERR_NOT_READY;
    dev->request_active = false;
    dev->active_timeout_ms = AES_DEFAULT_TIMEOUT_MS;
    os_thread_waiter_init(&dev->waiter);
    os_thread_waiter_init(&dev->dma_waiter);

    ret = hal_aes_init(&dev->hal_handle, &dev->config.hal_config);
    if (ret != IM_OK) {
        dev->state = IM_AES_STATE_RESET;
        return ret;
    }

    ret = hal_aes_user_data_set(&dev->hal_handle, dev);
    if (ret != IM_OK) {
        (void)hal_aes_deinit(&dev->hal_handle);
        dev->state = IM_AES_STATE_RESET;
        return ret;
    }

    ret = hal_aes_callback_register(&dev->hal_handle,
                                    HAL_AES_CALLBACK_DMA_DONE,
                                    aes_done_callback);
    if (ret == IM_OK) {
        ret = hal_aes_callback_register(&dev->hal_handle,
                                        HAL_AES_CALLBACK_EKEYRD_DONE,
                                        aes_done_callback);
    }
    if (ret == IM_OK) {
        ret = hal_aes_callback_register(&dev->hal_handle,
                                        HAL_AES_CALLBACK_EIDRD_DONE,
                                        aes_done_callback);
    }
    if (ret != IM_OK) {
        (void)hal_aes_deinit(&dev->hal_handle);
        dev->state = IM_AES_STATE_RESET;
        return ret;
    }

    ret = aes_irq_open(dev);
    if (ret != IM_OK) {
        (void)hal_aes_deinit(&dev->hal_handle);
        dev->state = IM_AES_STATE_RESET;
        return ret;
    }

#if CONFIG_MIDDLEWARE_AES_REG_WINDOW_PDMA
    /*
     * Every segment's register window is written through the IM DMA middleware:
     * memory -> AES registers, 32-bit units, auto request. That middleware owns
     * the PDMA IRQ lines and reports completion through aes_dma_window_done().
     * With the option disabled the window is written by the CPU through HAL
     * instead (see aes_start_segment() and hal_aes_dma_segment_window_write()),
     * so no PDMA channel is requested here and AES init cannot fail with
     * IM_ERR_BUSY because heavy PDMA users hold the channels.
     */
    ret = im_dma_request(&dev->dma,
                         HAL_DMA_REQUEST_MEM,
                         IM_DMA_BUS_WIDTH_32BIT,
                         sizeof(uint32_t),
                         aes_dma_window_done,
                         dev);
    if (ret != IM_OK) {
        aes_irq_close(dev);
        (void)hal_aes_deinit(&dev->hal_handle);
        dev->state = IM_AES_STATE_RESET;
        return ret;
    }
#endif

    dev->state = IM_AES_STATE_READY;
    dev->in_use = true;
    return IM_OK;
}

error_code_t im_aes_crypt(im_aes_t *dev,
                          const im_aes_request_t *request,
                          uint32_t timeout_ms)
{
    error_code_t ret;

    if (dev == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    if (!dev->in_use || (dev->state != IM_AES_STATE_READY)) {
        return IM_ERR_NOT_READY;
    }

    ret = aes_request_snapshot(dev, request, timeout_ms);
    if (ret != IM_OK) {
        return ret;
    }

    ret = aes_process_request(dev);
    if (ret != IM_OK) {
        /*
         * HAL validates feature support and mode-specific parameters before
         * touching the AES block. Do not run abort recovery for that pre-start
         * validation path.
         */
        if ((ret != IM_ERR_UNSUPPORTED) && (ret != IM_ERR_INVALID_PARAM) &&
            ((dev->state == IM_AES_STATE_WAITING) || dev->request_active)) {
            ret = aes_recover(dev, ret);
        }
    }

    dev->request_active = false;
    dev->input = NULL;
    dev->output = NULL;
    dev->total_bytes = 0U;
    dev->offset_bytes = 0U;
    dev->segments = NULL;
    dev->segment_count = 0U;
    dev->segment_index = 0U;
    dev->active_timeout_ms = AES_DEFAULT_TIMEOUT_MS;
    if (dev->state != IM_AES_STATE_ERROR) {
        dev->state = IM_AES_STATE_READY;
    }
    return ret;
}

error_code_t im_aes_deinit(im_aes_t *dev)
{
    error_code_t ret;
    error_code_t cleanup_ret;
    error_code_t callback_ret;
    error_code_t close_ret;
    error_code_t user_data_ret;

    if (dev == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    if (!dev->in_use && (dev->state == IM_AES_STATE_RESET)) {
        return IM_OK;
    }

    cleanup_ret = IM_OK;
    if (dev->request_active || (dev->state == IM_AES_STATE_WAITING)) {
        cleanup_ret = hal_aes_abort(&dev->hal_handle);
        dev->request_active = false;
    }
#if CONFIG_MIDDLEWARE_AES_REG_WINDOW_PDMA
    (void)im_dma_stop(&dev->dma);
#endif

    aes_irq_close(dev);
    user_data_ret = hal_aes_user_data_set(&dev->hal_handle, NULL);
    callback_ret = hal_aes_callback_register(&dev->hal_handle,
                                             HAL_AES_CALLBACK_DMA_DONE,
                                             NULL);
    if (callback_ret == IM_OK) {
        callback_ret = hal_aes_callback_register(&dev->hal_handle,
                                                 HAL_AES_CALLBACK_EKEYRD_DONE,
                                                 NULL);
    }
    if (callback_ret == IM_OK) {
        callback_ret = hal_aes_callback_register(&dev->hal_handle,
                                                 HAL_AES_CALLBACK_EIDRD_DONE,
                                                 NULL);
    }
    ret = hal_aes_deinit(&dev->hal_handle);
    if ((callback_ret != IM_OK) && (ret == IM_OK)) {
        ret = callback_ret;
    }
    if ((user_data_ret != IM_OK) && (ret == IM_OK)) {
        ret = user_data_ret;
    }
    if ((cleanup_ret != IM_OK) && (ret == IM_OK)) {
        ret = cleanup_ret;
    }
#if CONFIG_MIDDLEWARE_AES_REG_WINDOW_PDMA
    close_ret = im_dma_release(&dev->dma);
#else
    close_ret = IM_OK;
#endif
    if ((close_ret != IM_OK) && (ret == IM_OK)) {
        ret = close_ret;
    }
    if (ret != IM_OK) {
        dev->state = IM_AES_STATE_ERROR;
        dev->completion_status = ret;
        return ret;
    }

    os_thread_waiter_init(&dev->waiter);
    os_thread_waiter_init(&dev->dma_waiter);
    dev->state = IM_AES_STATE_RESET;
    dev->in_use = false;
    dev->completion_status = IM_ERR_NOT_READY;
    dev->request_active = false;
    dev->input = NULL;
    dev->output = NULL;
    dev->total_bytes = 0U;
    dev->offset_bytes = 0U;
    dev->segments = NULL;
    dev->segment_count = 0U;
    dev->segment_index = 0U;
    dev->active_timeout_ms = 0U;
    (void)memset(dev->key, 0, sizeof(dev->key));
    (void)memset(dev->working_iv, 0, sizeof(dev->working_iv));
    dev->ctr_nonce = NULL;
    dev->working_ctr_address = 0U;
    return IM_OK;
}
