/**
 * @file audio.h
 * @brief Public entry points for the audio core.
 */
#ifndef AUDIO_H
#define AUDIO_H

#include "im_error.h"
#include "audio/audio_gain.h"
#include "audio_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Initialize the audio core registry state. */
error_code_t audio_init(void);

/** Deinitialize the audio core when no stream is open and release its links. */
error_code_t audio_deinit(void);

/** Return whether the audio core has been initialized. */
bool audio_is_initialized(void);

/**
 * @brief Look up a board-declared audio device by name.
 * @param name Immutable device name declared by the selected BSP.
 * @param device_out Receives a borrowed pointer to the board device record.
 * @return IM_OK on success, IM_ERR_NOT_FOUND when the name is absent,
 *         IM_ERR_ALREADY_EXISTS when the board declares duplicate names,
 *         IM_ERR_NOT_READY before audio_init(), or another error code.
 * @note The returned pointer is owned by the board and remains valid for the
 *       Audio Core lifetime. The caller must not free it or copy the record.
 */
error_code_t audio_device_get(const char *name,
                              audio_device_t **device_out);

/**
 * @brief Open one board-declared device direction.
 * @param device One immutable board-declared device record. Audio Core writes its
 *        runtime state fields and initializes its hardware path on first open.
 * @param config Per-open format, period, and buffer parameters.
 * @param stream_out Receives an audio-core-owned stream handle from the static pool.
 * @return IM_OK on success, otherwise an error code.
 * @note The first open on a device initializes its controller and codec
 *       (controller-first for playback, codec-first for capture). A successful
 *       open configures the path, attaches the caller-owned buffer and the
 *       board-declared transport, and returns a PREPARED stream.
 * @note On setup failure @p stream_out remains NULL when cleanup succeeds.
 *       A failed device initialization rolls back internally; when rollback
 *       itself fails, the device enters ERROR state and audio_deinit() retries
 *       cleanup. If per-stream setup cleanup fails, @p stream_out receives an
 *       ERROR stream which must be passed to audio_stream_close() to retry.
 */
error_code_t audio_stream_open(audio_device_t *device,
                              const audio_stream_open_config_t *config,
                              audio_stream_t **stream_out);

/**
 * @brief Close an open stream and release its per-stream resources.
 * @note The initialized device remains READY for later stream opens and is
 *       deinitialized by audio_deinit().
 */
error_code_t audio_stream_close(audio_stream_t *stream);

/**
 * @brief Start one prepared stream.
 * @note Playback must have at least stream.min_start_frames queued before start
 *       (0 in config selects one period). LOOP requires its playback stream to
 *       be running.
 */
error_code_t audio_stream_start(audio_stream_t *stream);

/**
 * @brief Stop one stream immediately (DROP) and retain its prepared
 *        resources for another start.
 */
error_code_t audio_stream_stop(audio_stream_t *stream,
                              audio_stop_mode_t mode);

/**
 * Copy capture or loop frames and optional first-frame timestamp metadata.
 * @note The timestamp comes from the shared CLINT mtime domain sampled in
 *       the DMA interrupt callback (AUDIO_CLOCK_DOMAIN_LOCAL_MTIME), with
 *       IM_AUDIO_STREAM_EVENT_FLAG_TIMESTAMP_ESTIMATED set when multiple
 *       periods were coalesced.
 */
error_code_t audio_stream_read(audio_stream_t *stream,
                              void *dst,
                              uint32_t max_frames,
                              uint32_t *frames_out,
                              audio_timestamp_t *timestamp_out);

/** Copy playback frames into the caller-owned stream ring. */
error_code_t audio_stream_write(audio_stream_t *stream,
                               const void *src,
                               uint32_t max_frames,
                               uint32_t *frames_out);

/** Copy the current public lifecycle state of an open stream. */
error_code_t audio_stream_state_get(const audio_stream_t *stream,
                                   audio_stream_state_t *state_out);

/**
 * @brief Snapshot the latest hardware position and completed-period sequence.
 * @param timestamp_out Receives monotonic_us, frame_index, period_frames,
 *                      sequence, and clock-domain metadata for the newest
 *                      transport completion.
 * @note Events delivered by audio_stream_wait() are pending bits and may be
 *       coalesced. Use this API to recover exact progress after a period
 *       with multiple completions.
 * @note Playback views returned by audio_stream_write_acquire() carry
 *       projected output times and set TIMESTAMP_ESTIMATED; capture views
 *       carry DMA ISR-entry samples on the shared mtime domain.
 */
error_code_t audio_stream_position_get(const audio_stream_t *stream,
                                      audio_timestamp_t *timestamp_out);

/** Query the analog or digital gain controls of an open stream. */
error_code_t audio_stream_gain_capability_get(const audio_stream_t *stream,
                                             im_audio_gain_domain_t domain,
                                             im_audio_gain_capability_t *capability_out);

/**
 * Set the analog or digital gain of an open stream.
 * @note RAW values are endpoint register codes and may contain multiple
 *       hardware fields, such as direction plus gain. CENTI_DB is available
 *       only when the reported capability has @c db_supported set.
 * @note The linked device applies the change immediately while the stream is
 *       active, subject to its hardware path constraints.
 */
error_code_t audio_stream_gain_set(audio_stream_t *stream,
                                  im_audio_gain_domain_t domain,
                                  im_audio_gain_unit_t unit,
                                  int32_t gain_value);

/**
 * @brief Set the mute state of an open playback or capture stream.
 * @note The linked codec applies the change immediately when supported.
 */
error_code_t audio_stream_mute_set(audio_stream_t *stream,
                                  bool mute);

/**
 * @brief Snapshot playback queue depth and estimated delay.
 * @param delay_out Receives queued, backlog, and buffer-level frames plus the
 *                  estimated delay in microseconds at the current sample rate.
 * @return IM_OK on success, IM_ERR_UNSUPPORTED for capture/loop streams, or
 *         IM_ERR_NOT_READY before the stream is prepared.
 * @note Positions are sampled under the stream IRQ lock; the snapshot is
 *       consistent for one instant but becomes stale immediately after return.
 */
error_code_t audio_stream_delay_get(const audio_stream_t *stream,
                                   audio_delay_info_t *delay_out);

/**
 * @brief Wait until one requested stream event occurs.
 * @param stream Open stream to wait on.
 * @param event_mask Requested events composed from AUDIO_EVENT_*.
 * @param timeout_ms Maximum wait time; AUDIO_WAIT_FOREVER_MS waits indefinitely.
 * @param events_out Receives and consumes the matching pending events.
 * @return IM_OK when at least one requested event occurred,
 *         IM_ERR_TIMEOUT on expiry, or another error code.
 * @note Exactly one thread may wait on a stream at a time. The waiting thread
 *       must have been created through the SDK thread API. Baremetal builds
 *       support polling and finite waits, but not an indefinite wait.
 * @note Call this API only from thread context.
 * @note Events are coalesced pending bits. When per-period scheduling matters,
 *       compare audio_stream_position_get() sequence/frame_index across waits
 *       instead of counting wakeups.
 */
error_code_t audio_stream_wait(audio_stream_t *stream,
                              uint32_t event_mask,
                              uint32_t timeout_ms,
                              uint32_t *events_out);

#ifdef __cplusplus
}
#endif

#endif /* AUDIO_H */
