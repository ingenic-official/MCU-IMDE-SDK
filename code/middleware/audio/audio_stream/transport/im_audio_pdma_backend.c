/**
 * @file im_audio_pdma_backend.c
 * @brief PDMA-backed audio stream implementation using the shared im_dma layer.
 */

#include "im_audio_pdma_backend.h"

#include <string.h>

#include "im_audio_stream.h"

#include "im_cache.h"
#include "im_check.h"
#include "im_time.h"

#define IM_AUDIO_PDMA_ERROR_FLAGS \
        (IM_AUDIO_STREAM_EVENT_FLAG_DISCONTINUITY | IM_AUDIO_STREAM_EVENT_FLAG_XRUN)
#define IM_AUDIO_PDMA_DTC_MAX (0x00FFFFFFU)

static bool im_audio_pdma_request_unit_is_valid(uint32_t unit_bytes)
{
    /*
     * This field is the fixed transfer unit passed to im_dma/TSZ. RDIL=3
     * (three bytes) is legal only as an autonomous request interval in the
     * PDMA descriptor format; it is not a representable fixed TSZ unit and
     * is therefore intentionally rejected here.
     */
    return (unit_bytes == 1U) || (unit_bytes == 2U) ||
           (unit_bytes == 4U) || (unit_bytes == 8U) ||
           (unit_bytes == 16U) || (unit_bytes == 32U) ||
           (unit_bytes == 64U) || (unit_bytes == 128U);
}

static error_code_t im_audio_pdma_bus_width_convert(uint32_t bus_width_bytes,
                                                     im_dma_bus_width_t *bus_width_out)
{
    switch (bus_width_bytes) {
    case 1U:
        *bus_width_out = IM_DMA_BUS_WIDTH_8BIT;
        return IM_OK;
    case 2U:
        *bus_width_out = IM_DMA_BUS_WIDTH_16BIT;
        return IM_OK;
    case 4U:
        *bus_width_out = IM_DMA_BUS_WIDTH_32BIT;
        return IM_OK;
    default:
        return IM_ERR_INVALID_PARAM;
    }
}

static bool im_audio_pdma_request_matches_direction(uint32_t request_id,
                                                     im_audio_dma_direction_t direction)
{
    if (direction == IM_AUDIO_DMA_MEMORY_TO_PERIPHERAL) {
        return (request_id == (uint32_t)HAL_DMA_REQUEST_AIC_TX) ||
               (request_id == (uint32_t)HAL_DMA_REQUEST_PWMA_TX);
    }
    if (direction == IM_AUDIO_DMA_PERIPHERAL_TO_MEMORY) {
        return (request_id == (uint32_t)HAL_DMA_REQUEST_AIC_RX) ||
               (request_id ==
                (uint32_t)HAL_DMA_REQUEST_AIC_RX_LOOPBACK);
    }
    return false;
}

static bool im_audio_pdma_buffer_range_is_valid(const im_audio_pdma_backend_t *backend,
                                                 const void *data,
                                                 uint32_t data_bytes)
{
    uintptr_t base;
    uintptr_t address;
    uintptr_t offset;

    if ((data == NULL) || (data_bytes == 0U)) {
        return false;
    }
    base = (uintptr_t)backend->buffer;
    address = (uintptr_t)data;
    if (address < base) {
        return false;
    }
    offset = address - base;
    return (offset <= (uintptr_t)backend->buffer_bytes) &&
           ((uintptr_t)data_bytes <= ((uintptr_t)backend->buffer_bytes - offset));
}

static error_code_t im_audio_pdma_start_segment(
    im_audio_pdma_backend_t *backend,
    uint32_t segment_index)
{
    const uintptr_t offset = (uintptr_t)segment_index * backend->period_bytes;
    void *peripheral = (void *)backend->peripheral_address;
    void *memory = (void *)((uintptr_t)backend->buffer + offset);
    void *src;
    void *dst;

    if ((segment_index >= backend->period_count) ||
        (offset >= backend->buffer_bytes)) {
        return IM_ERR_INVALID_PARAM;
    }
    if (backend->direction == IM_AUDIO_DMA_MEMORY_TO_PERIPHERAL) {
        src = memory;
        dst = peripheral;
    } else {
        src = peripheral;
        dst = memory;
    }
    backend->segment_index = segment_index;
    return im_dma_start(&backend->dma,
                        src,
                        dst,
                        backend->period_bytes);
}

static void im_audio_pdma_report_error(im_audio_pdma_backend_t *backend)
{
    backend->running = false;
    if (backend->error_cb != NULL) {
        backend->error_cb(backend->event_context,
                          IM_AUDIO_PDMA_ERROR_FLAGS);
    }
}

static void im_audio_pdma_callback(im_dma_t *dma,
                                    error_code_t status,
                                    void *user_context)
{
    im_audio_pdma_backend_t *backend = (im_audio_pdma_backend_t *)user_context;
    im_dma_event_info_t event;
    uint64_t timestamp_us;

    if ((backend == NULL) || (dma != &backend->dma) ||
        !backend->opened || !backend->running ||
        (backend->period_cb == NULL) || (backend->error_cb == NULL)) {
        return;
    }
    timestamp_us = sys_time_get_us();
    if ((status != IM_OK) || (im_dma_get_last_event(dma, &event) != IM_OK)) {
        im_audio_pdma_report_error(backend);
        return;
    }

    if (event.type == IM_DMA_EVENT_TRANSFER_COMPLETE) {
        const uint32_t completed = backend->segment_index;

        if (!backend->stop_requested) {
            const uint32_t next =
                (completed + 1U) % backend->period_count;
            const error_code_t ret =
                im_audio_pdma_start_segment(backend, next);

            if (ret != IM_OK) {
                im_audio_pdma_report_error(backend);
                return;
            }
        } else {
            backend->running = false;
        }
        backend->period_cb(backend->event_context,
                           completed,
                           timestamp_us);
        return;
    }
    im_audio_pdma_report_error(backend);
}

static error_code_t im_audio_pdma_prepare(void *backend_context,
                                           const im_audio_dma_endpoint_t *endpoint,
                                           im_audio_dma_direction_t direction,
                                           void *buffer,
                                           uint32_t period_bytes,
                                           uint32_t period_count,
                                           im_audio_dma_backend_period_cb_t period_cb,
                                           im_audio_dma_backend_error_cb_t error_cb,
                                           void *event_context,
                                           void **backend_state_out)
{
    im_audio_pdma_backend_t *backend = (im_audio_pdma_backend_t *)backend_context;
    im_dma_bus_width_t bus_width;
    uint32_t buffer_bytes;
    error_code_t ret;

    IM_PARAM_CHECK(backend != NULL);
    IM_PARAM_CHECK(endpoint != NULL);
    IM_PARAM_CHECK(buffer != NULL);
    IM_PARAM_CHECK(period_cb != NULL);
    IM_PARAM_CHECK(error_cb != NULL);
    IM_PARAM_CHECK(backend_state_out != NULL);
    *backend_state_out = NULL;

    if (!backend->initialized) {
        return IM_ERR_NOT_READY;
    }
    if (backend->opened) {
        return IM_ERR_BUSY;
    }
    if (!im_audio_pdma_request_matches_direction(endpoint->request_id,
                                                  direction) ||
        (endpoint->data_address == (uintptr_t)0U) ||
        !im_audio_pdma_request_unit_is_valid(endpoint->request_unit_bytes) ||
        (period_bytes == 0U) || (period_count == 0U) ||
        (period_count > IM_DMA_MAX_SEGMENT_COUNT) ||
        (((uintptr_t)buffer & (uintptr_t)(IM_CACHE_MAX_LINE_SIZE_BYTES - 1U)) != 0U) ||
        ((period_bytes % IM_CACHE_MAX_LINE_SIZE_BYTES) != 0U) ||
        (period_bytes > (UINT32_MAX / period_count))) {
        return IM_ERR_INVALID_PARAM;
    }

    /* DTC is a 24-bit field. For fixed TSZ transfers it counts units rather
     * than bytes, so validate the per-descriptor count before starting DMA. */
    if ((period_bytes / endpoint->request_unit_bytes) >
        IM_AUDIO_PDMA_DTC_MAX) {
        return IM_ERR_INVALID_PARAM;
    }

    ret = im_audio_pdma_bus_width_convert(endpoint->bus_width_bytes,
                                           &bus_width);
    if (ret != IM_OK) {
        return ret;
    }
    if ((endpoint->request_unit_bytes % endpoint->bus_width_bytes) != 0U ||
        (period_bytes % endpoint->request_unit_bytes) != 0U) {
        return IM_ERR_INVALID_PARAM;
    }

    buffer_bytes = period_bytes * period_count;
    if (endpoint->request_id > UINT8_MAX) {
        return IM_ERR_INVALID_PARAM;
    }
    backend->request_id = (uint8_t)endpoint->request_id;
    ret = im_dma_request(&backend->dma,
                         (hal_dma_request_t)backend->request_id,
                         bus_width,
                         endpoint->request_unit_bytes,
                         im_audio_pdma_callback,
                         backend);
    if (ret != IM_OK) {
        return ret;
    }

    backend->period_cb = period_cb;
    backend->error_cb = error_cb;
    backend->event_context = event_context;
    backend->buffer = buffer;
    backend->peripheral_address = endpoint->data_address;
    backend->buffer_bytes = buffer_bytes;
    backend->period_bytes = period_bytes;
    backend->period_count = period_count;
    backend->segment_index = 0U;
    backend->direction = direction;
    backend->opened = true;
    backend->running = false;
    backend->stop_requested = false;
    if (direction == IM_AUDIO_DMA_PERIPHERAL_TO_MEMORY) {
        sys_cache_data_clean_invalidate_by_addr(buffer, buffer_bytes);
    }

    *backend_state_out = backend;
    return IM_OK;
}

static error_code_t im_audio_pdma_start(void *backend_context,
                                         void *backend_state)
{
    im_audio_pdma_backend_t *backend = (im_audio_pdma_backend_t *)backend_context;
    error_code_t ret;

    IM_PARAM_CHECK(backend != NULL);
    IM_PARAM_CHECK(backend_state == backend);
    if (!backend->opened) {
        return IM_ERR_NOT_READY;
    }
    if (backend->running) {
        return IM_ERR_BUSY;
    }

    backend->running = true;
    backend->stop_requested = false;
    backend->segment_index = 0U;
    ret = im_audio_pdma_start_segment(backend, 0U);
    if (ret != IM_OK) {
        backend->running = false;
    }
    return ret;
}

static error_code_t im_audio_pdma_stop(void *backend_context,
                                        void *backend_state)
{
    im_audio_pdma_backend_t *backend = (im_audio_pdma_backend_t *)backend_context;
    error_code_t ret;

    IM_PARAM_CHECK(backend != NULL);
    IM_PARAM_CHECK(backend_state == backend);
    if (!backend->opened) {
        return IM_ERR_NOT_READY;
    }
    if (!backend->running) {
        return IM_OK;
    }

    /* The generic transport currently exposes an immediate stop boundary.
     * PWMA drains its FIFO after this call before disabling DMA_EN. */
    backend->stop_requested = true;
    ret = im_dma_stop(&backend->dma);
    if (ret == IM_OK) {
        backend->running = false;

        /* Stop feeding old signed-zero/audio
         * samples before the next playback lifecycle. */
        if (backend->request_id == (uint32_t)HAL_DMA_REQUEST_PWMA_TX) {
            (void)memset(backend->buffer, 0, backend->buffer_bytes);
            sys_cache_data_clean_by_addr(backend->buffer,
                                        backend->buffer_bytes);
        }
    }
    return ret;
}

static error_code_t im_audio_pdma_release(void *backend_context,
                                           void *backend_state)
{
    im_audio_pdma_backend_t *backend = (im_audio_pdma_backend_t *)backend_context;
    error_code_t ret;

    IM_PARAM_CHECK(backend != NULL);
    IM_PARAM_CHECK(backend_state == backend);
    if (!backend->opened) {
        return IM_OK;
    }
    if (backend->running) {
        return IM_ERR_BUSY;
    }
    ret = im_dma_release(&backend->dma);
    if (ret != IM_OK) {
        return ret;
    }

    memset(&backend->dma, 0, sizeof(backend->dma));
    backend->period_cb = NULL;
    backend->error_cb = NULL;
    backend->event_context = NULL;
    backend->buffer = NULL;
    backend->peripheral_address = (uintptr_t)0U;
    backend->buffer_bytes = 0U;
    backend->period_bytes = 0U;
    backend->period_count = 0U;
    backend->segment_index = 0U;
    backend->direction = IM_AUDIO_DMA_PERIPHERAL_TO_MEMORY;
    backend->request_id = 0U;
    backend->opened = false;
    backend->running = false;
    backend->stop_requested = false;
    return IM_OK;
}

static error_code_t im_audio_pdma_read_sync(void *backend_context,
                                             void *backend_state,
                                             void *data,
                                             uint32_t data_bytes)
{
    im_audio_pdma_backend_t *backend = (im_audio_pdma_backend_t *)backend_context;

    IM_PARAM_CHECK(backend != NULL);
    IM_PARAM_CHECK(backend_state == backend);
    if (!backend->opened) {
        return IM_ERR_NOT_READY;
    }
    if ((backend->direction != IM_AUDIO_DMA_PERIPHERAL_TO_MEMORY) ||
        !im_audio_pdma_buffer_range_is_valid(backend, data, data_bytes)) {
        return IM_ERR_INVALID_PARAM;
    }
    sys_cache_data_invalidate_by_addr(data, data_bytes);
    return IM_OK;
}

static error_code_t im_audio_pdma_write_sync(void *backend_context,
                                              void *backend_state,
                                              const void *data,
                                              uint32_t data_bytes)
{
    im_audio_pdma_backend_t *backend = (im_audio_pdma_backend_t *)backend_context;

    IM_PARAM_CHECK(backend != NULL);
    IM_PARAM_CHECK(backend_state == backend);
    if (!backend->opened) {
        return IM_ERR_NOT_READY;
    }
    if ((backend->direction != IM_AUDIO_DMA_MEMORY_TO_PERIPHERAL) ||
        !im_audio_pdma_buffer_range_is_valid(backend, data, data_bytes)) {
        return IM_ERR_INVALID_PARAM;
    }
    sys_cache_data_clean_by_addr(data, data_bytes);
    return IM_OK;
}

const im_audio_dma_backend_ops_t im_audio_pdma_backend_ops = {
    .prepare = im_audio_pdma_prepare,
    .start = im_audio_pdma_start,
    .stop = im_audio_pdma_stop,
    .release = im_audio_pdma_release,
    .read_sync = im_audio_pdma_read_sync,
    .write_sync = im_audio_pdma_write_sync,
};

error_code_t im_audio_pdma_backend_init(im_audio_pdma_backend_t *backend)
{
    IM_PARAM_CHECK(backend != NULL);

    memset(backend, 0, sizeof(*backend));
    backend->initialized = true;
    return IM_OK;
}
