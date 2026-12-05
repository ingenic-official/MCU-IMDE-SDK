/*
 * Algorithm module: SDK lifetime, synchronous synthesis, PCM playback and parameters.
 *
 * The app's algorithm thread owns the engine lifetime, synchronous synthesis and parameters.
 * The SDK's consumer thread forwards PCM to the player; process() waits for those callbacks
 * before returning, so the app can close the player after synthesis as before.
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "im_log.h"

#include "tts.h"
#include "im_tts_alg.h"
#include "im_tts_player.h"

#define IM_TTS_ALG_SAMPLE_RATE     16000u
#define IM_TTS_ALG_CHANNELS        1u
#define IM_TTS_ALG_BITS_PER_SAMPLE 16u
#define IM_TTS_ALG_FRAME_SAMPLES   512u
#define IM_TTS_MODEL_PATH          "/fs/tts/models/tts_model.bin"
#define IM_TTS_RESOURCE_PATH       "/fs/tts/models/tts_resource.bin"

static tts_handle_t *g_tts_alg_handle; /* Valid between init and deinit. */
static void *g_tts_alg_workspace;     /* App-owned; freed after the handle is gone. */

static const im_tts_alg_cfg_t g_tts_alg_default_cfg = {
    .speed = IM_TTS_SPEED_DEFAULT,
    .pitch = 1.0f,
    .volume_dbfs = 4.0f,
    .tone_id = 0u,
};

im_tts_alg_cfg_t im_tts_alg_get_default_cfg(void)
{
    return g_tts_alg_default_cfg;
}

/* Destroy whatever the SDK currently owns; safe to call after a partial init. */
static void im_tts_alg_destroy(void)
{
    if (g_tts_alg_handle != NULL) {
        (void)tts_deinit(g_tts_alg_handle);
        tts_handle_destory(g_tts_alg_handle);
        g_tts_alg_handle = NULL;
    }
    free(g_tts_alg_workspace);
    g_tts_alg_workspace = NULL;
}

/*
 * SDK consumer thread: retain the frame until the player's synchronous copy finishes.
 * Stop/error may discard PCM; release the slot in every case so process() can return.
 */
static void im_tts_alg_output_cb(void *user, tts_audio_frame_t *frame)
{
    (void)user;
    if (frame == NULL) {
        return;
    }

    if (frame->data != NULL && frame->size != 0u) {
        (void)im_tts_player_write((const int16_t *)frame->data,
                                  (uint32_t)(frame->size / sizeof(int16_t)));
    }
    frame->is_busy = false;
}

int im_tts_alg_init(void)
{
    tts_config_t config;
    tts_params_t params;
    tts_meminfo_t mem_info;
    size_t mem_size = 0u;
    const char *sdk_version;
    int ret;

    if (g_tts_alg_handle != NULL) {
        return 0;   /* Already initialized. */
    }

    /* Reject a header/library mismatch before creating a handle or loading resources. */
    sdk_version = tts_get_version();
    if (sdk_version == NULL || strcmp(sdk_version, TTS_SDK_VERSION) != 0) {
        IM_LOGE("tts_alg: version mismatch runtime=%s expected=%s",
                sdk_version != NULL ? sdk_version : "NULL",
                TTS_SDK_VERSION);
        return IM_TTS_ERR_ENGINE;
    }

    memset(&config, 0, sizeof(config));
    config.model_path = IM_TTS_MODEL_PATH;
    config.res_path = IM_TTS_RESOURCE_PATH;
    config.audio_format.sample_rate_hz = IM_TTS_ALG_SAMPLE_RATE;
    config.audio_format.bit_depth = IM_TTS_ALG_BITS_PER_SAMPLE;
    config.audio_format.channels = IM_TTS_ALG_CHANNELS;
    config.audio_format.frame_samples = IM_TTS_ALG_FRAME_SAMPLES;
    config.audio_format_out = im_tts_alg_output_cb;
    config.audio_format_out_user_data = NULL;
    config.cache_frame_count = 1u;

    g_tts_alg_handle = tts_handle_create(&config);
    if (g_tts_alg_handle == NULL) {
        IM_LOGE("tts_alg: handle create failed");
        goto fail;
    }
    if (tts_get_memory_size(g_tts_alg_handle, &mem_size) != 0 || mem_size == 0u) {
        IM_LOGE("tts_alg: query memory failed size=%u", (unsigned)mem_size);
        goto fail;
    }
    g_tts_alg_workspace = malloc(mem_size);
    if (g_tts_alg_workspace == NULL) {
        IM_LOGE("tts_alg: workspace alloc failed size=%u", (unsigned)mem_size);
        goto fail;
    }
    mem_info.addr = g_tts_alg_workspace;
    mem_info.size = mem_size;
    memset(&params, 0, sizeof(params));
    params.speed = g_tts_alg_default_cfg.speed;
    params.pitch = g_tts_alg_default_cfg.pitch;
    params.volume_dbfs = g_tts_alg_default_cfg.volume_dbfs;
    params.voice_id = g_tts_alg_default_cfg.tone_id;
    ret = tts_init(g_tts_alg_handle, &mem_info, &params);
    if (ret != 0) {
        IM_LOGE("tts_alg: init failed ret=%d", ret);
        goto fail;
    }
    IM_LOGI("tts_alg: init done sdk=%s workspace=%u", sdk_version, (unsigned)mem_size);
    return 0;

fail:
    im_tts_alg_destroy();
    return IM_TTS_ERR_ENGINE;
}

int im_tts_alg_process(const char *text, size_t text_bytes)
{
    int ret;

    if (g_tts_alg_handle == NULL) {
        return IM_TTS_ERR_NOT_READY;
    }
    ret = tts_process(g_tts_alg_handle, text, text_bytes);

    if (ret != 0) {
        IM_LOGE("tts_alg: process failed ret=%d", ret);
        return IM_TTS_ERR_ENGINE;
    }
    return g_im_tts_player.error ? IM_TTS_ERR_PLAYER : IM_TTS_ERR_NONE;
}

int im_tts_alg_set_param(const im_tts_alg_cfg_t *params)
{
    tts_params_t sdk_params;
    int ret;

    if (params == NULL || g_tts_alg_handle == NULL) {
        return IM_TTS_ERR_NOT_READY;
    }
    if (params->tone_id >= IM_TTS_ALG_VOICE_COUNT) {
        IM_LOGE("tts_alg: invalid voice id=%u", (unsigned)params->tone_id);
        return IM_TTS_ERR_INVALID_PARAM;
    }
    sdk_params.speed = params->speed;
    sdk_params.pitch = params->pitch;
    sdk_params.volume_dbfs = params->volume_dbfs;
    sdk_params.voice_id = params->tone_id;
    ret = tts_set_param(g_tts_alg_handle, &sdk_params);
    if (ret != 0) {
        IM_LOGE("tts_alg: set_param failed ret=%d", ret);
        return IM_TTS_ERR_ENGINE;
    }
    return 0;
}

int im_tts_alg_deinit(void)
{
    im_tts_alg_destroy();
    IM_LOGI("tts_alg: deinit done");
    return 0;
}
