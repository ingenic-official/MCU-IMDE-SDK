/**
 * @file im_setting_volume.c
 * @brief Persisted input/output volume in the device configuration file.
 */

#include "im_setting_volume.h"

#include "cJSON.h"
#include "json_utils.h"

#define IM_SETTING_VOLUME_AUDIO_KEY "audio"
#define IM_SETTING_VOLUME_OUTPUT_KEY "volume_out"
#define IM_SETTING_VOLUME_INPUT_KEY "volume_in"

/* One curve for the settings page and the audio applications. Levels 8..10
 * amplify above unity, which is why the audio framework accepts 150 %. */
static const uint32_t s_im_setting_volume_levels[IM_SETTING_VOLUME_LEVEL_MAX + 1u] = {
    0u, 10u, 30u, 50u, 70u, 80u, 90u, 100u, 115u, 130u, 150u
};

uint32_t im_setting_volume_level_to_percent(uint32_t level)
{
    if (level > IM_SETTING_VOLUME_LEVEL_MAX) {
        level = IM_SETTING_VOLUME_LEVEL_MAX;
    }
    return s_im_setting_volume_levels[level];
}

uint32_t im_setting_volume_percent_to_level(uint32_t percent)
{
    uint32_t best_level = 0u;
    uint32_t best_diff = UINT32_MAX;
    uint32_t level;

    for (level = 0u; level <= IM_SETTING_VOLUME_LEVEL_MAX; level++) {
        uint32_t gain = s_im_setting_volume_levels[level];
        uint32_t diff = (gain > percent) ? (gain - percent) : (percent - gain);

        if (diff < best_diff) {
            best_diff = diff;
            best_level = level;
        }
    }
    return best_level;
}

static uint32_t im_setting_volume_clamp(uint32_t volume)
{
    return volume > IM_SETTING_VOLUME_MAX_PERCENT ?
               IM_SETTING_VOLUME_MAX_PERCENT : volume;
}

static uint32_t im_setting_volume_field(const cJSON *audio, const char *key)
{
    const cJSON *item;

    if (audio == NULL) {
        return IM_SETTING_VOLUME_DEFAULT_PERCENT;
    }
    item = cJSON_GetObjectItem(audio, key);
    if (item == NULL || !cJSON_IsNumber(item)) {
        return IM_SETTING_VOLUME_DEFAULT_PERCENT;
    }
    if (item->valueint < 0) {
        return 0u;
    }
    return im_setting_volume_clamp((uint32_t)item->valueint);
}

error_code_t im_setting_volume_get(im_setting_volume_t *out)
{
    cJSON *root;
    cJSON *audio;

    if (out == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    root = json_load(IM_SETTING_VOLUME_JSON_PATH);
    if (root == NULL) {
        out->output = IM_SETTING_VOLUME_DEFAULT_PERCENT;
        out->input = IM_SETTING_VOLUME_DEFAULT_PERCENT;
        return IM_ERR_NO_MEMORY;
    }

    audio = cJSON_GetObjectItem(root, IM_SETTING_VOLUME_AUDIO_KEY);
    out->output = im_setting_volume_field(audio, IM_SETTING_VOLUME_OUTPUT_KEY);
    out->input = im_setting_volume_field(audio, IM_SETTING_VOLUME_INPUT_KEY);
    json_release(root);
    return IM_OK;
}

error_code_t im_setting_volume_save(const im_setting_volume_t *config)
{
    cJSON *root;
    cJSON *audio;
    int ret;

    if (config == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    root = json_load(IM_SETTING_VOLUME_JSON_PATH);
    if (root == NULL) {
        return IM_ERR_NO_MEMORY;
    }

    cJSON_DeleteItemFromObject(root, IM_SETTING_VOLUME_AUDIO_KEY);
    audio = cJSON_AddObjectToObject(root, IM_SETTING_VOLUME_AUDIO_KEY);
    if (audio == NULL) {
        json_release(root);
        return IM_ERR_NO_MEMORY;
    }
    cJSON_AddNumberToObject(audio, IM_SETTING_VOLUME_OUTPUT_KEY,
                            (double)im_setting_volume_clamp(config->output));
    cJSON_AddNumberToObject(audio, IM_SETTING_VOLUME_INPUT_KEY,
                            (double)im_setting_volume_clamp(config->input));

    ret = json_save(IM_SETTING_VOLUME_JSON_PATH, root);
    json_release(root);
    return ret == 0 ? IM_OK : IM_ERR_IO;
}
