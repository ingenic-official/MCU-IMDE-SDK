/**
 * @file im_audio_dma_transport.c
 * @brief generic DMA transport orchestration over a platform DMA backend.
 */

#include "im_audio_dma_transport.h"

#include "im_audio_stream.h"
#include "im_check.h"
#include "im_audio_util.h"

static bool im_audio_dma_backend_is_valid(const im_audio_dma_backend_ops_t *ops)
{
    return (ops != NULL) && (ops->prepare != NULL) &&
           (ops->start != NULL) && (ops->stop != NULL) &&
           (ops->release != NULL);
}

static bool im_audio_dma_u32_is_aligned(uint32_t value,
                                        uint32_t alignment)
{
    return (alignment != 0U) && ((value % alignment) == 0U);
}

static void im_audio_dma_backend_period_event(void *event_context,
                                              uint32_t completed_period_index,
                                              uint64_t timestamp_us)
{
    im_audio_dma_transport_t *transport = (im_audio_dma_transport_t *)event_context;
    im_audio_stream_period_event_t event;

    if ((transport == NULL) || (transport->stream == NULL)) {
        return;
    }

    event.completed_period_index = completed_period_index;
    event.timestamp_us = timestamp_us;
    if ((im_audio_stream_transport_period_complete(transport->stream,
                                                   &event) != IM_OK) &&
        (transport->stream->state != IM_AUDIO_STREAM_STATE_XRUN) &&
        (transport->stream->state != IM_AUDIO_STREAM_STATE_ERROR)) {
        (void)im_audio_stream_transport_error(
            transport->stream,
            IM_AUDIO_STREAM_EVENT_FLAG_XRUN);
    }
}

static void im_audio_dma_backend_error_event(void *event_context, uint32_t error_flags)
{
    im_audio_dma_transport_t *transport =
        (im_audio_dma_transport_t *)event_context;

    if ((transport == NULL) || (transport->stream == NULL) ||
        (error_flags == 0U)) {
        return;
    }
    (void)im_audio_stream_transport_error(transport->stream,
                                          error_flags);
}

static error_code_t im_audio_dma_prepare(void *context,
                                         const im_audio_stream_config_t *config,
                                         const im_audio_stream_layout_t *layout,
                                         const im_audio_stream_buffer_t *buffer)
{
    im_audio_dma_transport_t *transport = (im_audio_dma_transport_t *)context;
    im_audio_dma_direction_t direction;
    uint32_t request_unit;
    error_code_t ret;

    IM_PARAM_CHECK(transport != NULL);
    IM_PARAM_CHECK(config != NULL);
    IM_PARAM_CHECK(layout != NULL);
    IM_PARAM_CHECK(buffer != NULL);
    IM_PARAM_CHECK(buffer->data != NULL);

    if (config->transfer_mode != IM_AUDIO_TRANSFER_DMA) {
        return IM_ERR_UNSUPPORTED;
    }
    if ((transport->controller == NULL) ||
        !im_audio_dma_backend_is_valid(transport->backend_ops) ||
        !im_audio_stream_is_single(transport->stream_id) ||
        (transport->stream == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }
    if (transport->prepared) {
        return IM_ERR_BUSY;
    }
    if (layout->period_bytes == 0U) {
        return IM_ERR_INVALID_PARAM;
    }

    request_unit = 0U;
    ret = IM_OK;
    if (transport->fifo_threshold != 0U) {
        ret = im_audio_controller_fifo_threshold_configure(transport->controller,
                                                           transport->stream_id,
                                                           transport->fifo_threshold);
    }
    if ((ret != IM_OK) && (ret != IM_ERR_UNSUPPORTED)) {
        return ret;
    }
    ret = im_audio_controller_dma_endpoint_get(transport->controller,
                                               transport->stream_id,
                                               &config->format,
                                               transport->fifo_threshold,
                                               &transport->endpoint);
    if (ret != IM_OK) {
        return ret;
    }
    request_unit = transport->endpoint.request_unit_bytes;
    if ((transport->endpoint.data_address == (uintptr_t)0U) ||
        ((transport->endpoint.bus_width_bytes != 1U) &&
         (transport->endpoint.bus_width_bytes != 2U) &&
         (transport->endpoint.bus_width_bytes != 4U)) ||
        (request_unit == 0U) ||
        ((request_unit % transport->endpoint.bus_width_bytes) != 0U) ||
        (((uintptr_t)buffer->data % transport->endpoint.bus_width_bytes) != 0U) ||
        !im_audio_dma_u32_is_aligned(layout->period_bytes,
                                     transport->endpoint.bus_width_bytes) ||
        !im_audio_dma_u32_is_aligned(layout->period_bytes, request_unit)) {
        return IM_ERR_INVALID_PARAM;
    }

    direction = (transport->stream_id == IM_AUDIO_STREAM_PLAYBACK) ?
                IM_AUDIO_DMA_MEMORY_TO_PERIPHERAL :
                IM_AUDIO_DMA_PERIPHERAL_TO_MEMORY;
    ret = transport->backend_ops->prepare(transport->backend_context,
                                          &transport->endpoint,
                                          direction,
                                          buffer->data,
                                          layout->period_bytes,
                                          config->period_count,
                                          im_audio_dma_backend_period_event,
                                          im_audio_dma_backend_error_event,
                                          transport,
                                          &transport->backend_state);
    if (ret != IM_OK) {
        transport->backend_state = NULL;
        return ret;
    }

    transport->prepared = true;
    transport->running = false;
    return IM_OK;
}

static error_code_t im_audio_dma_start(void *context)
{
    im_audio_dma_transport_t *transport = (im_audio_dma_transport_t *)context;

    IM_PARAM_CHECK(transport != NULL);
    if (!transport->prepared) {
        return IM_ERR_NOT_READY;
    }
    if (transport->running) {
        return IM_ERR_BUSY;
    }
    {
        error_code_t ret = transport->backend_ops->start(transport->backend_context,
                                                         transport->backend_state);
        if (ret != IM_OK) {
            return ret;
        }
    }
    transport->running = true;
    return IM_OK;
}

static error_code_t im_audio_dma_stop(void *context)
{
    im_audio_dma_transport_t *transport = (im_audio_dma_transport_t *)context;
    error_code_t ret;

    IM_PARAM_CHECK(transport != NULL);
    if (!transport->prepared || !transport->running) {
        return IM_OK;
    }
    ret = transport->backend_ops->stop(transport->backend_context,
                                       transport->backend_state);
    if (ret == IM_OK) {
        transport->running = false;
    }
    return ret;
}

static error_code_t im_audio_dma_release(void *context)
{
    im_audio_dma_transport_t *transport = (im_audio_dma_transport_t *)context;
    error_code_t ret;

    IM_PARAM_CHECK(transport != NULL);
    if (!transport->prepared) {
        return IM_OK;
    }
    if (transport->running) {
        return IM_ERR_BUSY;
    }
    ret = transport->backend_ops->release(transport->backend_context,
                                          transport->backend_state);
    if (ret != IM_OK) {
        return ret;
    }
    transport->backend_state = NULL;
    transport->prepared = false;
    return IM_OK;
}

static error_code_t im_audio_dma_read_sync(void *context,
                                           void *data,
                                           uint32_t data_bytes)
{
    im_audio_dma_transport_t *transport = (im_audio_dma_transport_t *)context;

    if ((transport->backend_ops->read_sync == NULL) ||
        (transport->stream_id == IM_AUDIO_STREAM_PLAYBACK)) {
        return IM_OK;
    }
    return transport->backend_ops->read_sync(transport->backend_context,
                                             transport->backend_state,
                                             data,
                                             data_bytes);
}

static error_code_t im_audio_dma_write_sync(void *context,
                                            const void *data,
                                            uint32_t data_bytes)
{
    im_audio_dma_transport_t *transport = (im_audio_dma_transport_t *)context;

    if ((transport->backend_ops->write_sync == NULL) ||
        (transport->stream_id != IM_AUDIO_STREAM_PLAYBACK)) {
        return IM_OK;
    }
    return transport->backend_ops->write_sync(transport->backend_context,
                                              transport->backend_state,
                                              data,
                                              data_bytes);
}

static const im_audio_stream_transport_ops_t s_im_audio_dma_ops = {
    .prepare = im_audio_dma_prepare,
    .start = im_audio_dma_start,
    .stop = im_audio_dma_stop,
    .release = im_audio_dma_release,
    .read_sync = im_audio_dma_read_sync,
    .write_sync = im_audio_dma_write_sync,
};

error_code_t im_audio_dma_transport_register(im_audio_dma_transport_t *transport,
                                             im_audio_controller_t *controller,
                                             im_audio_stream_t stream,
                                             uint32_t fifo_threshold,
                                             const im_audio_dma_backend_ops_t *backend_ops,
                                             void *backend_context)
{
    im_audio_dma_transport_t default_transport = {0};

    IM_PARAM_CHECK(transport != NULL);
    IM_PARAM_CHECK(controller != NULL);
    IM_PARAM_CHECK(im_audio_stream_is_single(stream));
    IM_PARAM_CHECK(im_audio_dma_backend_is_valid(backend_ops));

    *transport = default_transport;
    transport->controller = controller;
    transport->stream_id = stream;
    transport->fifo_threshold = fifo_threshold;
    transport->backend_ops = backend_ops;
    transport->backend_context = backend_context;
    return IM_OK;
}

error_code_t im_audio_dma_transport_attach(im_audio_dma_transport_t *transport,
                                           im_audio_stream_handle_t *stream)
{
    IM_PARAM_CHECK(transport != NULL);
    IM_PARAM_CHECK(stream != NULL);

    if ((transport->stream != NULL) || transport->prepared ||
        (stream->stream != transport->stream_id)) {
        return IM_ERR_BUSY;
    }
    {
        error_code_t ret = im_audio_stream_transport_attach(stream,
                                                            &s_im_audio_dma_ops,
                                                            transport);
        if (ret != IM_OK) {
            return ret;
        }
    }
    transport->stream = stream;
    return IM_OK;
}

error_code_t im_audio_dma_transport_detach(im_audio_dma_transport_t *transport)
{
    im_audio_dma_endpoint_t default_endpoint = {0};
    error_code_t ret;

    IM_PARAM_CHECK(transport != NULL);

    if (transport->stream == NULL) {
        return IM_OK;
    }
    if (transport->prepared || transport->running) {
        return IM_ERR_BUSY;
    }

    ret = im_audio_stream_transport_detach(transport->stream);
    if (ret != IM_OK) {
        return ret;
    }

    transport->stream = NULL;
    transport->backend_state = NULL;
    transport->endpoint = default_endpoint;
    return IM_OK;
}

static error_code_t im_audio_dma_provider_attach(void *context,
                                                 im_audio_stream_handle_t *stream)
{
    return im_audio_dma_transport_attach((im_audio_dma_transport_t *)context,
                                         stream);
}

static error_code_t im_audio_dma_provider_detach(void *context)
{
    return im_audio_dma_transport_detach((im_audio_dma_transport_t *)context);
}

const im_audio_stream_transport_provider_ops_t im_audio_dma_transport_provider_ops = {
    .attach = im_audio_dma_provider_attach,
    .detach = im_audio_dma_provider_detach,
};
