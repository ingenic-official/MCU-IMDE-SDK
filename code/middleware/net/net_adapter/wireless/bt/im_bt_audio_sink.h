/**
 * @file im_bt_audio_sink.h
 * @brief PCM playback port for a Bluetooth audio sink role.
 *
 * A Bluetooth driver that receives decoded audio (an A2DP Sink) does not talk
 * to a playback device directly. It calls this port, which feeds the SDK audio
 * framework. The port only applies the peer's absolute volume and maps the
 * Bluetooth stream lifecycle to the backend; the backend owns the input queue,
 * format conversion, prefill and the underrun/overflow policy.
 *
 * The port is the single boundary between Bluetooth and audio. This file is
 * only the dispatcher and contains no audio code: an upper layer registers
 * the implementation through im_bt_audio_sink_register_ops(). The capability
 * layer (components/bt) registers the IMAF Player backend
 * (`im_af_player_*`) from im_bt_service_init(), so a product that plays
 * Bluetooth audio must initialise that service first.
 *
 * The Player is process-wide and its output format belongs to the board, so
 * the application must initialise it before the port is opened. The port
 * never configures the hardware output.
 */
#ifndef IM_BT_AUDIO_SINK_H
#define IM_BT_AUDIO_SINK_H

#include <stdbool.h>
#include <stdint.h>

#include "im_error.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Maximum interleaved channel count accepted by im_bt_audio_sink_open(). */
#define IM_BT_AUDIO_SINK_MAX_CHANNELS 2U
/** Maximum frame count accepted by one im_bt_audio_sink_write() call. */
#define IM_BT_AUDIO_SINK_MAX_FRAMES 1024U

/** @brief Playback port state. */
typedef enum {
    IM_BT_AUDIO_SINK_CLOSED = 0, /**< No stream is open. */
    IM_BT_AUDIO_SINK_OPEN,       /**< Stream is open but not started. */
    IM_BT_AUDIO_SINK_RUNNING,    /**< Stream is consuming PCM. */
    IM_BT_AUDIO_SINK_ERROR,      /**< The backend failed. */
} im_bt_audio_sink_state_t;

/** @brief Playback port operations. */
typedef struct {
    /** @brief Open a stream for interleaved PCM at @p rate / @p channels. */
    error_code_t (*open)(uint32_t sample_rate_hz, uint8_t channels);
    /** @brief Queue @p frames of interleaved PCM; non-blocking when timeout is 0. */
    error_code_t (*write)(const int16_t *pcm, uint32_t frames, uint32_t timeout_ms);
    /** @brief Stop the stream, keeping it open for a later restart. */
    error_code_t (*stop)(void);
    /** @brief Stop and close the stream. */
    error_code_t (*close)(void);
    /** @brief Apply the peer's absolute volume (0..127). */
    error_code_t (*volume_set)(uint8_t volume_0_127);
    /** @brief Return the current port state. */
    im_bt_audio_sink_state_t (*state_get)(void);
} im_bt_audio_sink_ops_t;

/**
 * @brief Register the playback port implementation.
 *
 * There is no built-in default: until this call, every other port function
 * returns IM_ERR_NOT_READY. Registering again replaces the previous table.
 *
 * @param ops Operations; must stay valid for the program lifetime.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM when ops is NULL.
 */
error_code_t im_bt_audio_sink_register_ops(const im_bt_audio_sink_ops_t *ops);

/**
 * @brief Open a stream through the registered port.
 *
 * Opens the backend stream immediately, so a resource failure is reported
 * here rather than on the first write. A stream that is already open is
 * stopped first, so a codec reconfiguration can reuse the port without
 * leaking the previous task.
 *
 * @param sample_rate_hz Source rate; 0 is rejected
 * @param channels 1..IM_BT_AUDIO_SINK_MAX_CHANNELS
 * @return IM_OK on success, IM_ERR_INVALID_PARAM for an out-of-range rate or
 *         channel count, IM_ERR_NOT_READY when the shared Player has not been
 *         initialised by the application, or the backend error
 */
error_code_t im_bt_audio_sink_open(uint32_t sample_rate_hz, uint8_t channels);

/**
 * @brief Write interleaved PCM through the registered port.
 *
 * @param pcm Interleaved S16LE samples
 * @param frames Frame count, at most IM_BT_AUDIO_SINK_MAX_FRAMES
 * @param timeout_ms Backend queue timeout; 0 is non-blocking
 * @return IM_OK on success, IM_ERR_INVALID_PARAM when pcm is NULL, frames is 0
 *         or frames exceeds IM_BT_AUDIO_SINK_MAX_FRAMES, IM_ERR_NOT_READY when
 *         no stream is open, IM_ERR_BUSY when the backend queue is full, or
 *         the backend error
 */
error_code_t im_bt_audio_sink_write(const int16_t *pcm, uint32_t frames, uint32_t timeout_ms);

/** @brief Stop the stream through the registered port. */
error_code_t im_bt_audio_sink_stop(void);

/** @brief Close the stream through the registered port. */
error_code_t im_bt_audio_sink_close(void);

/** @brief Apply the absolute volume through the registered port. */
error_code_t im_bt_audio_sink_set_volume(uint8_t volume_0_127);

/**
 * @brief Get the current port state.
 *
 * @param state_out Receives the state
 * @return IM_OK on success, IM_ERR_INVALID_PARAM when state_out is NULL,
 *         IM_ERR_NOT_READY when no port is registered,
 *         IM_ERR_UNSUPPORTED when the port has no state_get entry
 */
error_code_t im_bt_audio_sink_get_state(im_bt_audio_sink_state_t *state_out);

#ifdef __cplusplus
}
#endif

#endif /* IM_BT_AUDIO_SINK_H */
