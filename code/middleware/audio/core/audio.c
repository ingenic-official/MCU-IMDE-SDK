/**
 * @file audio.c
 * @brief Audio core initialization state.
 */

#include "audio/audio.h"

#include <string.h>

#include "audio_internal.h"
#include "im_check.h"
#include "sdk_config.h"

#if defined(CONFIG_MIDDLEWARE_AUDIO_BOARD)
#include "board_audio.h"
#endif

static bool s_audio_initialized;

error_code_t audio_init(void)
{
#if defined(CONFIG_MIDDLEWARE_AUDIO_BOARD)
    error_code_t ret;
#endif

    if (s_audio_initialized) {
        return IM_OK;
    }

    audio_stream_pool_reset();
    s_audio_initialized = true;

#if defined(CONFIG_MIDDLEWARE_AUDIO_BOARD)
    ret = board_audio_register();
    if (ret != IM_OK) {
        s_audio_initialized = false;
        audio_stream_pool_reset();
        return ret;
    }
#endif
    return IM_OK;
}

error_code_t audio_deinit(void)
{
    error_code_t ret;

    if (!s_audio_initialized) {
        return IM_OK;
    }
    if (audio_stream_open_count_get() != 0U) {
        return IM_ERR_BUSY;
    }

#if defined(CONFIG_MIDDLEWARE_AUDIO_BOARD)
    ret = audio_devices_deinit();
    if (ret != IM_OK) {
        return ret;
    }
#endif
    audio_stream_pool_reset();
    s_audio_initialized = false;
    return IM_OK;
}

bool audio_is_initialized(void)
{
    return s_audio_initialized;
}

error_code_t audio_device_get(const char *name,
                              audio_device_t **device_out)
{
    IM_PARAM_CHECK(name != NULL);
    IM_PARAM_CHECK(device_out != NULL);
    *device_out = NULL;

#if defined(CONFIG_MIDDLEWARE_AUDIO_BOARD)
    if (!s_audio_initialized) {
        return IM_ERR_NOT_READY;
    }
    {
        const board_audio_config_t *config = board_audio_config_get();
        audio_device_t *match = NULL;
        uint32_t index;

        if ((config == NULL) || (config->devices == NULL) ||
            (config->device_count == 0U)) {
            return IM_ERR_NOT_READY;
        }
        for (index = 0U; index < config->device_count; index++) {
            audio_device_t *device = &config->devices[index];

            if ((device->name == NULL) || (device->name[0] == '\0')) {
                return IM_ERR_INVALID_PARAM;
            }
            if (strcmp(device->name, name) == 0) {
                if (match != NULL) {
                    return IM_ERR_ALREADY_EXISTS;
                }
                match = device;
            }
        }
        if (match == NULL) {
            return IM_ERR_NOT_FOUND;
        }
        *device_out = match;
        return IM_OK;
    }
#else
    (void)name;
    return IM_ERR_UNSUPPORTED;
#endif
}
