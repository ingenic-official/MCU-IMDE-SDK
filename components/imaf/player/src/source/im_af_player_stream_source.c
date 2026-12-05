#include "im_time.h"
#include <os.h>
#include <ring_buffer.h>
#include <stdlib.h>
#include <string.h>
#include "im_af_player_source.h"
#include "im_log.h"

struct im_af_player_stream_source {
    uint8_t *memory;
    uint32_t capacity;
    struct ring_buffer_writer writer;
    struct ring_buffer_reader reader;
    struct mutex lock;
    bool eos;
    uint32_t start_threshold;
    bool has_pcm_format;
    im_af_pcm_format_t pcm_format;
    uint32_t resume_threshold;
    im_af_player_overflow_policy_t overflow_policy;
    im_af_player_underflow_policy_t underflow_policy;
    bool rebuffering;
    uint32_t refill_threshold;
};

static int im_af_player_stream_source_alloc(
    uint32_t capacity_bytes, uint32_t start_threshold_bytes,
    im_af_player_stream_source_t **source_out)
{
    im_af_player_stream_source_t *source;

    if (source_out == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    *source_out = NULL;
    if (capacity_bytes == 0u || start_threshold_bytes > capacity_bytes) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    source = (im_af_player_stream_source_t *)calloc(1u, sizeof(*source));
    if (source == NULL) {
        IM_LOGE("im_af stream source: out of memory");
        return IM_AF_ERR_NO_RESOURCE;
    }
    source->memory = (uint8_t *)calloc(1u, capacity_bytes);
    if (source->memory == NULL) {
        IM_LOGE("im_af stream source: cannot allocate %lu bytes",
                (unsigned long)capacity_bytes);
        free(source);
        return IM_AF_ERR_NO_RESOURCE;
    }
    source->capacity = capacity_bytes;
    source->start_threshold = start_threshold_bytes;
    source->resume_threshold = start_threshold_bytes;
    ring_buffer_writer_init(&source->writer, source->memory, capacity_bytes);
    ring_buffer_reader_init(&source->reader, &source->writer);
    os_mutex_init(&source->lock);
    *source_out = source;
    return IM_AF_OK;
}

bool im_af_player_stream_source_drained(const im_af_player_stream_source_t *source)
{
    im_af_player_stream_source_t *mutable_source = (im_af_player_stream_source_t *)source;
    bool drained;

    if (mutable_source == NULL) {
        return false;
    }
    os_mutex_lock(&mutable_source->lock);
    drained = mutable_source->eos && ring_buffer_used_size(&mutable_source->reader) == 0u;
    os_mutex_unlock(&mutable_source->lock);
    return drained;
}

bool im_af_player_stream_source_ready(const im_af_player_stream_source_t *source)
{
    im_af_player_stream_source_t *mutable_source =
        (im_af_player_stream_source_t *)source;
    uint32_t used;
    uint32_t threshold;
    bool ready;

    if (mutable_source == NULL) {
        return false;
    }
    os_mutex_lock(&mutable_source->lock);
    used = ring_buffer_used_size(&mutable_source->reader);
    threshold = mutable_source->start_threshold;
    if (mutable_source->rebuffering) {
        threshold = mutable_source->refill_threshold;
    }
    ready = used >= threshold || mutable_source->eos;
    os_mutex_unlock(&mutable_source->lock);
    return ready;
}

uint32_t im_af_player_stream_source_used(const im_af_player_stream_source_t *source)
{
    im_af_player_stream_source_t *mutable_source =
        (im_af_player_stream_source_t *)source;
    uint32_t used;

    if (mutable_source == NULL) {
        return 0u;
    }
    os_mutex_lock(&mutable_source->lock);
    used = ring_buffer_used_size(&mutable_source->reader);
    os_mutex_unlock(&mutable_source->lock);
    return used;
}

int im_af_player_stream_source_set_eos(im_af_player_stream_source_t *source)
{
    if (source == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    os_mutex_lock(&source->lock);
    source->eos = true;
    source->rebuffering = false;
    os_mutex_unlock(&source->lock);
    return IM_AF_OK;
}

int im_af_player_stream_source_write(im_af_player_stream_source_t *source,
                                     const void *data, uint32_t bytes,
                                     uint32_t timeout_ms)
{
    uint64_t start_us;

    if (source == NULL || data == NULL || bytes == 0u ||
        bytes > source->capacity) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    if (source->has_pcm_format &&
        bytes % im_af_frame_bytes(&source->pcm_format) != 0u) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    start_us = sys_time_get_us();
    while (1) {
        uint32_t free_bytes;

        os_mutex_lock(&source->lock);
        if (source->eos) {
            os_mutex_unlock(&source->lock);
            return IM_AF_ERR_BAD_STATE;
        }
        free_bytes = ring_buffer_free_size(&source->reader);
        if (free_bytes >= bytes) {
            ring_buffer_write(&source->writer, (void *)data, bytes);
            os_mutex_unlock(&source->lock);
            return (int)bytes;
        }
        if (source->overflow_policy == IM_AF_PLAYER_OVERFLOW_DROP_NEW) {
            os_mutex_unlock(&source->lock);
            return IM_AF_ERR_OVERFLOW;
        }
        if (source->overflow_policy == IM_AF_PLAYER_OVERFLOW_DROP_OLD) {
            uint32_t dropped = bytes - free_bytes;

            /* Both the queue and writes contain whole PCM frames. */
            ring_buffer_add_reader(&source->reader, dropped);
            ring_buffer_write(&source->writer, (void *)data, bytes);
            os_mutex_unlock(&source->lock);
            return (int)bytes;
        }
        os_mutex_unlock(&source->lock);
        if (timeout_ms == 0u) {
            return IM_AF_ERR_NOT_READY;
        }
        if (timeout_ms != UINT32_MAX &&
        sys_time_get_us() - start_us >= (uint64_t)timeout_ms * 1000u) {
            return IM_AF_ERR_TIMEOUT;
        }
        os_msleep(1u);
    }
}

int im_af_player_stream_source_read(im_af_player_stream_source_t *source,
                                    void *data, uint32_t bytes,
                                    uint32_t *bytes_out)
{
    uint32_t used;

    if (bytes_out == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    *bytes_out = 0u;
    if (source == NULL || data == NULL || bytes == 0u) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    if (source->has_pcm_format &&
        bytes % im_af_frame_bytes(&source->pcm_format) != 0u) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    os_mutex_lock(&source->lock);
    used = ring_buffer_used_size(&source->reader);
    if (used > bytes) {
        used = bytes;
    }
    if (used != 0u) {
        used = ring_buffer_read(&source->reader, data, used);
    }
    *bytes_out = used;
    os_mutex_unlock(&source->lock);
    return used == 0u ? IM_AF_ERR_NOT_READY : IM_AF_OK;
}

int im_af_player_stream_source_read_pcm(im_af_player_stream_source_t *source,
                                        void *data, uint32_t bytes,
                                        uint32_t *bytes_out)
{
    uint32_t used;
    uint32_t required;

    if (bytes_out == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    *bytes_out = 0u;
    if (source == NULL || !source->has_pcm_format || data == NULL ||
        bytes == 0u || bytes % im_af_frame_bytes(&source->pcm_format) != 0u) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    /* A queue smaller than one consumer block must still be able to progress. */
    required = bytes;
    if (required > source->capacity) {
        required = source->capacity;
    }
    os_mutex_lock(&source->lock);
    used = ring_buffer_used_size(&source->reader);
    if (source->eos) {
        source->rebuffering = false;
    } else {
        if (source->rebuffering && used >= source->refill_threshold) {
            source->rebuffering = false;
        }
        if (source->rebuffering) {
            if (source->underflow_policy == IM_AF_PLAYER_UNDERFLOW_SILENCE) {
                memset(data, 0, bytes);
                *bytes_out = bytes;
                os_mutex_unlock(&source->lock);
                return IM_AF_OK;
            }
            if (source->underflow_policy == IM_AF_PLAYER_UNDERFLOW_STOP) {
                os_mutex_unlock(&source->lock);
                return IM_AF_ERR_UNDERFLOW;
            }
            os_mutex_unlock(&source->lock);
            return IM_AF_ERR_NOT_READY;
        }
        if (used < required) {
            source->rebuffering = true;
            source->refill_threshold = source->resume_threshold;
            if (source->refill_threshold < required) {
                source->refill_threshold = required;
            }
            if (source->underflow_policy == IM_AF_PLAYER_UNDERFLOW_WAIT) {
                os_mutex_unlock(&source->lock);
                return IM_AF_ERR_NOT_READY;
            }
            if (source->underflow_policy == IM_AF_PLAYER_UNDERFLOW_STOP) {
                os_mutex_unlock(&source->lock);
                return IM_AF_ERR_UNDERFLOW;
            }
        }
    }
    if (used > bytes) {
        used = bytes;
    }
    if (used != 0u) {
        used = ring_buffer_read(&source->reader, data, used);
    }
    if (!source->eos && used < bytes &&
        source->underflow_policy == IM_AF_PLAYER_UNDERFLOW_SILENCE) {
        memset((uint8_t *)data + used, 0, bytes - used);
        used = bytes;
    }
    *bytes_out = used;
    os_mutex_unlock(&source->lock);
    return used == 0u ? IM_AF_ERR_NOT_READY : IM_AF_OK;
}

int im_af_player_stream_source_set_policy(im_af_player_stream_source_t *source,
                                          uint32_t resume_threshold_bytes,
                                          im_af_player_overflow_policy_t overflow_policy,
                                          im_af_player_underflow_policy_t underflow_policy)
{
    uint32_t frame_bytes;

    if (source == NULL || overflow_policy < IM_AF_PLAYER_OVERFLOW_BLOCK ||
        overflow_policy > IM_AF_PLAYER_OVERFLOW_DROP_OLD ||
        underflow_policy < IM_AF_PLAYER_UNDERFLOW_WAIT ||
        underflow_policy > IM_AF_PLAYER_UNDERFLOW_STOP) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    if (source->has_pcm_format) {
        frame_bytes = im_af_frame_bytes(&source->pcm_format);
        if (resume_threshold_bytes == 0u) {
            resume_threshold_bytes = source->start_threshold;
        }
        if (resume_threshold_bytes > source->capacity ||
            resume_threshold_bytes % frame_bytes != 0u) {
            return IM_AF_ERR_INVALID_PARAM;
        }
    } else {
        if (resume_threshold_bytes != 0u ||
            underflow_policy != IM_AF_PLAYER_UNDERFLOW_WAIT) {
            return IM_AF_ERR_INVALID_PARAM;
        }
        /* Arbitrary eviction can split MP3 frames and their bit reservoir. */
        if (overflow_policy == IM_AF_PLAYER_OVERFLOW_DROP_OLD) {
            return IM_AF_ERR_UNSUPPORTED;
        }
    }
    os_mutex_lock(&source->lock);
    source->resume_threshold = resume_threshold_bytes;
    source->overflow_policy = overflow_policy;
    source->underflow_policy = underflow_policy;
    source->rebuffering = false;
    source->refill_threshold = 0u;
    os_mutex_unlock(&source->lock);
    return IM_AF_OK;
}

int im_af_player_stream_source_open_pcm(const im_af_pcm_format_t *format,
                                        uint32_t capacity_bytes,
                                        uint32_t start_threshold_bytes,
                                        im_af_player_stream_source_t **source_out)
{
    uint32_t frame_bytes;
    int ret;

    if (source_out == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    *source_out = NULL;
    frame_bytes = im_af_frame_bytes(format);
    if (frame_bytes == 0u || capacity_bytes % frame_bytes != 0u ||
        start_threshold_bytes % frame_bytes != 0u) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    ret = im_af_player_stream_source_alloc(capacity_bytes, start_threshold_bytes,
                                           source_out);
    if (ret != IM_AF_OK) {
        return ret;
    }
    (*source_out)->pcm_format = *format;
    (*source_out)->has_pcm_format = true;
    return ret;
}

int im_af_player_stream_source_open_data(uint32_t capacity_bytes,
                                         uint32_t start_threshold_bytes,
                                         im_af_player_stream_source_t **source_out)
{
    return im_af_player_stream_source_alloc(capacity_bytes, start_threshold_bytes,
                                            source_out);
}

void im_af_player_stream_source_close(im_af_player_stream_source_t *source)
{
    if (source == NULL) {
        return;
    }
    os_mutex_uninit(&source->lock);
    free(source->memory);
    free(source);
}
