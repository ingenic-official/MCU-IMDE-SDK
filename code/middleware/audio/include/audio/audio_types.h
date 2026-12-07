/**
 * @file audio_types.h
 * @brief Public audio core types built on the Basic Stream format model.
 */
#ifndef AUDIO_TYPES_H
#define AUDIO_TYPES_H

#include "im_audio_buffer_types.h"
#include "im_audio_dai_types.h"
#include "im_audio_device.h"
#include "im_audio_stream.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Infinite timeout value accepted by audio_stream_wait(). */
#define AUDIO_WAIT_FOREVER_MS UINT32_MAX

/** @brief Stop behavior for a stream. */
typedef enum {
    AUDIO_STOP_MODE_DROP = 0U,
} audio_stop_mode_t;

/** @brief Audio Core stream lifecycle, including the public OPEN state. */
typedef enum {
    /** Slot is free; no open stream occupies it. */
    AUDIO_STREAM_STATE_CLOSED = 0U,
    /** Slot/meta state after open succeeds; Basic Stream is still RESET. */
    AUDIO_STREAM_STATE_OPEN,
    AUDIO_STREAM_STATE_CONFIGURED,
    AUDIO_STREAM_STATE_PREPARED,
    AUDIO_STREAM_STATE_RUNNING,
    AUDIO_STREAM_STATE_XRUN,
    AUDIO_STREAM_STATE_ERROR,
} audio_stream_state_t;

/** @brief Timestamp metadata associated with a stream frame or period. */
typedef struct {
    uint64_t monotonic_us;
    uint64_t frame_index;
    im_audio_sample_rate_t sample_rate;
    uint32_t period_frames;
    uint32_t sequence;
    uint32_t clock_domain_id;
    uint32_t flags;
} audio_timestamp_t;

/** @brief Queue and delay snapshot derived from Basic Stream positions. */
typedef struct {
    uint32_t queued_frames;
    uint32_t backlog_frames;
    uint32_t buffer_level_frames;
    uint32_t delay_us;
    uint32_t flags;
} audio_delay_info_t;

/**
 * @brief Audio Core events consumed through audio_stream_wait().
 * @note Events are pending bits rather than counters; repeated occurrences of
 *       the same event may be coalesced before a waiting thread consumes them.
 */
typedef enum {
    AUDIO_EVENT_PERIOD_DONE = (1UL << 0U),
    AUDIO_EVENT_XRUN = (1UL << 1U),
    AUDIO_EVENT_STATE_CHANGED = (1UL << 2U),
    AUDIO_EVENT_ERROR = (1UL << 3U),
} audio_event_t;

/** @brief Opaque Audio Core stream object. */
typedef struct audio_stream audio_stream_t;

/** @brief Public Audio Core stream format and period configuration. */
typedef struct {
    /** Reuses the common PCM format instead of defining another sample type. */
    im_audio_stream_format_t format;
    uint32_t period_frames;
    uint32_t period_count;
    /** Minimum playback frames queued before start; 0 selects one period. */
    uint32_t min_start_frames;
} audio_stream_config_t;

/** @brief Complete resources and requested format for opening one stream. */
typedef struct {
    /** The device passed to audio_stream_open() supplies the direction. */
    audio_stream_config_t stream;
    /** Caller-owned contiguous PCM ring buffer. */
    im_audio_stream_buffer_t buffer;
} audio_stream_open_config_t;

#ifdef __cplusplus
}
#endif

#endif /* AUDIO_TYPES_H */
