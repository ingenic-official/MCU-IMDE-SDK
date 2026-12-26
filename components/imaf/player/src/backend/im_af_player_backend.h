#ifndef IM_AF_PLAYER_BACKEND_H
#define IM_AF_PLAYER_BACKEND_H

#include "im_af_types.h"

/**
 * @brief Opaque playback backend handle.
 */
typedef struct im_af_player_backend im_af_player_backend_t;

/**
 * @brief Return the backend period size in bytes.
 * @param backend Backend handle.
 * @return Period size in bytes, or 0 when backend is NULL.
 */
uint32_t im_af_player_backend_period_bytes(const im_af_player_backend_t *backend);
/**
 * @brief Return the backend frame size in bytes.
 * @param backend Backend handle.
 * @return Frame size in bytes, or 0 when backend is NULL.
 */
uint32_t im_af_player_backend_frame_bytes(const im_af_player_backend_t *backend);
/**
 * @brief Set backend output volume.
 * @param backend Backend handle.
 * @param volume Backend-specific volume value.
 * @return IM_AF_OK on success, or an im_af_err_t value on failure.
 */
int im_af_player_backend_set_volume(im_af_player_backend_t *backend, uint32_t volume);
/**
 * @brief Set or clear backend mute.
 * @param backend Backend handle.
 * @param mute true to mute, false to unmute.
 * @return IM_AF_OK on success, or an im_af_err_t value on failure.
 */
int im_af_player_backend_set_mute(im_af_player_backend_t *backend, bool mute);
/**
 * @brief Write interleaved PCM frames to the backend.
 * @param backend Backend handle.
 * @param data Interleaved PCM input buffer.
 * @param frames Number of frames to write.
 * @param timeout_ms Maximum wait for backend capacity.
 * @return Number of frames written, or an im_af_err_t value on failure.
 */
int im_af_player_backend_write(im_af_player_backend_t *backend, const void *data,
                               uint32_t frames, uint32_t timeout_ms);
/**
 * @brief Drain queued output up to timeout_ms, then stop the backend.
 * @param backend Backend handle.
 * @param timeout_ms Maximum drain wait in milliseconds.
 * @return IM_AF_OK when drained/stopped, or an im_af_err_t value on failure.
 * @note With keepalive, waits for the PCM tail while both transports keep running.
 *       Without LOOP, TX remains unchanged until the final stop. Call from the
 *       playback worker with no concurrent backend writes or lifecycle calls.
 */
int im_af_player_backend_drain(im_af_player_backend_t *backend, uint32_t timeout_ms);
/**
 * @brief Start a playback backend.
 * @param backend Backend handle.
 * @return IM_AF_OK on success, or an im_af_err_t value on failure.
 */
int im_af_player_backend_start(im_af_player_backend_t *backend);
/**
 * @brief Stop a backend using drop or drain semantics.
 * @param backend Backend handle.
 * @param mode Stop policy.
 * @return IM_AF_OK on success, or an im_af_err_t value on failure.
 * @note Keepalive preserves both transports and already queued PCM.
 */
int im_af_player_backend_stop(im_af_player_backend_t *backend, im_af_stream_stop_mode_t mode);
/**
 * @brief Open a playback backend for a PCM format.
 * @param format PCM format required by the output device.
 * @param use_aic_path Feed aic-playback when true, alongside PWMA output;
 *                     otherwise use PWMA output only.
 * @param buffer_time_ms Backend buffer duration supplied by the player.
 * @param period_time_ms Backend service period supplied by the player.
 * @param[out] backend_out Receives the allocated backend handle.
 * @return IM_AF_OK on success, or an im_af_err_t value on failure.
 * @note If cleanup is pending on failure, close the returned partial handle.
 */
int im_af_player_backend_open(const im_af_pcm_format_t *format,
                              bool use_aic_path,
                              uint32_t buffer_time_ms,
                              uint32_t period_time_ms,
                              im_af_player_backend_t **backend_out);
/**
 * @brief Close a playback backend and release its stream.
 * @param backend Backend handle; NULL is treated as a no-op.
 * @return IM_AF_OK on completion.
 */
int im_af_player_backend_close(im_af_player_backend_t *backend);

#endif /* IM_AF_PLAYER_BACKEND_H */
