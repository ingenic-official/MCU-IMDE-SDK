/**
 * @file url_audio_player_sink.h
 * @brief Send MP3 data to the audio framework player.
 */

#ifndef IM_URL_AUDIO_PLAYER_SINK_H
#define IM_URL_AUDIO_PLAYER_SINK_H

#include <stdbool.h>
#include <stdint.h>

#include "im_af_player.h"

/** @brief Player handle and settings for the sink. */
typedef struct {
    im_af_player_handle_t handle;
    const char *name;
    im_af_player_priority_t priority;
    uint32_t write_timeout_ms;
    bool external_handle; /**< True for a caller-owned handle; false otherwise. */
} url_audio_player_sink_cfg_t;

/** @brief Player sink state and resource ownership. */
typedef struct {
    bool inited; /**< True after the sink has initialized; false after release. */
    bool own_handle; /**< True if the sink owns the handle; false otherwise. */
    bool external_handle; /**< True for a caller-owned handle; false otherwise. */
    const char *name;
    im_af_player_priority_t priority;
    uint32_t write_timeout_ms;
    im_af_player_handle_t handle;
} url_audio_player_sink_t;

/**
 * @brief Initialize the sink configuration without starting the player.
 * @param[out] sink Sink to initialize. NULL is ignored.
 * @param[in] cfg Player settings, or NULL for defaults.
 */
void url_audio_player_sink_init(url_audio_player_sink_t *sink,
                                const url_audio_player_sink_cfg_t *cfg);
/**
 * @brief Release player resources owned by the sink.
 * @param[in,out] sink Sink to release. NULL is ignored.
 * @param[in] stop_first True to stop the player before releasing the sink.
 */
void url_audio_player_sink_deinit(url_audio_player_sink_t *sink, bool stop_first);
/**
 * @brief Pause the player.
 * @param[in,out] sink Sink with an active player handle.
 * @return The player result, or -1 if no handle is available.
 */
int url_audio_player_sink_pause(url_audio_player_sink_t *sink);
/**
 * @brief Resume the player.
 * @param[in,out] sink Sink with an active player handle.
 * @return The player result, or -1 if no handle is available.
 */
int url_audio_player_sink_resume(url_audio_player_sink_t *sink);
/**
 * @brief Stop playback and close the stream if the sink owns it.
 * @param[in,out] sink Sink to stop. NULL is ignored.
 * @param[in] close_after_stop Unused; the stream is closed based on ownership.
 * @return 0 after processing the stop request.
 */
int url_audio_player_sink_stop(url_audio_player_sink_t *sink, bool close_after_stop);
/**
 * @brief Signal end of stream to the player.
 * @param[in,out] sink Sink with an active player handle.
 * @return The player result, or -1 if no handle is available.
 */
int url_audio_player_sink_set_eos(url_audio_player_sink_t *sink);
/**
 * @brief Check whether the player has drained its input.
 * @param[in] sink Sink to query.
 * @return True if playback completed or the sink has no player handle; false otherwise.
 */
bool url_audio_player_sink_is_finished(url_audio_player_sink_t *sink);
/**
 * @brief Ensure an MP3 player stream is available.
 * @param[in,out] sink Sink to start.
 * @return 0 on success; -1 if the player is unavailable or cannot be opened.
 */
int url_audio_player_sink_start(url_audio_player_sink_t *sink);
/**
 * @brief Write a block of MP3 data to the player.
 * @param[in] data MP3 data.
 * @param[in] bytes Number of bytes to write.
 * @param[in,out] user_data Player sink passed as callback context.
 * @return 0 on success; -1 on failure.
 */
int url_audio_player_sink_mp3_callback(const uint8_t *data,
                                       size_t bytes,
                                       void *user_data);

#endif
