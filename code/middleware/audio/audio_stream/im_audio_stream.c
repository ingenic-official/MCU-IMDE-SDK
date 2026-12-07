/**
 * @file im_audio_stream.c
 * @brief Basic audio stream geometry and lifecycle implementation.
 */

#include "im_audio_stream.h"

#include <string.h>

#include "im_check.h"
#include "im_log.h"
#include "im_audio_util.h"
#include "irqflags.h"

#define IM_AUDIO_STREAM_VIEW_NONE  0U
#define IM_AUDIO_STREAM_VIEW_READ  1U
#define IM_AUDIO_STREAM_VIEW_WRITE 2U

static void im_audio_stream_notify_emit(im_audio_stream_handle_t *handle,
                                        uint32_t event_mask)
{
    if ((handle->notify != NULL) && (event_mask != 0U)) {
        handle->notify(handle, event_mask, handle->notify_user_data);
    }
}

static bool im_audio_stream_state_is_valid(im_audio_stream_state_t state)
{
    return (uint32_t)state <= (uint32_t)IM_AUDIO_STREAM_STATE_ERROR;
}

static bool im_audio_stream_is_capture_like(const im_audio_stream_handle_t *handle)
{
    return (handle->stream == IM_AUDIO_STREAM_CAPTURE) ||
           (handle->stream == IM_AUDIO_STREAM_LOOP);
}

static bool im_audio_stream_handle_is_valid(const im_audio_stream_handle_t *handle)
{
    return (handle != NULL) && (handle->hw_context != NULL) &&
           im_audio_stream_is_single(handle->stream) &&
           im_audio_stream_state_is_valid(handle->state);
}

static bool im_audio_stream_sample_rate_is_valid(im_audio_sample_rate_t sample_rate)
{
    switch (sample_rate) {
    case IM_AUDIO_SAMPLE_RATE_5512_HZ:
    case IM_AUDIO_SAMPLE_RATE_8000_HZ:
    case IM_AUDIO_SAMPLE_RATE_11025_HZ:
    case IM_AUDIO_SAMPLE_RATE_12000_HZ:
    case IM_AUDIO_SAMPLE_RATE_16000_HZ:
    case IM_AUDIO_SAMPLE_RATE_22050_HZ:
    case IM_AUDIO_SAMPLE_RATE_24000_HZ:
    case IM_AUDIO_SAMPLE_RATE_32000_HZ:
    case IM_AUDIO_SAMPLE_RATE_44100_HZ:
    case IM_AUDIO_SAMPLE_RATE_48000_HZ:
    case IM_AUDIO_SAMPLE_RATE_64000_HZ:
    case IM_AUDIO_SAMPLE_RATE_88200_HZ:
    case IM_AUDIO_SAMPLE_RATE_96000_HZ:
    case IM_AUDIO_SAMPLE_RATE_176400_HZ:
    case IM_AUDIO_SAMPLE_RATE_192000_HZ:
        return true;
    default:
        return false;
    }
}

static error_code_t im_audio_stream_memory_sample_bytes_get(im_audio_sample_width_t sample_width,
                                                            uint32_t *sample_bytes_out)
{
    switch (sample_width) {
    case IM_AUDIO_SAMPLE_WIDTH_8_BITS:
        *sample_bytes_out = 1U;
        return IM_OK;
    case IM_AUDIO_SAMPLE_WIDTH_16_BITS:
        *sample_bytes_out = 2U;
        return IM_OK;
    case IM_AUDIO_SAMPLE_WIDTH_18_BITS:
    case IM_AUDIO_SAMPLE_WIDTH_20_BITS:
    case IM_AUDIO_SAMPLE_WIDTH_24_BITS:
    case IM_AUDIO_SAMPLE_WIDTH_32_BITS:
        *sample_bytes_out = 4U;
        return IM_OK;
    default:
        return IM_ERR_INVALID_PARAM;
    }
}

static bool im_audio_stream_u32_multiply(uint32_t left,
                                         uint32_t right,
                                         uint32_t *result_out)
{
    if ((left != 0U) && (right > (UINT32_MAX / left))) {
        return false;
    }

    *result_out = left * right;
    return true;
}

static uint64_t im_audio_stream_capacity_frames(const im_audio_stream_handle_t *handle)
{
    return (uint64_t)handle->layout.buffer_bytes /
           (uint64_t)handle->layout.frame_bytes;
}

static uint32_t im_audio_stream_contiguous_frames(const im_audio_stream_handle_t *handle,
                                                  uint64_t frame_position,
                                                  uint64_t available_frames,
                                                  uint32_t max_frames)
{
    uint64_t capacity = im_audio_stream_capacity_frames(handle);
    uint64_t offset = frame_position % capacity;
    uint64_t until_wrap = capacity - offset;
    uint64_t contiguous = (available_frames < until_wrap) ? available_frames : until_wrap;

    if (contiguous > (uint64_t)max_frames) {
        contiguous = (uint64_t)max_frames;
    }
    return (uint32_t)contiguous;
}

static void *im_audio_stream_frame_address(const im_audio_stream_handle_t *handle,
                                           uint64_t frame_position)
{
    uint64_t capacity = im_audio_stream_capacity_frames(handle);
    uint64_t offset = frame_position % capacity;

    return (void *)((uint8_t *)handle->buffer.data +
                    (offset * (uint64_t)handle->layout.frame_bytes));
}

static uint64_t im_audio_stream_timestamp_for_frame(const im_audio_stream_handle_t *handle,
                                                    uint64_t frame_position)
{
    uint64_t delta_frames;
    uint64_t delta_us;
    uint64_t timestamp_us = handle->position.timestamp_us;

    if (frame_position >= handle->hw_frame_position) {
        /* Not-yet-played playback frames project forward from the newest
         * hardware completion instead of reporting the stale boundary time. */
        delta_frames = frame_position - handle->hw_frame_position;
        delta_us = (delta_frames * 1000000ULL) /
                   (uint64_t)handle->config.format.sample_rate;
        return ((UINT64_MAX - timestamp_us) >= delta_us) ?
               timestamp_us + delta_us : UINT64_MAX;
    }

    delta_frames = handle->hw_frame_position - frame_position;
    delta_us = (delta_frames * 1000000ULL) /
               (uint64_t)handle->config.format.sample_rate;
    return (timestamp_us >= delta_us) ? timestamp_us - delta_us : 0U;
}

static im_audio_stream_position_t im_audio_stream_position_for_frame(const im_audio_stream_handle_t *handle,
                                                                     uint64_t frame_position)
{
    im_audio_stream_position_t position = handle->position;
    uint64_t period_position = frame_position /
                               (uint64_t)handle->config.period_frames;

    position.timestamp_us = im_audio_stream_timestamp_for_frame(handle,
                                                                frame_position);
    position.frame_position = frame_position;
    if (frame_position > handle->hw_frame_position) {
        position.flags |= IM_AUDIO_STREAM_EVENT_FLAG_TIMESTAMP_ESTIMATED;
    }
    position.sequence = (uint32_t)period_position;
    position.period_index = (uint32_t)(period_position %
                                       (uint64_t)handle->config.period_count);
    return position;
}

static void im_audio_stream_view_clear(im_audio_stream_handle_t *handle)
{
    handle->view_kind = IM_AUDIO_STREAM_VIEW_NONE;
    handle->view_frames = 0U;
    handle->view_frame_position = 0U;
}

static void im_audio_stream_runtime_reset_locked(im_audio_stream_handle_t *handle)
{
    im_audio_stream_position_t position = {0};

    handle->hw_frame_position = 0U;
    handle->sw_frame_position = 0U;
    handle->position = position;
    im_audio_stream_view_clear(handle);
}

static void im_audio_stream_runtime_reset(im_audio_stream_handle_t *handle)
{
    irq_flags_t irq_state;

    local_irq_save(irq_state);
    im_audio_stream_runtime_reset_locked(handle);
    local_irq_restore(irq_state);
}

static bool im_audio_stream_data_state_is_valid(const im_audio_stream_handle_t *handle)
{
    return (handle->state == IM_AUDIO_STREAM_STATE_PREPARED) ||
           (handle->state == IM_AUDIO_STREAM_STATE_RUNNING);
}

static error_code_t im_audio_stream_frame_bytes_get(uint32_t frame_count,
                                                    uint32_t frame_bytes,
                                                    uint32_t *bytes_out)
{
    if (!im_audio_stream_u32_multiply(frame_count, frame_bytes, bytes_out)) {
        return IM_ERR_INVALID_PARAM;
    }
    return IM_OK;
}

error_code_t im_audio_stream_layout_calculate(const im_audio_stream_config_t *config,
                                              im_audio_stream_layout_t *layout_out)
{
    im_audio_stream_layout_t layout = {0};
    error_code_t ret;

    IM_PARAM_CHECK(config != NULL);
    IM_PARAM_CHECK(layout_out != NULL);
    IM_PARAM_CHECK(im_audio_stream_sample_rate_is_valid(config->format.sample_rate));
    IM_PARAM_CHECK((config->format.channels == 1U) ||
                   (config->format.channels == 2U));
    IM_PARAM_CHECK(config->period_frames != 0U);
    IM_PARAM_CHECK(config->period_count >= 2U);
    IM_PARAM_CHECK(im_audio_transfer_mode_is_single(config->transfer_mode));

    ret = im_audio_stream_memory_sample_bytes_get(config->format.sample_width,
                                                  &layout.memory_sample_bytes);
    if (ret != IM_OK) {
        return ret;
    }

    if (!im_audio_stream_u32_multiply(layout.memory_sample_bytes,
                                      (uint32_t)config->format.channels,
                                      &layout.frame_bytes) ||
        !im_audio_stream_u32_multiply(layout.frame_bytes,
                                      config->period_frames,
                                      &layout.period_bytes) ||
        !im_audio_stream_u32_multiply(layout.period_bytes,
                                      config->period_count,
                                      &layout.buffer_bytes)) {
        return IM_ERR_INVALID_PARAM;
    }

    *layout_out = layout;
    return IM_OK;
}

error_code_t im_audio_stream_attach(im_audio_stream_handle_t *handle,
                                    void *hw_context,
                                    im_audio_stream_t stream)
{
    im_audio_stream_handle_t default_handle = {0};

    IM_PARAM_CHECK(handle != NULL);
    IM_PARAM_CHECK(hw_context != NULL);
    IM_PARAM_CHECK(im_audio_stream_is_single(stream));

    *handle = default_handle;
    handle->hw_context = hw_context;
    handle->stream = stream;
    handle->state = IM_AUDIO_STREAM_STATE_RESET;
    return IM_OK;
}

error_code_t im_audio_stream_configure(im_audio_stream_handle_t *handle,
                                       const im_audio_stream_config_t *config)
{
    im_audio_stream_config_t normalized_config;
    im_audio_stream_layout_t layout;
    uint32_t capacity_frames;
    error_code_t ret;

    IM_PARAM_CHECK(im_audio_stream_handle_is_valid(handle));
    IM_PARAM_CHECK(config != NULL);

    if (handle->state != IM_AUDIO_STREAM_STATE_RESET) {
        return IM_ERR_BUSY;
    }

    ret = im_audio_stream_layout_calculate(config, &layout);
    if (ret != IM_OK) {
        return ret;
    }

    normalized_config = *config;
    if (normalized_config.min_start_frames == 0U) {
        normalized_config.min_start_frames = normalized_config.period_frames;
    }
    if (!im_audio_stream_u32_multiply(normalized_config.period_frames,
                                      normalized_config.period_count,
                                      &capacity_frames) ||
        (normalized_config.min_start_frames > capacity_frames)) {
        return IM_ERR_INVALID_PARAM;
    }

    handle->config = normalized_config;
    handle->layout = layout;
    handle->state = IM_AUDIO_STREAM_STATE_CONFIGURED;
    return IM_OK;
}

error_code_t im_audio_stream_unconfigure(im_audio_stream_handle_t *handle)
{
    im_audio_stream_config_t default_config = {0};
    im_audio_stream_layout_t default_layout = {0};
    im_audio_stream_position_t default_position = {0};

    IM_PARAM_CHECK(im_audio_stream_handle_is_valid(handle));

    if (handle->state == IM_AUDIO_STREAM_STATE_RESET) {
        return IM_OK;
    }
    if ((handle->state != IM_AUDIO_STREAM_STATE_CONFIGURED) ||
        (handle->buffer.data != NULL) ||
        (handle->transport_ops != NULL)) {
        return IM_ERR_BUSY;
    }

    handle->config = default_config;
    handle->layout = default_layout;
    handle->position = default_position;
    handle->notify = NULL;
    handle->notify_user_data = NULL;
    handle->hw_frame_position = 0U;
    handle->sw_frame_position = 0U;
    im_audio_stream_view_clear(handle);
    handle->state = IM_AUDIO_STREAM_STATE_RESET;
    return IM_OK;
}

error_code_t im_audio_stream_buffer_attach(im_audio_stream_handle_t *handle,
                                           const im_audio_stream_buffer_t *buffer)
{
    IM_PARAM_CHECK(im_audio_stream_handle_is_valid(handle));
    IM_PARAM_CHECK(buffer != NULL);
    IM_PARAM_CHECK(buffer->data != NULL);

    if (handle->state != IM_AUDIO_STREAM_STATE_CONFIGURED) {
        return IM_ERR_NOT_READY;
    }
    if (handle->buffer.data != NULL) {
        return IM_ERR_BUSY;
    }
    if (buffer->data_bytes < handle->layout.buffer_bytes) {
        return IM_ERR_NO_MEMORY;
    }
    if (((uintptr_t)buffer->data &
         (uintptr_t)(handle->layout.memory_sample_bytes - 1U)) != 0U) {
        return IM_ERR_INVALID_PARAM;
    }

    handle->buffer = *buffer;
    return IM_OK;
}

error_code_t im_audio_stream_buffer_detach(im_audio_stream_handle_t *handle)
{
    im_audio_stream_buffer_t default_buffer = {0};

    IM_PARAM_CHECK(im_audio_stream_handle_is_valid(handle));

    if (handle->state != IM_AUDIO_STREAM_STATE_CONFIGURED) {
        return IM_ERR_BUSY;
    }

    handle->buffer = default_buffer;
    return IM_OK;
}

error_code_t im_audio_stream_transport_attach(im_audio_stream_handle_t *handle,
                                              const im_audio_stream_transport_ops_t *ops,
                                              void *context)
{
    IM_PARAM_CHECK(im_audio_stream_handle_is_valid(handle));
    IM_PARAM_CHECK(ops != NULL);
    IM_PARAM_CHECK(ops->prepare != NULL);
    IM_PARAM_CHECK(ops->start != NULL);
    IM_PARAM_CHECK(ops->stop != NULL);
    IM_PARAM_CHECK(ops->release != NULL);

    if (handle->state != IM_AUDIO_STREAM_STATE_CONFIGURED) {
        return IM_ERR_BUSY;
    }
    if (handle->transport_ops != NULL) {
        return IM_ERR_BUSY;
    }

    handle->transport_ops = ops;
    handle->transport_context = context;
    return IM_OK;
}

error_code_t im_audio_stream_transport_detach(im_audio_stream_handle_t *handle)
{
    IM_PARAM_CHECK(im_audio_stream_handle_is_valid(handle));

    if (handle->state != IM_AUDIO_STREAM_STATE_CONFIGURED) {
        return IM_ERR_BUSY;
    }
    if (handle->transport_ops == NULL) {
        return IM_OK;
    }

    handle->transport_ops = NULL;
    handle->transport_context = NULL;
    return IM_OK;
}

error_code_t im_audio_stream_notify_attach(im_audio_stream_handle_t *handle,
                                           im_audio_stream_notify_t notify,
                                           void *user_data)
{
    IM_PARAM_CHECK(im_audio_stream_handle_is_valid(handle));

    if ((handle->state == IM_AUDIO_STREAM_STATE_RUNNING) ||
        (handle->state == IM_AUDIO_STREAM_STATE_XRUN) ||
        (handle->state == IM_AUDIO_STREAM_STATE_ERROR)) {
        return IM_ERR_BUSY;
    }

    handle->notify = notify;
    handle->notify_user_data = (notify != NULL) ? user_data : NULL;
    return IM_OK;
}

error_code_t im_audio_stream_prepare(im_audio_stream_handle_t *handle)
{
    irq_flags_t irq_state;
    error_code_t ret;

    IM_PARAM_CHECK(im_audio_stream_handle_is_valid(handle));

    if (handle->state != IM_AUDIO_STREAM_STATE_CONFIGURED) {
        return IM_ERR_NOT_READY;
    }
    if ((handle->buffer.data == NULL) ||
        (handle->buffer.data_bytes < handle->layout.buffer_bytes)) {
        return IM_ERR_NOT_READY;
    }
    im_audio_stream_runtime_reset(handle);
    if (handle->transport_ops != NULL) {
        ret = handle->transport_ops->prepare(handle->transport_context,
                                             &handle->config,
                                             &handle->layout,
                                             &handle->buffer);
        if (ret != IM_OK) {
            return ret;
        }
    }

    local_irq_save(irq_state);
    handle->state = IM_AUDIO_STREAM_STATE_PREPARED;
    local_irq_restore(irq_state);
    return IM_OK;
}

error_code_t im_audio_stream_unprepare(im_audio_stream_handle_t *handle)
{
    irq_flags_t irq_state;
    error_code_t ret;

    IM_PARAM_CHECK(im_audio_stream_handle_is_valid(handle));

    if (handle->state == IM_AUDIO_STREAM_STATE_CONFIGURED) {
        return IM_OK;
    }
    if (handle->state != IM_AUDIO_STREAM_STATE_PREPARED) {
        return IM_ERR_BUSY;
    }

    if (handle->transport_ops != NULL) {
        ret = handle->transport_ops->release(handle->transport_context);
        if (ret != IM_OK) {
            local_irq_save(irq_state);
            handle->state = IM_AUDIO_STREAM_STATE_ERROR;
            local_irq_restore(irq_state);
            return ret;
        }
    }

    im_audio_stream_runtime_reset(handle);
    local_irq_save(irq_state);
    handle->state = IM_AUDIO_STREAM_STATE_CONFIGURED;
    local_irq_restore(irq_state);
    return IM_OK;
}

error_code_t im_audio_stream_start(im_audio_stream_handle_t *handle)
{
    uint64_t queued_frames;
    irq_flags_t irq_state;
    error_code_t ret;

    IM_PARAM_CHECK(im_audio_stream_handle_is_valid(handle));

    local_irq_save(irq_state);
    if (handle->state != IM_AUDIO_STREAM_STATE_PREPARED) {
        local_irq_restore(irq_state);
        return IM_ERR_NOT_READY;
    }
    if (handle->stream == IM_AUDIO_STREAM_PLAYBACK) {
        if (handle->hw_frame_position > handle->sw_frame_position) {
            handle->position.flags |= IM_AUDIO_STREAM_EVENT_FLAG_XRUN;
            handle->state = IM_AUDIO_STREAM_STATE_XRUN;
            local_irq_restore(irq_state);
            return IM_ERR_NOT_READY;
        }
        queued_frames = handle->sw_frame_position - handle->hw_frame_position;
        if (queued_frames < (uint64_t)handle->config.min_start_frames) {
            local_irq_restore(irq_state);
            return IM_ERR_NOT_READY;
        }
    }
    handle->state = IM_AUDIO_STREAM_STATE_RUNNING;
    local_irq_restore(irq_state);

    if (handle->transport_ops != NULL) {
        ret = handle->transport_ops->start(handle->transport_context);
        if (ret != IM_OK) {
            local_irq_save(irq_state);
            handle->state = IM_AUDIO_STREAM_STATE_PREPARED;
            im_audio_stream_runtime_reset_locked(handle);
            local_irq_restore(irq_state);
            return ret;
        }
    }

    return IM_OK;
}

error_code_t im_audio_stream_stop(im_audio_stream_handle_t *handle)
{
    error_code_t first_error = IM_OK;
    irq_flags_t irq_state;
    error_code_t ret;

    IM_PARAM_CHECK(im_audio_stream_handle_is_valid(handle));

    local_irq_save(irq_state);
    if (handle->state == IM_AUDIO_STREAM_STATE_PREPARED) {
        local_irq_restore(irq_state);
        return IM_OK;
    }
    if ((handle->state != IM_AUDIO_STREAM_STATE_RUNNING) &&
        (handle->state != IM_AUDIO_STREAM_STATE_XRUN) &&
        (handle->state != IM_AUDIO_STREAM_STATE_ERROR)) {
        local_irq_restore(irq_state);
        return IM_ERR_NOT_READY;
    }
    local_irq_restore(irq_state);

    if (handle->transport_ops != NULL) {
        ret = handle->transport_ops->stop(handle->transport_context);
        if ((ret != IM_OK) && (first_error == IM_OK)) {
            first_error = ret;
            IM_LOGE("Audio stream: transport stop failed ret=%d", (int)ret);
        }
    }

    if (first_error != IM_OK) {
        local_irq_save(irq_state);
        handle->state = IM_AUDIO_STREAM_STATE_ERROR;
        local_irq_restore(irq_state);
        return first_error;
    }

    local_irq_save(irq_state);
    im_audio_stream_runtime_reset_locked(handle);
    handle->state = IM_AUDIO_STREAM_STATE_PREPARED;
    local_irq_restore(irq_state);
    return IM_OK;
}

static error_code_t im_audio_stream_capture_available(im_audio_stream_handle_t *handle,
                                                      uint64_t *available_out)
{
    uint64_t capacity = im_audio_stream_capacity_frames(handle);
    uint64_t available;

    if (handle->hw_frame_position < handle->sw_frame_position) {
        handle->position.flags |= IM_AUDIO_STREAM_EVENT_FLAG_XRUN;
        handle->state = IM_AUDIO_STREAM_STATE_XRUN;
        return IM_ERR_NOT_READY;
    }

    available = handle->hw_frame_position - handle->sw_frame_position;
    if (available > capacity) {
        handle->position.flags |= IM_AUDIO_STREAM_EVENT_FLAG_XRUN;
        handle->state = IM_AUDIO_STREAM_STATE_XRUN;
        return IM_ERR_NOT_READY;
    }

    *available_out = available;
    return (available != 0U) ? IM_OK : IM_ERR_NOT_READY;
}

static error_code_t im_audio_stream_playback_space(im_audio_stream_handle_t *handle,
                                                   uint64_t *space_out)
{
    uint64_t capacity = im_audio_stream_capacity_frames(handle);
    uint64_t queued;

    if (handle->hw_frame_position > handle->sw_frame_position) {
        handle->position.flags |= IM_AUDIO_STREAM_EVENT_FLAG_XRUN;
        handle->state = IM_AUDIO_STREAM_STATE_XRUN;
        return IM_ERR_NOT_READY;
    }

    queued = handle->sw_frame_position - handle->hw_frame_position;
    if (queued > capacity) {
        handle->position.flags |= IM_AUDIO_STREAM_EVENT_FLAG_XRUN;
        handle->state = IM_AUDIO_STREAM_STATE_XRUN;
        return IM_ERR_NOT_READY;
    }

    *space_out = capacity - queued;
    return (*space_out != 0U) ? IM_OK : IM_ERR_NOT_READY;
}

error_code_t im_audio_stream_read_acquire(im_audio_stream_handle_t *handle,
                                          uint32_t max_frames,
                                          im_audio_stream_frame_view_t *view_out)
{
    im_audio_stream_frame_view_t view = {0};
    uint64_t available;
    uint64_t view_start_frames;
    uint32_t frame_count;
    irq_flags_t irq_state;
    error_code_t ret;

    IM_PARAM_CHECK(im_audio_stream_handle_is_valid(handle));
    IM_PARAM_CHECK(max_frames != 0U);
    IM_PARAM_CHECK(view_out != NULL);

    if (!im_audio_stream_is_capture_like(handle)) {
        return IM_ERR_UNSUPPORTED;
    }

    local_irq_save(irq_state);
    if (!im_audio_stream_data_state_is_valid(handle)) {
        local_irq_restore(irq_state);
        return IM_ERR_NOT_READY;
    }
    if (handle->view_kind != IM_AUDIO_STREAM_VIEW_NONE) {
        local_irq_restore(irq_state);
        return IM_ERR_BUSY;
    }

    ret = im_audio_stream_capture_available(handle, &available);
    if (ret != IM_OK) {
        local_irq_restore(irq_state);
        return ret;
    }

    view_start_frames = handle->sw_frame_position;
    frame_count = im_audio_stream_contiguous_frames(handle,
                                                    view_start_frames,
                                                    available,
                                                    max_frames);
    ret = im_audio_stream_frame_bytes_get(frame_count,
                                          handle->layout.frame_bytes,
                                          &view.byte_count);
    if (ret != IM_OK) {
        local_irq_restore(irq_state);
        return ret;
    }

    view.data = im_audio_stream_frame_address(handle, view_start_frames);
    view.frame_count = frame_count;
    view.position = im_audio_stream_position_for_frame(handle,
                                                       view_start_frames);
    local_irq_restore(irq_state);

    if ((handle->transport_ops != NULL) &&
        (handle->transport_ops->read_sync != NULL)) {
        ret = handle->transport_ops->read_sync(handle->transport_context,
                                               view.data,
                                               view.byte_count);
        if (ret != IM_OK) {
            return ret;
        }
    }

    local_irq_save(irq_state);
    if (!im_audio_stream_data_state_is_valid(handle) ||
        (handle->view_kind != IM_AUDIO_STREAM_VIEW_NONE)) {
        local_irq_restore(irq_state);
        return IM_ERR_NOT_READY;
    }
    handle->view_kind = IM_AUDIO_STREAM_VIEW_READ;
    handle->view_frames = frame_count;
    handle->view_frame_position = view_start_frames;
    local_irq_restore(irq_state);
    *view_out = view;
    return IM_OK;
}

error_code_t im_audio_stream_read_release(im_audio_stream_handle_t *handle)
{
    irq_flags_t irq_state;

    IM_PARAM_CHECK(im_audio_stream_handle_is_valid(handle));

    local_irq_save(irq_state);
    if (handle->view_kind != IM_AUDIO_STREAM_VIEW_READ) {
        local_irq_restore(irq_state);
        return IM_ERR_NOT_READY;
    }
    if ((UINT64_MAX - handle->sw_frame_position) <
        (uint64_t)handle->view_frames) {
        local_irq_restore(irq_state);
        return IM_ERR_INVALID_PARAM;
    }

    handle->sw_frame_position += (uint64_t)handle->view_frames;
    im_audio_stream_view_clear(handle);
    local_irq_restore(irq_state);
    return IM_OK;
}

error_code_t im_audio_stream_read(im_audio_stream_handle_t *handle,
                                  void *dst,
                                  uint32_t max_frames,
                                  uint32_t *frames_out,
                                  im_audio_stream_position_t *position_out)
{
    im_audio_stream_frame_view_t view;
    error_code_t ret;

    IM_PARAM_CHECK(dst != NULL);
    IM_PARAM_CHECK(frames_out != NULL);
    *frames_out = 0U;

    ret = im_audio_stream_read_acquire(handle, max_frames, &view);
    if (ret != IM_OK) {
        return ret;
    }

    memcpy(dst, view.data, view.byte_count);
    if (position_out != NULL) {
        *position_out = view.position;
    }
    *frames_out = view.frame_count;
    return im_audio_stream_read_release(handle);
}

error_code_t im_audio_stream_write_acquire(im_audio_stream_handle_t *handle,
                                           uint32_t max_frames,
                                           im_audio_stream_frame_view_t *view_out)
{
    im_audio_stream_frame_view_t view = {0};
    uint64_t space;
    uint64_t view_start_frames;
    uint32_t frame_count;
    irq_flags_t irq_state;
    error_code_t ret;

    IM_PARAM_CHECK(im_audio_stream_handle_is_valid(handle));
    IM_PARAM_CHECK(max_frames != 0U);
    IM_PARAM_CHECK(view_out != NULL);

    if (handle->stream != IM_AUDIO_STREAM_PLAYBACK) {
        return IM_ERR_UNSUPPORTED;
    }

    local_irq_save(irq_state);
    if (!im_audio_stream_data_state_is_valid(handle)) {
        local_irq_restore(irq_state);
        return IM_ERR_NOT_READY;
    }
    if (handle->view_kind != IM_AUDIO_STREAM_VIEW_NONE) {
        local_irq_restore(irq_state);
        return IM_ERR_BUSY;
    }

    ret = im_audio_stream_playback_space(handle, &space);
    if (ret != IM_OK) {
        local_irq_restore(irq_state);
        return ret;
    }

    view_start_frames = handle->sw_frame_position;
    frame_count = im_audio_stream_contiguous_frames(handle,
                                                    view_start_frames,
                                                    space,
                                                    max_frames);
    ret = im_audio_stream_frame_bytes_get(frame_count,
                                          handle->layout.frame_bytes,
                                          &view.byte_count);
    if (ret != IM_OK) {
        local_irq_restore(irq_state);
        return ret;
    }

    view.data = im_audio_stream_frame_address(handle, view_start_frames);
    view.frame_count = frame_count;
    view.position = im_audio_stream_position_for_frame(handle,
                                                       view_start_frames);
    local_irq_restore(irq_state);

    local_irq_save(irq_state);
    if (!im_audio_stream_data_state_is_valid(handle) ||
        (handle->view_kind != IM_AUDIO_STREAM_VIEW_NONE)) {
        local_irq_restore(irq_state);
        return IM_ERR_NOT_READY;
    }
    handle->view_kind = IM_AUDIO_STREAM_VIEW_WRITE;
    handle->view_frames = frame_count;
    handle->view_frame_position = view_start_frames;
    local_irq_restore(irq_state);
    *view_out = view;
    return IM_OK;
}

error_code_t im_audio_stream_write_commit(im_audio_stream_handle_t *handle)
{
    uint64_t view_start_frames;
    uint32_t data_bytes;
    void *data;
    irq_flags_t irq_state;
    error_code_t ret;

    IM_PARAM_CHECK(im_audio_stream_handle_is_valid(handle));

    local_irq_save(irq_state);
    if (handle->view_kind != IM_AUDIO_STREAM_VIEW_WRITE) {
        local_irq_restore(irq_state);
        return IM_ERR_NOT_READY;
    }
    if ((UINT64_MAX - handle->sw_frame_position) <
        (uint64_t)handle->view_frames) {
        local_irq_restore(irq_state);
        return IM_ERR_INVALID_PARAM;
    }

    view_start_frames = handle->view_frame_position;
    data = im_audio_stream_frame_address(handle, view_start_frames);
    ret = im_audio_stream_frame_bytes_get(handle->view_frames,
                                          handle->layout.frame_bytes,
                                          &data_bytes);
    local_irq_restore(irq_state);
    if (ret != IM_OK) {
        return ret;
    }
    if ((handle->transport_ops != NULL) &&
        (handle->transport_ops->write_sync != NULL)) {
        ret = handle->transport_ops->write_sync(handle->transport_context,
                                                data,
                                                data_bytes);
        if (ret != IM_OK) {
            return ret;
        }
    }

    local_irq_save(irq_state);
    if ((handle->view_kind != IM_AUDIO_STREAM_VIEW_WRITE) ||
        (handle->view_frame_position != view_start_frames) ||
        !im_audio_stream_data_state_is_valid(handle)) {
        local_irq_restore(irq_state);
        return IM_ERR_NOT_READY;
    }
    handle->sw_frame_position += (uint64_t)handle->view_frames;
    im_audio_stream_view_clear(handle);
    local_irq_restore(irq_state);
    return IM_OK;
}

error_code_t im_audio_stream_write(im_audio_stream_handle_t *handle,
                                   const void *src,
                                   uint32_t max_frames,
                                   uint32_t *frames_out)
{
    im_audio_stream_frame_view_t view;
    error_code_t ret;

    IM_PARAM_CHECK(src != NULL);
    IM_PARAM_CHECK(frames_out != NULL);
    *frames_out = 0U;

    ret = im_audio_stream_write_acquire(handle, max_frames, &view);
    if (ret != IM_OK) {
        return ret;
    }

    memcpy(view.data, src, view.byte_count);
    *frames_out = view.frame_count;
    return im_audio_stream_write_commit(handle);
}

error_code_t im_audio_stream_transport_period_complete(im_audio_stream_handle_t *handle,
                                                       const im_audio_stream_period_event_t *event)
{
    uint64_t delta_frames;
    uint64_t capacity;
    uint32_t notify_mask;
    irq_flags_t irq_state;

    IM_PARAM_CHECK(im_audio_stream_handle_is_valid(handle));
    IM_PARAM_CHECK(event != NULL);

    if (event->completed_period_index >= handle->config.period_count) {
        return IM_ERR_INVALID_PARAM;
    }
    delta_frames = (uint64_t)handle->config.period_frames;

    local_irq_save(irq_state);
    if (handle->state != IM_AUDIO_STREAM_STATE_RUNNING) {
        local_irq_restore(irq_state);
        return IM_ERR_NOT_READY;
    }
    if ((UINT64_MAX - handle->hw_frame_position) < delta_frames) {
        handle->state = IM_AUDIO_STREAM_STATE_ERROR;
        local_irq_restore(irq_state);
        im_audio_stream_notify_emit(handle, IM_AUDIO_STREAM_NOTIFY_ERROR);
        return IM_ERR_INVALID_PARAM;
    }

    handle->hw_frame_position += delta_frames;
    handle->position.timestamp_us = event->timestamp_us;
    handle->position.frame_position = handle->hw_frame_position;
    handle->position.period_index = event->completed_period_index;
    handle->position.sequence++;
    handle->position.flags = IM_AUDIO_STREAM_EVENT_FLAG_NONE;

    capacity = im_audio_stream_capacity_frames(handle);
    if (im_audio_stream_is_capture_like(handle)) {
        if ((handle->hw_frame_position - handle->sw_frame_position) >
            capacity) {
            handle->position.flags |= IM_AUDIO_STREAM_EVENT_FLAG_XRUN;
        }
    } else if (handle->hw_frame_position > handle->sw_frame_position) {
        handle->position.flags |= IM_AUDIO_STREAM_EVENT_FLAG_XRUN;
    }

    if ((handle->position.flags & IM_AUDIO_STREAM_EVENT_FLAG_XRUN) != 0U) {
        handle->state = IM_AUDIO_STREAM_STATE_XRUN;
        im_audio_stream_view_clear(handle);
    }

    notify_mask = IM_AUDIO_STREAM_NOTIFY_PERIOD_COMPLETE;
    notify_mask |= im_audio_stream_is_capture_like(handle) ?
                   IM_AUDIO_STREAM_NOTIFY_DATA_AVAILABLE :
                   IM_AUDIO_STREAM_NOTIFY_SPACE_AVAILABLE;
    if ((handle->position.flags & IM_AUDIO_STREAM_EVENT_FLAG_XRUN) != 0U) {
        notify_mask |= IM_AUDIO_STREAM_NOTIFY_XRUN;
    }
    local_irq_restore(irq_state);

    im_audio_stream_notify_emit(handle, notify_mask);
    return IM_OK;
}

error_code_t im_audio_stream_transport_error(im_audio_stream_handle_t *handle,
                                             uint32_t flags)
{
    irq_flags_t irq_state;

    IM_PARAM_CHECK(im_audio_stream_handle_is_valid(handle));

    local_irq_save(irq_state);
    handle->position.flags = flags;
    handle->state = IM_AUDIO_STREAM_STATE_ERROR;
    im_audio_stream_view_clear(handle);
    local_irq_restore(irq_state);
    im_audio_stream_notify_emit(handle, IM_AUDIO_STREAM_NOTIFY_ERROR);
    return IM_OK;
}
