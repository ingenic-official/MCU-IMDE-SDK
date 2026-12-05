/**
 * @file audio_ext.h
 * @brief Optional zero-copy Audio Core stream extensions for low-latency processing.
 */
#ifndef AUDIO_EXT_H
#define AUDIO_EXT_H

#include "audio/audio.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Read-only contiguous PCM frames borrowed from a capture ring. */
typedef struct {
    const void *data;
    uint32_t frame_count;
    uint32_t byte_count;
    audio_timestamp_t timestamp;
} audio_stream_read_view_t;

/** @brief Contiguous writable PCM frames borrowed from a playback ring. */
typedef struct {
    void *data;
    uint32_t frame_count;
    uint32_t byte_count;
    audio_timestamp_t timestamp;
} audio_stream_write_view_t;

/**
 * @brief Borrow contiguous capture frames from the DMA ring without copying.
 * @note At most one view may be outstanding per stream. Release it before the
 *       ring wraps or the stream is stopped or closed. The view data becomes
 *       invalid immediately after audio_stream_read_release().
 */
error_code_t audio_stream_read_acquire(audio_stream_t *stream,
                                      uint32_t max_frames,
                                      audio_stream_read_view_t *view_out);

/** @brief Release the complete capture view returned by read_acquire(). */
error_code_t audio_stream_read_release(audio_stream_t *stream);

/**
 * @brief Borrow contiguous writable playback frames without copying.
 * @note At most one view may be outstanding per stream. Fill the complete view
 *       and commit it before acquiring again or stopping or closing the stream.
 * @note view.timestamp is the projected output time of the first frame on the
 *       shared mtime domain and is marked TIMESTAMP_ESTIMATED.
 */
error_code_t audio_stream_write_acquire(audio_stream_t *stream,
                                       uint32_t max_frames,
                                       audio_stream_write_view_t *view_out);

/** @brief Commit the complete playback view returned by write_acquire(). */
error_code_t audio_stream_write_commit(audio_stream_t *stream);

#ifdef __cplusplus
}
#endif

#endif /* AUDIO_EXT_H */
