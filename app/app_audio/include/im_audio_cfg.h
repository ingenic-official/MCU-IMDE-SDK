/**
 * @file im_audio_cfg.h
 * @brief Audio settings, shared volume, and gain conversion APIs.
 */

#ifndef IM_AUDIO_CFG_H
#define IM_AUDIO_CFG_H

#include <stdbool.h>

/** @brief Audio application configuration. */
typedef struct {
   unsigned int play_volume;   /**< Playback gain percentage. */
   unsigned int cap_volume;   /**< Capture gain percentage. */
   float kws_threshold;        /**< Keyword detection threshold. */
   int kws_response_enabled;   /**< Wake-up response sound: 0 to disable; nonzero to enable. */
} im_audio_cfg_t;

/**
 * @brief Copy the configuration into memory and request a volume refresh.
 * @param cfg Configuration to copy.
 * @return 0 when copied or -1 if @p cfg is NULL.
 */
int im_set_audio_config(im_audio_cfg_t *cfg);
/** @brief Return the in-memory configuration without loading it from disk. */
im_audio_cfg_t *im_get_audio_config(void);

/**
 * @brief Save the local keyword spotting settings, excluding shared volume.
 * @param param Audio settings to save.
 * @return 0 on success or an error code on failure.
 */
int im_save_audio_param(im_audio_cfg_t *param);
/** @brief Return the in-memory settings, loading local values over defaults if not yet loaded. */
im_audio_cfg_t *im_get_audio_param(void);
/**
 * @brief Copy the default audio settings.
 * @param[out] cfg Destination configuration.
 */
void im_audio_get_default_config(im_audio_cfg_t *cfg);
/**
 * @brief Set the playback and capture fields from shared system volume settings.
 * Missing or invalid numeric settings use the system defaults.
 * @param[in,out] cfg Audio configuration to update.
 */
void im_audio_get_system_volume(im_audio_cfg_t *cfg);
/**
 * @brief Save local settings, then save and apply the changed shared volume fields.
 * @note A shared volume error is returned after the local settings have been saved.
 * @param[in] cfg Audio configuration to save.
 * @param player_changed true to save and apply playback volume; false to leave it unchanged.
 * @param capture_changed true to save and apply capture volume; false to leave it unchanged.
 * @return 0 on success, or an error code on failure.
 */
int im_audio_save_setting(im_audio_cfg_t *cfg, bool player_changed, bool capture_changed);
/** @brief Return the system playback gain percentage, or the default if it cannot be read. */
int im_audio_get_play_volume(void);
/**
 * @brief Save and apply the shared playback gain.
 * @param vol Playback gain percentage, clamped to the system range.
 * @return 0 on success or an error code on failure.
 */
int im_audio_set_play_volume(int vol);
/**
 * @brief Apply shared playback and capture volume to IMAF without saving settings.
 * @return 0 on success, including playback bad-state or capture invalid-parameter
 *         responses; other service errors are returned to the caller.
 */
int im_audio_apply_volume(void);

/** @brief Convert a playback slider level to gain using the non-linear curve. */
int im_audio_player_ui_to_volume(int ui_level);
/** @brief Convert playback gain to a slider level. */
int im_audio_player_volume_to_ui(unsigned int volume);
/** @brief Map a capture slider level to the Audio app's gain percentage. */
int im_audio_capture_ui_to_volume(int ui_level);
/** @brief Map a capture gain percentage back to an Audio slider level. */
int im_audio_capture_volume_to_ui(unsigned int volume);

/**
 * @brief Set the in-memory KWS response sound flag without saving it.
 * @param enabled 0 to disable the sound; nonzero to enable it.
 */
void im_set_kws_response_enabled(int enabled);

#endif /* IM_AUDIO_CFG_H */
