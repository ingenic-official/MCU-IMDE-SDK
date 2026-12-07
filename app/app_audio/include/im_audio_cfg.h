#ifndef IM_AUDIO_CFG_H
#define IM_AUDIO_CFG_H

#include <stdbool.h>

typedef struct {
   unsigned int play_volume;   /**< Playback gain percentage. */
   unsigned int cap_volume;   /**< Capture gain percentage. */
   float kws_threshold;        /**< Keyword detection threshold. */
   int kws_response_enabled;   /**< Enable the KWS wake-up response sound. */
} im_audio_cfg_t;

int im_set_audio_config(im_audio_cfg_t *cfg);
im_audio_cfg_t *im_get_audio_config(void);

int im_save_audio_param(im_audio_cfg_t *param);
im_audio_cfg_t *im_get_audio_param(void);
void im_audio_get_default_config(im_audio_cfg_t *cfg);
/**
 * @brief Overlay system volume on a page-local configuration when available.
 * @param[in,out] cfg Audio configuration to update.
 */
void im_audio_get_system_volume(im_audio_cfg_t *cfg);
/**
 * @brief Try to sync edited volume fields, then save the Audio settings and apply those fields.
 * @note Failure to read or save the system volume does not block the local save.
 * @param[in] cfg Audio configuration to save.
 * @param player_changed Whether the playback level changed.
 * @param capture_changed Whether the capture level changed.
 * @return 0 on success, or an error code on failure.
 */
int im_audio_save_setting(im_audio_cfg_t *cfg, bool player_changed, bool capture_changed);
/** @brief Return system playback gain, falling back to the local Audio configuration on read failure. */
int im_audio_get_play_volume(void);
int im_audio_set_play_volume(int vol);
/**
 * @brief Apply persisted playback and capture volume to IMAF.
 * @return 0 when both services accepted the values, or an error code when a
 *         running service rejected its value. Calls before service startup
 *         leave the persisted values unchanged and are applied at startup.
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

void im_set_kws_response_enabled(int enabled);

#endif // IM_AUDIO_CFG_H
