/**
 * @file im_setting_volume.h
 * @brief Persisted input/output volume shared by the settings page and the
 *        audio applications.
 *
 * The values live in the "audio" object of /fs/system/volume.json:
 *
 *     "audio": {"volume_out": 100, "volume_in": 100}
 *
 * Output stores playback gain as a percentage (100 is unity). Input stores
 * the capture slider level as a percentage (10 per step). Missing values
 * default to 100. The settings page writes when a slider is released.
 */
#ifndef IM_SETTING_VOLUME_H
#define IM_SETTING_VOLUME_H

#include <stdint.h>

#include "im_error.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Volume configuration shared by the apps. */
#define IM_SETTING_VOLUME_JSON_PATH "/fs/system/volume.json"

/** @brief Volume used when the file or the field is absent. */
#define IM_SETTING_VOLUME_DEFAULT_PERCENT 100u

/** @brief Highest gain percentage the audio framework accepts. */
#define IM_SETTING_VOLUME_MAX_PERCENT 150u

/** @brief Highest UI volume level shared with the audio applications. */
#define IM_SETTING_VOLUME_LEVEL_MAX 10u

/** @brief Persisted gain percentages for the playback and capture paths. */
typedef struct {
    uint32_t output; /**< Player output gain. */
    uint32_t input;  /**< Capture input gain. */
} im_setting_volume_t;

/**
 * @brief Read the persisted volume
 *
 * The document is small and the callers run either at app init or on a settings
 * page event, never in a sample path, so the file is read on every call.
 * Out-of-range values are clamped.
 *
 * @param[out] out Receives the configuration; filled with the defaults when
 *                  the document cannot be allocated
 * @return IM_OK, IM_ERR_INVALID_PARAM for a NULL output, or IM_ERR_NO_MEMORY
 *         when the document cannot be allocated
 */
error_code_t im_setting_volume_get(im_setting_volume_t *out);

/**
 * @brief Write the volume into the device configuration
 *
 * The current document is loaded and only its "audio" object is replaced, so
 * the other fields stay intact. Values above IM_SETTING_VOLUME_MAX_PERCENT are
 * clamped before saving.
 *
 * @param[in] config Volume to persist
 * @return IM_OK, IM_ERR_INVALID_PARAM for a NULL configuration,
 *         IM_ERR_NO_MEMORY when the document cannot be extended, or IM_ERR_IO
 *         when the file cannot be written
 */
error_code_t im_setting_volume_save(const im_setting_volume_t *config);

/**
 * @brief Map a UI volume level to the gain percentage applied to IMAF
 *
 * The settings page and the audio applications share this curve, so the same
 * persisted percentage always comes back as the same slider level.
 *
 * @param level Level in 0..IM_SETTING_VOLUME_LEVEL_MAX; higher values clamp
 * @return Gain percentage in 0..IM_SETTING_VOLUME_MAX_PERCENT
 */
uint32_t im_setting_volume_level_to_percent(uint32_t level);

/**
 * @brief Nearest UI level for a gain percentage
 * @param percent Gain percentage
 * @return Level in 0..IM_SETTING_VOLUME_LEVEL_MAX
 */
uint32_t im_setting_volume_percent_to_level(uint32_t percent);

#ifdef __cplusplus
}
#endif

#endif /* IM_SETTING_VOLUME_H */
