#ifndef IM_AF_CAP_BACKEND_H
#define IM_AF_CAP_BACKEND_H

#include "im_af_types.h"

/**
 * @brief Opaque cap backend.
 */
typedef struct im_af_cap_backend im_af_cap_backend_t;

/**
 * @brief Set cap input volume.
 * @param backend Backend handle.
 * @param volume Backend-specific volume value.
 * @return IM_AF_OK on success, or an im_af_err_t value on failure.
 */
int im_af_cap_backend_set_volume(im_af_cap_backend_t *backend, uint32_t volume);
/**
 * @brief Set the capture codec ALC left-channel analog gain level.
 * @param backend Capture backend handle.
 * @param level Codec-specific ALC gain level.
 * @return IM_AF_OK on success, or an im_af_err_t value on failure.
 */
int im_af_cap_backend_set_alcl_gain(im_af_cap_backend_t *backend, uint32_t level);
/**
 * @brief Check whether the active backend accepted hardware capture volume.
 * @param backend Backend handle.
 * @return true when hardware volume is active, otherwise false.
 */
bool im_af_cap_backend_hw_volume_enabled(const im_af_cap_backend_t *backend);
/**
 * @brief Check whether the active backend accepted hardware capture mute.
 * @param backend Backend handle.
 * @return true when hardware mute is active, otherwise false.
 */
bool im_af_cap_backend_hw_mute_enabled(const im_af_cap_backend_t *backend);
/**
 * @brief Set or clear cap input mute.
 * @param backend Backend handle.
 * @param mute true to mute, false to unmute.
 * @return IM_AF_OK on success, or an im_af_err_t value on failure.
 */
int im_af_cap_backend_set_mute(im_af_cap_backend_t *backend, bool mute);
/**
 * @brief Read interleaved PCM frames and frame metadata.
 * @param backend Backend handle.
 * @param data Destination buffer.
 * @param frames Maximum number of frames to read.
 * @param[out] info Information describing the first returned sample.
 * @param timeout_ms Maximum wait for input.
 * @return Number of frames read, or an im_af_err_t value on failure.
 */
int im_af_cap_backend_read_cap(im_af_cap_backend_t *backend,
                               void *data, uint32_t frames,
                               im_af_frame_info_t *info,
                               uint32_t timeout_ms);
/**
 * @brief Read interleaved PCM frames from the playback-loop stream.
 * @param backend Cap backend.
 * @param data Destination buffer.
 * @param frames Maximum number of frames to read.
 * @param[out] info Information describing the first returned sample.
 * @param timeout_ms Maximum wait for input.
 * @return Number of frames read, or an im_af_err_t value on failure.
 */
int im_af_cap_backend_read_loop(im_af_cap_backend_t *backend, void *data, uint32_t frames,
                                im_af_frame_info_t *info, uint32_t timeout_ms);
/**
 * @brief Start a cap backend.
 * @param backend Backend handle.
 * @return IM_AF_OK on success, or an im_af_err_t value on failure.
 */
int im_af_cap_backend_start(im_af_cap_backend_t *backend);
/**
 * @brief Stop LOOP and idle TX before CAP, preserving any independent PCM owner.
 * @param backend Backend handle.
 * @return IM_AF_OK on success, or an im_af_err_t value on failure. Failed
 *         stages retain their started flags and must be retried before close.
 * @note Call after the capture reader exits; lifecycle calls must be serialized.
 */
int im_af_cap_backend_stop(im_af_cap_backend_t *backend);
/**
 * @brief Open a cap backend for a PCM format and input device.
 * @param format PCM format required by the input device.
 * @param frames_per_period Number of frames read per backend period.
 * @param buffer_time_ms Backend buffer duration supplied by cap.
 * @param period_time_ms Backend service period supplied by cap.
 * @param loop_enabled Whether to open the playback-loop stream.
 * @param[out] backend_out Receives the allocated backend handle.
 * @return IM_AF_OK on success, or an im_af_err_t value on failure.
 */
int im_af_cap_backend_open(const im_af_pcm_format_t *format,
                           uint32_t frames_per_period,
                           uint32_t buffer_time_ms,
                           uint32_t period_time_ms,
                           bool loop_enabled,
                           im_af_cap_backend_t **backend_out);
/**
 * @brief Close a cap backend and release its stream.
 * @param backend Backend handle; NULL is treated as a no-op.
 * @return IM_AF_OK on completion, or an im_af_err_t value on failure. On
 *         failure the backend and remaining handles stay owned by the caller.
 * @note Call after the capture reader exits; retry this call after failure.
 */
int im_af_cap_backend_close(im_af_cap_backend_t *backend);

#endif /* IM_AF_CAP_BACKEND_H */
