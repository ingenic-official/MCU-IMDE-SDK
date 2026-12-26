#ifndef IM_AF_CAP_H
#define IM_AF_CAP_H

#include <stdbool.h>
#include <stdint.h>
#include "im_af_types.h"

/**
 * @brief Selectable cap output routes.
 *
 * Values are bit flags and may be combined in im_af_cap_cfg_t::cap_output_mask.
 */
typedef enum {
    IM_AF_CAP_OUTPUT_CAP = 1u << 0,  /**< Raw microphone cap. */
    IM_AF_CAP_OUTPUT_LOOP = 1u << 1, /**< Playback loop input. */
    /** 3A duplex output used for listening. */
    IM_AF_CAP_OUTPUT_PROCESSED = 1u << 2,
    /** 3A auxiliary output used by voice interaction (KWS/VI). It is produced
     *  in a buffer separate from IM_AF_CAP_OUTPUT_PROCESSED. */
    IM_AF_CAP_OUTPUT_PROCESSED_FOR_VI = 1u << 3,
} im_af_cap_output_t;

/**
 * @brief Synchronous callback invoked for every delivered cap frame.
 * @param output_mask Output route the frame was delivered on.
 * @param frame Borrowed frame valid only for the duration of the callback.
 * @param user_data Context registered by im_af_cap_subscribe().
 * @note Copy frame->data before returning if it must be retained.
 * @note Invoked once per selected route, from the cap worker thread.
 */
typedef void (*im_af_cap_frame_cb)(im_af_cap_output_t output_mask,
                                   const im_af_frame_t *frame,
                                   void *user_data);

/** 3A tuning INI path buffer capacity in bytes, including the terminator. */
#define IM_AF_CAP_3A_INI_PATH_LEN_MAX 96u

/**
 * @brief Cap-side 3A processing settings.
 * @note Frame synchronization is owned by 3A and uses these pairing settings.
 */
typedef struct {
    bool enabled;              /**< Run 3A regardless of output mask. */
    int loop_cap_diff_ms;      /**< Expected loop timestamp minus cap timestamp. */
    uint32_t sync_tolerance_us; /**< Maximum accepted pairing error. */
    /** Null-terminated 3A tuning INI path; required when enabled, with no default.
     *  im_af_cap_init() copies it with the configuration. Empty or unterminated
     *  paths are rejected. */
    char ini_path[IM_AF_CAP_3A_INI_PATH_LEN_MAX];
} im_af_cap_3a_cfg_t;

/**
 * @brief Cap session configuration.
 */
typedef struct {
    im_af_pcm_format_t format; /**< PCM format produced by cap. */
    bool loop_enabled;        /**< Enable playback-loop input. */
    uint32_t frames_per_period; /**< Frames read from the backend per callback. */
    uint32_t periods_per_buffer; /**< Requested backend buffering in periods. */
    uint32_t cap_output_mask; /**< Routes delivered; zero selects cap or
                                      processed by default. Multiple bits are
                                      allowed, including the independent VI
                                      processed route. */
    im_af_cap_3a_cfg_t audio_3a; /**< Optional cap-side 3A and frame pairing. */
} im_af_cap_cfg_t;

/**
 * @brief Fill a configuration structure with default cap settings.
 * @param[out] cfg Configuration structure to initialize.
 * @return IM_AF_OK on success, or IM_AF_ERR_INVALID_PARAM when cfg is NULL.
 */
int im_af_cap_cfg_default(im_af_cap_cfg_t *cfg);

/**
 * @brief Query the current cap stream state.
 * @param[out] state Receives the current stream state.
 * @return IM_AF_OK on success, or an im_af_err_t value on failure.
 */
int im_af_cap_get_state(im_af_stream_state_t *state);

/**
 * @brief Set logical cap input volume.
 * @param volume Logical volume percentage in the range
 *               0..IM_AF_VOLUME_MAX_PERCENT; values above 100 use software gain.
 * @return IM_AF_OK on success, or an im_af_err_t value on failure.
 * @note The backend uses hardware volume when available and falls back to
 *       software PCM gain when hardware volume is unsupported.
 */
int im_af_cap_set_volume(uint32_t volume);
/**
 * @brief Get the logical cap input volume.
 * @param[out] volume Receives the configured logical volume.
 * @return IM_AF_OK on success, or an im_af_err_t value on failure.
 */
int im_af_cap_get_volume(uint32_t *volume);
/**
 * @brief Set or clear cap input mute.
 * @param mute true to mute, false to unmute.
 * @return IM_AF_OK on success, or an im_af_err_t value on failure.
 */
int im_af_cap_set_mute(bool mute);

/**
 * @brief Register the frame callback for a cap session.
 * @param callback Callback invoked synchronously for each delivered route.
 * @param user_data Context passed to callback.
 * @return IM_AF_OK on success, or an im_af_err_t value on failure.
 * @note Multiple callback/context pairs may be registered on one cap session.
 *       Every subscriber receives each route enabled by
 *       im_af_cap_cfg_t::cap_output_mask and can use output_mask to select
 *       the route it needs.
 * @note Registering the same callback/context pair twice returns
 *       IM_AF_ERR_BUSY; a full subscriber table returns
 *       IM_AF_ERR_NO_RESOURCE.
 * @note Callback code must not call im_af_cap_unsubscribe().
 */
int im_af_cap_subscribe(im_af_cap_frame_cb callback, void *user_data);
/**
 * @brief Remove a previously registered callback/context pair.
 * @param callback Callback function previously passed to subscribe.
 * @param user_data Context previously passed to subscribe.
 * @return IM_AF_OK on success, or another im_af_err_t value on failure.
 * @note The subscriber is removed immediately. A callback already executing
 *       is allowed to finish, but it will not be selected for later frames;
 *       its user_data must remain valid until that callback returns.
 */
int im_af_cap_unsubscribe(im_af_cap_frame_cb callback, void *user_data);

/**
 * @brief Start cap and its frame-delivery worker or retain the running stream.
 * @return IM_AF_OK on success, or an im_af_err_t value on failure.
 * @note Pair each successful start with one stop. The worker remains active
 *       until the last start reference is stopped. Call from a control thread.
 */
int im_af_cap_start(void);
/**
 * @brief Release one start reference and stop the worker on the last stop.
 * @return IM_AF_OK on success, or an im_af_err_t value on failure.
 * @note A failed final stop retains its reference for retry. Call from a
 *       control thread, not a frame callback.
 */
int im_af_cap_stop(void);

/**
 * @brief Initialize or retain the cap session.
 * @param cfg Configuration for the first successful init; NULL selects defaults.
 *            Later calls retain the existing configuration.
 * @return IM_AF_OK on success, or an im_af_err_t value on failure.
 * @note Pair every successful call with im_af_cap_deinit().
 *       Call from a control thread, not a frame callback.
 */
int im_af_cap_init(const im_af_cap_cfg_t *cfg);
/**
 * @brief Release one cap reference; only the last call stops and destroys it.
 * @return IM_AF_OK on completion, or an im_af_err_t value on failure.
 * @note Stop the caller's own start references and remove its subscribers
 *       before releasing a shared session. The final deinit also stops the
 *       worker if still running. On failure, retry deinit. Call from a
 *       control thread, not a frame callback.
 */
int im_af_cap_deinit(void);

#endif /* IM_AF_CAP_H */
