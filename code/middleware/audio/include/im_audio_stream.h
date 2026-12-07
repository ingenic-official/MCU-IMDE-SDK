/**
 * @file im_audio_stream.h
 * @brief Basic audio stream object, buffer geometry, and lifecycle APIs.
 */
#ifndef IM_AUDIO_STREAM_H
#define IM_AUDIO_STREAM_H

#include "im_audio_buffer_types.h"
#include "im_audio_controller_adapter.h"
#include "im_error.h"
#include "im_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Lifecycle state of one caller-owned basic audio stream. */
typedef enum {
    IM_AUDIO_STREAM_STATE_RESET = 0U,
    IM_AUDIO_STREAM_STATE_CONFIGURED,
    IM_AUDIO_STREAM_STATE_PREPARED,
    IM_AUDIO_STREAM_STATE_RUNNING,
    IM_AUDIO_STREAM_STATE_XRUN,
    IM_AUDIO_STREAM_STATE_ERROR,
} im_audio_stream_state_t;

/** @name Period and transport event flags
 *  @{
 */
#define IM_AUDIO_STREAM_EVENT_FLAG_NONE             (0U)
#define IM_AUDIO_STREAM_EVENT_FLAG_DISCONTINUITY  (1UL << 0U)
#define IM_AUDIO_STREAM_EVENT_FLAG_TIMESTAMP_ESTIMATED (1UL << 2U)
#define IM_AUDIO_STREAM_EVENT_FLAG_XRUN           (1UL << 3U)
/** @} */

/** @name Stream notification events
 *  @{
 */
#define IM_AUDIO_STREAM_NOTIFY_PERIOD_COMPLETE (1UL << 0U)
#define IM_AUDIO_STREAM_NOTIFY_DATA_AVAILABLE  (1UL << 1U)
#define IM_AUDIO_STREAM_NOTIFY_SPACE_AVAILABLE (1UL << 2U)
#define IM_AUDIO_STREAM_NOTIFY_XRUN             (1UL << 3U)
#define IM_AUDIO_STREAM_NOTIFY_ERROR            (1UL << 4U)
/** @} */

/** @brief Stream format and fixed cyclic-buffer geometry. */
typedef struct {
    /** PCM format at the stream buffer boundary. */
    im_audio_stream_format_t format;
    /** Number of complete audio frames in one transport period. */
    uint32_t period_frames;
    /** Number of periods in the cyclic stream buffer. */
    uint32_t period_count;
    /** Minimum playback frames queued before start; 0 selects one period. */
    uint32_t min_start_frames;
    /** FIFO service mode used by the linked controller. */
    im_audio_transfer_mode_t transfer_mode;
    /** Clock-domain identifier assigned by the owning device/path. */
    uint32_t clock_domain_id;
} im_audio_stream_config_t;

/** @brief Calculated memory layout for one stream configuration. */
typedef struct {
    /** Bytes used to store one channel sample in memory. */
    uint32_t memory_sample_bytes;
    /** Bytes used to store one complete multi-channel audio frame. */
    uint32_t frame_bytes;
    /** Bytes occupied by one transport period. */
    uint32_t period_bytes;
    /** Minimum bytes required by the complete cyclic buffer. */
    uint32_t buffer_bytes;
} im_audio_stream_layout_t;

/** @brief Latest hardware-facing stream position snapshot. */
typedef struct {
    /** Monotonic timestamp associated with the position, in microseconds. */
    uint64_t timestamp_us;
    /** Number of audio frames advanced by the hardware transport. */
    uint64_t frame_position;
    /** Monotonically increasing completed-period sequence. */
    uint32_t sequence;
    /** Most recently completed period modulo period_count. */
    uint32_t period_index;
    /** Position and continuity flags defined by the stream transport. */
    uint32_t flags;
} im_audio_stream_position_t;

/** @brief A contiguous borrowed or writable view into the stream ring. */
typedef struct {
    /** PCM data address. Capture views are read-only by contract. */
    void *data;
    /** Number of complete frames in the view. */
    uint32_t frame_count;
    /** Number of valid PCM bytes in the view. */
    uint32_t byte_count;
    /** Position metadata for the first frame in the view. */
    im_audio_stream_position_t position;
} im_audio_stream_frame_view_t;

/** @brief Period completion information supplied by a transport. */
typedef struct {
    /** Most recently completed period modulo period_count. */
    uint32_t completed_period_index;
    /** Monotonic completion timestamp in microseconds. */
    uint64_t timestamp_us;
} im_audio_stream_period_event_t;

typedef struct im_audio_stream_handle im_audio_stream_handle_t;

/**
 * @brief IRQ-safe notification hook for a basic stream.
 * @param stream Stream that produced the event.
 * @param event_mask Events composed from IM_AUDIO_STREAM_NOTIFY_*.
 * @param user_data Caller-owned notification context.
 * @note The hook may run in interrupt context. It must not block, copy PCM,
 *       run an algorithm, or change stream/controller state.
 */
typedef void (*im_audio_stream_notify_t)(im_audio_stream_handle_t *stream,
                                         uint32_t event_mask,
                                         void *user_data);

/** @brief Hardware transport hooks used by a basic stream. */
typedef struct {
    /** Prepare the caller-owned buffer and transport resources. */
    error_code_t (*prepare)(void *context,
                            const im_audio_stream_config_t *config,
                            const im_audio_stream_layout_t *layout,
                            const im_audio_stream_buffer_t *buffer);
    /** Arm or start the transport. */
    error_code_t (*start)(void *context);
    /** Stop the transport immediately. */
    error_code_t (*stop)(void *context);
    /** Release transport resources while keeping the stream configured. */
    error_code_t (*release)(void *context);
    /** Make one capture range coherent before the CPU reads it. */
    error_code_t (*read_sync)(void *context,
                              void *data,
                              uint32_t data_bytes);
    /** Make one playback range visible after the CPU writes it. */
    error_code_t (*write_sync)(void *context,
                               const void *data,
                               uint32_t data_bytes);
} im_audio_stream_transport_ops_t;

/** @brief Caller-owned runtime object for one playback, capture, or loop stream. */
struct im_audio_stream_handle {
    /** Opaque hardware-path context supplied by the stream owner (for example
     *  an Audio Core device record). Used for validity checks only. */
    void *hw_context;
    /** Single playback, capture, or loop stream selection. */
    im_audio_stream_t stream;
    /** Current basic-stream lifecycle state. */
    im_audio_stream_state_t state;
    /** Active stream configuration. */
    im_audio_stream_config_t config;
    /** Calculated memory layout for @p config. */
    im_audio_stream_layout_t layout;
    /** Attached caller-owned PCM buffer. */
    im_audio_stream_buffer_t buffer;
    /** Latest position snapshot maintained by the transport. */
    im_audio_stream_position_t position;
    /** Hardware-completed frame position. */
    uint64_t hw_frame_position;
    /** Application-owned read or write frame position. */
    uint64_t sw_frame_position;
    /** Current outstanding borrowed view kind: 0 none, 1 read, 2 write. */
    uint32_t view_kind;
    /** Number of frames in the outstanding borrowed view. */
    uint32_t view_frames;
    /** Start position of the outstanding borrowed view. */
    uint64_t view_frame_position;
    /** Optional transport implementation. */
    const im_audio_stream_transport_ops_t *transport_ops;
    /** Context passed to the transport implementation. */
    void *transport_context;
    /** Optional IRQ-safe event notification hook. */
    im_audio_stream_notify_t notify;
    /** Caller-owned context passed to @p notify. */
    void *notify_user_data;
};

/**
 * @brief Calculate stream buffer geometry without changing a stream object.
 * @param config Stream format and period configuration.
 * @param layout_out Calculated layout.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_audio_stream_layout_calculate(
    const im_audio_stream_config_t *config,
    im_audio_stream_layout_t *layout_out);

/**
 * @brief Register a caller-owned basic stream object to one hardware path.
 * @param handle Stream object to initialize.
 * @param hw_context Persistent caller-owned hardware-path context.
 * @param stream Single playback, capture, or loop selection.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_audio_stream_attach(im_audio_stream_handle_t *handle,
                                    void *hw_context,
                                    im_audio_stream_t stream);

/**
 * @brief Configure PCM and period geometry for one reset stream.
 * @note The stream owner must configure the hardware path before calling
 *       im_audio_stream_prepare().
 */
error_code_t im_audio_stream_configure(im_audio_stream_handle_t *handle,
                                       const im_audio_stream_config_t *config);

/**
 * @brief Remove the configuration from a stream without an attached buffer.
 */
error_code_t im_audio_stream_unconfigure(im_audio_stream_handle_t *handle);

/**
 * @brief Attach one contiguous caller-owned PCM buffer.
 * @note The usable ring occupies the first @p handle->layout.buffer_bytes
 *       bytes. Any additional caller-provided bytes are not used.
 */
error_code_t im_audio_stream_buffer_attach(im_audio_stream_handle_t *handle,
                                           const im_audio_stream_buffer_t *buffer);

/** @brief Detach the PCM buffer from a configured, unprepared stream. */
error_code_t im_audio_stream_buffer_detach(im_audio_stream_handle_t *handle);

/**
 * @brief Attach an optional hardware transport to a configured stream.
 * @note The transport object and context remain caller-owned.
 */
error_code_t im_audio_stream_transport_attach(im_audio_stream_handle_t *handle,
                                              const im_audio_stream_transport_ops_t *ops,
                                              void *context);

/**
 * @brief Detach the transport from a configured, unprepared stream.
 * @note The transport owner must release its prepared resources first.
 */
error_code_t im_audio_stream_transport_detach(im_audio_stream_handle_t *handle);

/**
 * @brief Attach or clear the IRQ-safe stream notification hook.
 * @note The hook can be changed only while the stream is not running.
 *       Passing NULL clears the existing hook and user data.
 */
error_code_t im_audio_stream_notify_attach(im_audio_stream_handle_t *handle,
                                           im_audio_stream_notify_t notify,
                                           void *user_data);

/**
 * @brief Verify the configured hardware path and attached ring, then enter
 *        PREPARED.
 * @note This operation does not start the hardware path.
 */
error_code_t im_audio_stream_prepare(im_audio_stream_handle_t *handle);

/** @brief Return a non-running prepared stream to CONFIGURED state. */
error_code_t im_audio_stream_unprepare(im_audio_stream_handle_t *handle);

/**
 * @brief Start the prepared transport.
 * @note The stream owner starts the controller and codec hardware path before
 *       or after this call according to its direction-specific sequencing.
 * @note Playback must have at least config.min_start_frames queued before this
 *       call; capture and loop streams have no prefill requirement.
 */
error_code_t im_audio_stream_start(im_audio_stream_handle_t *handle);

/** @brief Stop the running stream and return it to PREPARED. */
error_code_t im_audio_stream_stop(im_audio_stream_handle_t *handle);

/**
 * @brief Acquire contiguous capture frames without copying.
 * @note The returned view must be released before another read acquire.
 */
error_code_t im_audio_stream_read_acquire(im_audio_stream_handle_t *handle,
                                          uint32_t max_frames,
                                          im_audio_stream_frame_view_t *view_out);

/** @brief Release the complete view returned by read_acquire(). */
error_code_t im_audio_stream_read_release(im_audio_stream_handle_t *handle);

/**
 * @brief Copy available capture frames into caller storage.
 * @param frames_out Number of frames copied.
 * @param position_out Optional metadata for the first copied frame.
 */
error_code_t im_audio_stream_read(im_audio_stream_handle_t *handle,
                                  void *dst,
                                  uint32_t max_frames,
                                  uint32_t *frames_out,
                                  im_audio_stream_position_t *position_out);

/**
 * @brief Acquire contiguous writable playback frames without copying.
 * @note The returned view must be committed before another write acquire.
 */
error_code_t im_audio_stream_write_acquire(im_audio_stream_handle_t *handle,
                                           uint32_t max_frames,
                                           im_audio_stream_frame_view_t *view_out);

/** @brief Commit the complete view returned by write_acquire(). */
error_code_t im_audio_stream_write_commit(im_audio_stream_handle_t *handle);

/** @brief Copy caller PCM into available playback ring space. */
error_code_t im_audio_stream_write(im_audio_stream_handle_t *handle,
                                   const void *src,
                                   uint32_t max_frames,
                                   uint32_t *frames_out);

/**
 * @brief Submit one completed-period notification from a transport.
 * @note Each successful call represents exactly one completed period and
 *       advances the hardware frame position by config.period_frames.
 *       Transports that aggregate multiple completions shall call this
 *       function once for each completed period.
 * @note This function updates stream state and pointers, then invokes the
 *       optional IRQ-safe stream notifier. It never performs application or
 *       algorithm data processing and is safe for IRQ use.
 */
error_code_t im_audio_stream_transport_period_complete(im_audio_stream_handle_t *handle,
                                                       const im_audio_stream_period_event_t *event);

/**
 * @brief Submit a fatal transport error, enter ERROR, and notify the waiter.
 */
error_code_t im_audio_stream_transport_error(im_audio_stream_handle_t *handle,
                                             uint32_t flags);

#ifdef __cplusplus
}
#endif

#endif /* IM_AUDIO_STREAM_H */
