#include <stdio.h>
#include <string.h>
#include "im_audio_cfg.h"
#include "im_log.h"
#include "json_utils.h"
#include "im_af_cap.h"
#include "im_af_player.h"
#include "im_error.h"

static im_audio_cfg_t audio_param = {0};
static const im_audio_cfg_t audio_factory_param = {
    .play_volume = 100,
    .cap_volume = 80,
    .kws_threshold = 0.1f,
    .kws_response_enabled = 1,
};

/** @brief Path to the local Audio configuration file. */
#define AUDIO_PARAM_JSON_PATH "/fs/audio/config/audio_param.json"

/** @brief Whether the local configuration has been loaded (0 or 1). */
static int g_audio_param_loaded = 0;
#define IM_AUDIO_CAPTURE_MIN_VOLUME 70u
#define IM_AUDIO_CAPTURE_MAX_VOLUME 81u
#define IM_AUDIO_SYSTEM_CAPTURE_PERCENT_PER_STEP 10u
#define AUDIO_VOLUME_JSON_PATH "/fs/system/volume.json"
#define AUDIO_VOLUME_DEFAULT_PERCENT 100u
#define AUDIO_VOLUME_MAX_PERCENT 150u

/** @brief Map playback levels (0 to 10) to gain percentages. */
static const unsigned int player_volume_curve[11] = {
    0u, 10u, 30u, 50u, 70u, 80u, 90u, 100u, 115u, 130u, 150u
};

/** @brief Map capture levels (0 to 10) to gain percentages. */
static const unsigned int capture_volume_curve[11] = {
    0u, 70u, 71u, 72u, 74u, 75u,76u, 77u, 79u, 80u, 81u
};

int im_audio_player_ui_to_volume(int ui_level)
{
    if (ui_level < 0) {
        return 0;
    }
    if (ui_level > 10) {
        ui_level = 10;
    }
    return (int)player_volume_curve[ui_level];
}

int im_audio_player_volume_to_ui(unsigned int volume)
{
    int level;

    for (level = 0; level < 10; ++level) {
        if (volume <= (player_volume_curve[level] + player_volume_curve[level + 1]) / 2u) {
            return level;
        }
    }
    return 10;
}

int im_audio_capture_ui_to_volume(int ui_level)
{
    if (ui_level < 0) {
        ui_level = 0;
    }
    if (ui_level > 10) {
        ui_level = 10;
    }
    return (int)capture_volume_curve[ui_level];
}

int im_audio_capture_volume_to_ui(unsigned int volume)
{
    /* Preserve the existing mapping: 73% is level 3 and 78% is level 8. */
    static const int capture_volume_levels[] = {
        1, 2, 3, 3, 4, 5, 6, 7, 8, 8, 9, 10
    };

    if (volume < IM_AUDIO_CAPTURE_MIN_VOLUME) {
        return 0;
    }
    if (volume > IM_AUDIO_CAPTURE_MAX_VOLUME) {
        return 10;
    }
    return capture_volume_levels[volume - IM_AUDIO_CAPTURE_MIN_VOLUME];
}

int im_set_audio_config(im_audio_cfg_t *cfg)
{
    if (cfg == NULL) {
        IM_LOGE("cfg is NULL\n");
        return -1;
    }

    im_get_audio_param();
    memcpy(&audio_param, cfg, sizeof(im_audio_cfg_t));
    im_audio_apply_volume();

    return 0;
}

static uint32_t audio_volume_percent(const cJSON *audio, const char *key)
{
    const cJSON *item = cJSON_GetObjectItem(audio, key);

    if (!cJSON_IsNumber(item)) {
        return AUDIO_VOLUME_DEFAULT_PERCENT;
    }
    if (item->valueint < 0) {
        return 0u;
    }
    return (uint32_t)item->valueint > AUDIO_VOLUME_MAX_PERCENT ?
           AUDIO_VOLUME_MAX_PERCENT : (uint32_t)item->valueint;
}

int im_audio_get_play_volume(void)
{
    cJSON *root = json_load(AUDIO_VOLUME_JSON_PATH);
    uint32_t output = audio_volume_percent(cJSON_GetObjectItem(root, "audio"), "volume_out");

    json_release(root);
    return (int)output;
}

int im_audio_apply_volume(void)
{
    im_audio_cfg_t config = *im_get_audio_param();
    int player_ret;
    int cap_ret;

    im_audio_get_system_volume(&config);
    player_ret = im_af_player_set_volume(config.play_volume);
    cap_ret = im_af_cap_set_volume(config.cap_volume);
    if (player_ret != IM_AF_OK && player_ret != IM_AF_ERR_BAD_STATE) {
        IM_LOGE("set player volume failed: %d\n", player_ret);
    }
    if (cap_ret != IM_AF_OK && cap_ret != IM_AF_ERR_INVALID_PARAM) {
        IM_LOGE("set cap volume failed: %d\n", cap_ret);
    }
    if (player_ret != IM_AF_OK && player_ret != IM_AF_ERR_BAD_STATE) {
        return player_ret;
    }
    if (cap_ret != IM_AF_OK && cap_ret != IM_AF_ERR_INVALID_PARAM) {
        return cap_ret;
    }
    return 0;
}

im_audio_cfg_t *im_get_audio_config(void)
{
    return &audio_param;
}

static void update_audio_number(cJSON *root, const char *key, double value, bool compare_as_int)
{
    cJSON *item = cJSON_GetObjectItem(root, key);
    double old_value;

    if (item == NULL) {
        cJSON_AddNumberToObject(root, key, value);
        return;
    }
    if (!cJSON_IsNumber(item)) {
        return;
    }

    old_value = item->valuedouble;
    if (compare_as_int) {
        old_value = item->valueint;
    }
    if (old_value != value) {
        cJSON_SetNumberValue(item, value);
    }
}

int im_save_audio_param(im_audio_cfg_t *param)
{
    if (param == NULL) {
        IM_LOGE("param is NULL\n");
        return -1;
    }

    im_get_audio_param();

    /* Load the JSON root object. */
    cJSON *root = json_load(AUDIO_PARAM_JSON_PATH);
    if (!root) {
        IM_LOGE("json load failed\n");
        return -1;
    }

    /* Upgraded devices may still carry legacy copies of the shared gains. */
    cJSON_DeleteItemFromObject(root, "play_volume");
    cJSON_DeleteItemFromObject(root, "cap_volume");
    update_audio_number(root, "kws_threshold", param->kws_threshold, false);
    update_audio_number(root, "kws_response_enabled", param->kws_response_enabled, true);

    /* Save the configuration and release the JSON object. */
    int ret = json_save(AUDIO_PARAM_JSON_PATH, root);
    if (ret != 0) {
        IM_LOGE("json save failed: %d", ret);
    }
    json_release(root);
    if (ret == 0 && param != &audio_param) {
        memcpy(&audio_param, param, sizeof(audio_param));
    }
    return ret;
}

void im_audio_get_system_volume(im_audio_cfg_t *cfg)
{
    cJSON *root = json_load(AUDIO_VOLUME_JSON_PATH);
    const cJSON *audio = cJSON_GetObjectItem(root, "audio");
    uint32_t input = audio_volume_percent(audio, "volume_in");

    cfg->play_volume = audio_volume_percent(audio, "volume_out");
    /* The shared file stores the selected input level, not Audio's codec gain. */
    cfg->cap_volume = im_audio_capture_ui_to_volume(
        (int)(input / IM_AUDIO_SYSTEM_CAPTURE_PERCENT_PER_STEP));
    json_release(root);
}

static bool audio_set_volume_field(cJSON *audio, const char *key, uint32_t percent)
{
    if (percent > AUDIO_VOLUME_MAX_PERCENT) {
        percent = AUDIO_VOLUME_MAX_PERCENT;
    }
    cJSON_DeleteItemFromObject(audio, key);
    return cJSON_AddNumberToObject(audio, key, percent) != NULL;
}

static int audio_save_volume(const im_audio_cfg_t *cfg, bool player_changed, bool capture_changed)
{
    cJSON *root = json_load(AUDIO_VOLUME_JSON_PATH);
    cJSON *audio;
    int ret = IM_ERR_NO_MEMORY;

    if (root == NULL) {
        return ret;
    }
    audio = cJSON_GetObjectItem(root, "audio");
    if (!cJSON_IsObject(audio)) {
        cJSON_DeleteItemFromObject(root, "audio");
        audio = cJSON_AddObjectToObject(root, "audio");
    }
    if (audio != NULL &&
        (!player_changed || audio_set_volume_field(audio, "volume_out", cfg->play_volume)) &&
        (!capture_changed || audio_set_volume_field(audio, "volume_in",
             (uint32_t)im_audio_capture_volume_to_ui(cfg->cap_volume) *
             IM_AUDIO_SYSTEM_CAPTURE_PERCENT_PER_STEP))) {
        ret = json_save(AUDIO_VOLUME_JSON_PATH, root) == 0 ? IM_OK : IM_ERR_IO;
    }
    json_release(root);
    return ret;
}

int im_audio_save_setting(im_audio_cfg_t *cfg, bool player_changed, bool capture_changed)
{
    int ret;

    ret = im_save_audio_param(cfg);
    if (ret != 0 || (!player_changed && !capture_changed)) {
        return ret;
    }
    ret = audio_save_volume(cfg, player_changed, capture_changed);
    if (ret != IM_OK) {
        return ret;
    }
    if (player_changed) {
        ret = im_af_player_set_volume(cfg->play_volume);
        if (ret != IM_AF_OK) {
            return ret;
        }
    }
    if (capture_changed) {
        ret = im_af_cap_set_volume(cfg->cap_volume);
        if (ret != IM_AF_OK) {
            return ret;
        }
    }
    return ret;
}

static int load_audio_param(void)
{
    cJSON *kws_sound_enabled = NULL;

    /* Load the JSON root object. */
    cJSON *root = json_load(AUDIO_PARAM_JSON_PATH);
    if (!root) {
        IM_LOGE("json load failed\n");
        return -1;
    }

    /* Load the KWS detection threshold. */
    if (cJSON_HasObjectItem(root, "kws_threshold")) {
        cJSON *kws_threshold = cJSON_GetObjectItem(root, "kws_threshold");
        if (kws_threshold != NULL && cJSON_IsNumber(kws_threshold)) {
            audio_param.kws_threshold = (float)kws_threshold->valuedouble;
        }
    }

    /* Load the KWS response sound setting. */
    if (cJSON_HasObjectItem(root, "kws_response_enabled")) {
        kws_sound_enabled = cJSON_GetObjectItem(root, "kws_response_enabled");
        if (kws_sound_enabled != NULL && cJSON_IsNumber(kws_sound_enabled)) {
            audio_param.kws_response_enabled = kws_sound_enabled->valueint;
        }
    }

    /* Release the JSON object. */
    json_release(root);

    return 0;
}

im_audio_cfg_t *im_get_audio_param(void)
{
    /* Load the configuration on first use. */
    if (!g_audio_param_loaded) {
        audio_param = audio_factory_param;
        if (load_audio_param() == 0) {
            IM_LOGD("first load audio parameters\n");
            g_audio_param_loaded = 1;
        }
    }

    return &audio_param;
}

void im_audio_get_default_config(im_audio_cfg_t *cfg)
{
    *cfg = audio_factory_param;
}

int im_audio_set_play_volume(int vol)
{
    im_audio_cfg_t config = *im_get_audio_param();

    if (vol < 0) {
        vol = 0;
    }
    if (vol > (int)AUDIO_VOLUME_MAX_PERCENT) {
        vol = (int)AUDIO_VOLUME_MAX_PERCENT;
    }
    config.play_volume = (unsigned int)vol;
    return im_audio_save_setting(&config, true, false);
}

void im_set_kws_response_enabled(int enabled)
{
    audio_param.kws_response_enabled = enabled ? 1 : 0;
    IM_LOGI("KWS response %s\n", audio_param.kws_response_enabled ? "enabled" : "disabled");
}
