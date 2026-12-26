#ifndef IM_AF_DEVICE_H
#define IM_AF_DEVICE_H

#include "im_af_types.h"

/**
 * @brief Opaque IMAF stream type managed by the device layer.
 */
struct imaf_stream;
typedef struct imaf_stream imaf_stream_t;

typedef enum {
    IM_AF_AUDIO_DEVICE_PWMA = 0,
    IM_AF_AUDIO_DEVICE_AIC_PLAYBACK,
    IM_AF_AUDIO_DEVICE_AIC_LOOP,
    IM_AF_AUDIO_DEVICE_AIC_CAP,
    IM_AF_AUDIO_DEVICE_CODEC_CAPTURE,
    IM_AF_AUDIO_DEVICE_CODEC_PLAYBACK,
    IM_AF_AUDIO_DEVICE_COUNT,
} im_af_audio_device_role_t;

typedef struct {
    const char *name;
    bool available;
    bool has_timestamp_reader;
    bool supports_write;
} im_af_audio_device_info_t;

typedef struct {
    im_af_audio_device_info_t pwma;
    im_af_audio_device_info_t aic_playback;
    im_af_audio_device_info_t aic_loop;
    im_af_audio_device_info_t aic_cap;
    im_af_audio_device_info_t codec_capture;
    im_af_audio_device_info_t codec_playback;
} im_af_board_audio_cfg_t;

/* Implemented by the active board/SDK adapter. */
int im_af_board_audio_cfg_get(im_af_board_audio_cfg_t *cfg);

int im_af_device_get(im_af_audio_device_role_t role,
                                       im_af_audio_device_info_t *info);

/**
 * @brief Device and format key used for device resource ownership.
 */
typedef struct {
    im_af_audio_device_role_t role; /**< Board-resolved physical audio role. */
    im_af_stream_type_t type;       /**< Logical stream type. */
    im_af_pcm_format_t format; /**< Required PCM format. */
    uint32_t buffer_time_ms;  /**< Required backend buffer duration. */
    uint32_t period_time_ms;  /**< Required backend service period. */
} im_af_device_cfg_t;

/**
 * @brief Wait for stream progress.
 * @param stream Stream handle.
 * @param timeout_ms Maximum wait in milliseconds.
 * @return IM_AF_OK on success, or an im_af_err_t value on failure.
 */
int im_af_device_wait(imaf_stream_t *stream, uint32_t timeout_ms);

/**
 * @brief Write interleaved PCM frames to a playback stream.
 * @param stream Playback stream handle.
 * @param data Interleaved PCM input buffer.
 * @param frames Number of frames to write.
 * @param timeout_ms Maximum wait for backend capacity.
 * @return Number of frames written, or an im_af_err_t value on failure.
 * @note Use im_af_device_playback_keepalive_write() during keepalive.
 *       Call from the exclusive playback owner's task context.
 */
int im_af_device_write(imaf_stream_t *stream, const void *data,
                                  uint32_t frames, uint32_t timeout_ms);
/**
 * @brief Read interleaved PCM frames from a capture stream.
 * @param stream Capture stream handle.
 * @param data Interleaved PCM destination buffer.
 * @param frames Maximum number of frames to read.
 * @param[out] info Information describing the first returned sample.
 * @param timeout_ms Maximum wait for input.
 * @return Number of frames read, or an im_af_err_t value on failure.
 * @note Positive timed reads on AIC CAP/LOOP use the recovery state machine to check progress
 *       across calls. At least 300 ms (or three periods, if longer) without
 *       progress after the first timeout permits forced recovery, even when
 *       the SDK still reports RUNNING. Zero-timeout polling does not arm it.
 *       An active LOOP uses coordinated AIC playback/LOOP/CAP recovery: stop
 *       LOOP/TX and CAP completely, then start CAP -> LOOP -> TX;
 *       capture without an active LOOP restarts only CAP. PWMA is untouched.
 *       Such faults may discard samples/reference PCM and advance generations.
 *       This call still returns TIMEOUT after recovery so callers discard the
 *       incomplete CAP/LOOP pair. Recovery work can extend the call beyond the
 *       requested wait. Further timeout-triggered attempts share a one-second
 *       cooldown; normal successful reads and handovers do not force restarts.
 *       Successful start calls only enter VERIFYING. Subsequent DMA completion
 *       progress plus valid CAP/LOOP reads confirm recovery without a locked wait.
 *       No evidence within 300 ms (or three periods) records verification failure
 *       and retries with cooldown. Restarted/changed-generation reads return
 *       TIMEOUT rather than mixing pre/post-restart samples in one CAP/LOOP pair.
 * @note Task context, one reader per stream. Stop/close requires the caller to
 *       quiesce its readers; pending recovery never starts a stopped/closing stream.
 */
int im_af_device_read(imaf_stream_t *stream, void *data,
                                 uint32_t frames, im_af_frame_info_t *info,
                                 uint32_t timeout_ms);

/**
 * @brief Set stream volume.
 * @param stream Stream handle.
 * @param volume Backend-specific volume value.
 * @return IM_AF_OK on success, or an im_af_err_t value on failure.
 */
int im_af_device_set_volume(imaf_stream_t *stream, uint32_t volume);
/**
 * @brief Set the capture codec ALC left-channel analog gain level.
 * @param stream Capture stream backed by the codec device.
 * @param level Codec-specific ALC gain level.
 * @return IM_AF_OK on success, or an im_af_err_t value on failure.
 */
int im_af_device_set_alcl_gain(imaf_stream_t *stream, uint32_t level);
/**
 * @brief Set or clear stream mute.
 * @param stream Stream handle.
 * @param mute true to mute, false to unmute.
 * @return IM_AF_OK on success, or an im_af_err_t value on failure.
 */
int im_af_device_set_mute(imaf_stream_t *stream, bool mute);
/**
 * @brief Return the number of currently acquired stream resources.
 * @return Number of active resource acquisitions.
 */
uint32_t im_af_device_refcount(void);

/** Return the current low-level state of one opened stream. */
im_af_stream_state_t im_af_device_get_state(const imaf_stream_t *stream);
/** Return the number of frames accepted or consumed by one stream. */
uint64_t im_af_device_position(const imaf_stream_t *stream);
/** Return the estimated queued playback delay in microseconds. */
uint64_t im_af_device_delay(const imaf_stream_t *stream);

/**
 * @brief Start a configured stream.
 * @param stream Stream handle.
 * @return IM_AF_OK on success, or an im_af_err_t value on failure.
 * @note Start CAP/LOOP before acquiring ordinary playback. Starting LOOP
 *       primes and starts AIC TX and PWMA for keepalive. LOOP start returns
 *       IM_AF_ERR_BUSY while an ordinary playback client owns AIC or PWMA.
 *       Output startup faults after LOOP starts are queued for recovery.
 */
int im_af_device_start(imaf_stream_t *stream);
/**
 * @brief Stop a stream using drop or drain semantics.
 * @param stream Stream handle.
 * @param mode Stop policy.
 * @return IM_AF_OK on success, or an im_af_err_t value on failure.
 * @note While LOOP is running, keepalive preserves both queues across Player
 *       stop. Stopping LOOP ends idle keepalive; an active PCM client can
 *       continue until it releases its playback handles.
 */
int im_af_device_stop(imaf_stream_t *stream, im_af_stream_stop_mode_t mode);

/**
 * @brief Start a playback stream that is still waiting for prefill.
 *
 * Used at end-of-stream so a tail shorter than the prefill target still
 * plays. A tail below one period is padded with silence up to the SDK start
 * threshold.
 * @param stream Playback stream handle.
 * @return IM_AF_OK when the stream is running or was already running,
 *         IM_AF_ERR_NOT_READY when nothing is queued, or an error code.
 */
int im_af_device_flush(imaf_stream_t *stream);

/**
 * @brief Open a stream for a device configuration.
 * @param cfg Device role, PCM format, and backend timing configuration.
 * @param[out] stream_out Receives the opened stream handle.
 * @return IM_AF_OK on success, or an im_af_err_t value on failure.
 * @note For IM_AF_AUDIO_DEVICE_AIC_PLAYBACK prefer
 *       im_af_device_playback_acquire(): the device layer owns that stream so
 *       it survives playback stop/start and LOOP dependency changes.
 * @note Configure all AIC streams before starting the capture session. A late
 *       open rejected by the controller returns IM_AF_ERR_BUSY; this API never
 *       suspends existing streams to retry their controller configuration.
 * @note Concurrent open or cleanup of the same role returns IM_AF_ERR_BUSY.
 *       Device references include these in-progress lifecycle operations.
 *       On failure, stream_out remains NULL. If SDK rollback fails, the device
 *       layer retains its DMA buffer and retries cleanup on the next open or
 *       final device_deinit; no failed-open handle is transferred to the caller.
 */
int im_af_device_open(const im_af_device_cfg_t *cfg, imaf_stream_t **stream_out);
/**
 * @brief Close an opened stream.
 * @param stream Stream handle; NULL is treated as a no-op.
 * @return IM_AF_OK when the stream was closed (a failing stop is only logged),
 *         or an error when close/worker cleanup needs a retry using this handle.
 * @note A playback close with a LOOP dependency returns BUSY without stopping
 *       that dependency. Task context only; joins the keepalive worker.
 *       The caller must quiesce its own I/O and handle users before closing;
 *       the device layer joins only its internal keepalive worker. Worker join
 *       runs without the manager or I/O locks, with the role reserved until it
 *       completes. Reacquiring that role during cleanup returns BUSY.
 */
int im_af_device_close(imaf_stream_t *stream);

/**
 * @brief Acquire the shared AIC playback stream for exclusive use.
 *
 * The device layer owns one physical AIC playback stream for the board and
 * keeps it configured across playback sessions. Starting or stopping playback
 * therefore never opens or closes a controller stream, and a LOOP stream that
 * depends on it is not torn down by playback handovers.
 *
 * The first caller opens the stream (PREPARED, not started). A later caller
 * with a different PCM format is rejected with IM_AF_ERR_FORMAT: while a LOOP
 * stream depends on the playback stream their formats must match.
 *
 * Check for keepalive with im_af_device_playback_keepalive_acquire() before
 * using the ordinary write/start/stop/flush APIs. Return the AIC handle with
 * im_af_device_playback_release().
 * Only one player or mixer may hold it, including before start/first PCM. This
 * usage claim is independent of the service hold and the single LOOP dependency.
 *
 * @param cfg Role (must be IM_AF_AUDIO_DEVICE_AIC_PLAYBACK), PCM format, and
 *            backend timing configuration.
 * @param[out] stream_out Receives the shared playback stream handle.
 * @return IM_AF_OK, IM_AF_ERR_BUSY while playback is owned, opening or closing,
 *         IM_AF_ERR_FORMAT for a conflicting format, or another error code.
 */
int im_af_device_playback_acquire(const im_af_device_cfg_t *cfg,
                                  imaf_stream_t **stream_out);

/**
 * @brief Release exclusive playback usage and stop the shared stream.
 *
 * With a running LOOP dependency, playback retains queued reference data and
 * appends silence without restarting capture or LOOP. The worker retries real
 * stream faults through coordinated recovery, with backoff on failure.
 * The shared stream stays configured while the service or the LOOP stream still
 * holds it; otherwise it is closed and the worker is joined. Removing the
 * LOOP dependency, or explicitly stopping LOOP, stops idle keepalive
 * even while a service remains.
 * @param stream Handle returned by im_af_device_playback_acquire().
 * @return IM_AF_OK on success, IM_AF_ERR_BAD_STATE for an unknown handle, or a
 *         stop/close/join error. On error the ownership claim and handle remain
 *         valid for retrying release; do not resume I/O after close has begun.
 */
int im_af_device_playback_release(imaf_stream_t *stream);

/**
 * @brief Acquire the PWMA side of continuous playback with a running AIC LOOP.
 * @param aic Exclusively acquired shared AIC playback handle.
 * @param pwma_out Receives the device-owned speaker handle on success.
 * @return IM_AF_OK, IM_AF_ERR_UNSUPPORTED without a running LOOP, or an error.
 * @note Task context. Release PWMA before releasing the shared AIC handle.
 */
int im_af_device_playback_keepalive_acquire(imaf_stream_t *aic, imaf_stream_t **pwma_out);
/** Release the PCM client; keep both transports live while LOOP is running. */
int im_af_device_playback_keepalive_release(imaf_stream_t *pwma);
/** Submit the same PCM frames to both transports. Returns frames or an error. */
int im_af_device_playback_keepalive_write(imaf_stream_t *pwma, const void *data,
                              uint32_t frames, uint32_t timeout_ms);
/** Wait for the final PCM frame to reach PWMA while maintaining keepalive silence. */
int im_af_device_playback_keepalive_drain(imaf_stream_t *pwma, uint32_t timeout_ms);

/**
 * @brief Acquire the single service hold on shared AIC playback.
 *
 * Held by the player service for its lifetime so the stream stays configured
 * between playback sessions. Acquiring this hold does not start TX;
 * a running LOOP independently keeps AIC TX and PWMA running.
 * This API is not reference counted: a second acquire returns BUSY, including
 * from the same caller. Only a successful acquirer may call service_release().
 * It represents the one IMAF player service, not separate app ownership.
 * @param cfg Role, PCM format, and backend timing configuration.
 * @return IM_AF_OK, IM_AF_ERR_BUSY while the service hold exists or playback is
 *         opening/closing, IM_AF_ERR_FORMAT on format conflict, or another error.
 * @note Task context only. The service owner must balance acquire and release.
 */
int im_af_device_playback_service_acquire(const im_af_device_cfg_t *cfg);

/**
 * @brief Release the single service hold on shared AIC playback.
 *
 * One release removes the hold. Playback closes only when there is no playback
 * usage owner and no LOOP dependency; otherwise their claims remain unchanged.
 * On close/join failure, the service hold remains for retrying release; new
 * acquisitions cannot reuse a partially closed stream.
 * A caller whose acquire failed (including BUSY) must not call this function.
 * @return IM_AF_OK on success, or a close/join error requiring a release retry.
 * @note Task context only; may wait for the internal worker during close.
 */
int im_af_device_playback_service_release(void);

/**
 * @brief Initialize the shared device layer.
 * @return IM_AF_OK on success.
 * @note Initialization calls are reference counted and may be repeated.
 */
int im_af_device_init(void);
/**
 * @brief Release one shared device initialization reference.
 * @return IM_AF_OK on success, IM_AF_ERR_BUSY while streams remain acquired,
 *         or a failed-open cleanup/SDK deinit error. Failure retains the last
 *         initialization reference for retry.
 */
int im_af_device_deinit(void);

#endif /* IM_AF_DEVICE_H */
