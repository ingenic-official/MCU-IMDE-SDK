#include <os.h>
#include <stdint.h>
#include "im_af_examples.h"
#include "im_af_player.h"
#include "im_log.h"

#define IM_AF_EXAMPLE_STREAM_FRAMES 320u
#define IM_AF_EXAMPLE_STREAM_CHUNKS 100u
#define IM_AF_EXAMPLE_STREAM_WAIT_MS 10000u

static int im_af_example_wait_player(im_af_player_handle_t handle, uint32_t timeout_ms)
{
    uint32_t elapsed = 0u;

    while (elapsed < timeout_ms) {
        im_af_player_task_state_t state;
        int ret = im_af_player_get_state(handle, &state);
        if (ret == IM_AF_ERR_NOT_FOUND) {
            return IM_AF_OK;
        }
        if (ret != IM_AF_OK) {
            return ret;
        }
        if (state == IM_AF_PLAYER_COMPLETED) {
            return IM_AF_OK;
        }
        if (state == IM_AF_PLAYER_ERROR || state == IM_AF_PLAYER_STOPPED) {
            return IM_AF_ERR_IO;
        }
        os_msleep(10u);
        elapsed += 10u;
    }
    return IM_AF_ERR_TIMEOUT;
}

static void im_af_example_fill_tone(int16_t *buffer, uint32_t frames, uint32_t *phase)
{
    uint32_t i;

    for (i = 0u; i < frames; ++i) {
        buffer[i] = ((*phase & 0x100u) != 0u) ? 12000 : -12000;
        *phase += 14u;
    }
}

int im_af_example_play_stream(void)
{
    const im_af_pcm_format_t format = {
        .sample_rate_hz = 16000u,
        .channels = 1u,
        .bits_per_sample = 16u,
        .sample_format = IM_AF_SAMPLE_S16LE,
    };
    im_af_player_cfg_t cfg;
    im_af_player_task_cfg_t task_cfg;
    im_af_player_stream_cfg_t stream_cfg;
    im_af_player_handle_t handle = IM_AF_PLAYER_INVALID_HANDLE;
    int16_t buffer[IM_AF_EXAMPLE_STREAM_FRAMES];
    uint32_t phase = 0u;
    uint32_t i;
    int ret;

    ret = im_af_player_cfg_default(&cfg);
    if (ret != IM_AF_OK) {
        IM_LOGE("im_af play stream: default config failed ret=%d", ret);
        return ret;
    }
    ret = im_af_player_init(&cfg);
    if (ret != IM_AF_OK) {
        IM_LOGE("im_af play stream: player init failed ret=%d", ret);
        return ret;
    }

    ret = im_af_player_task_cfg_set_default(&task_cfg);
    if (ret != IM_AF_OK) {
        IM_LOGE("im_af play stream: task config failed ret=%d", ret);
        im_af_player_deinit();
        return ret;
    }
    task_cfg.name = "im_af_play_stream";
    task_cfg.pri = IM_AF_PLAYER_PRI_LOW;
    ret = im_af_player_stream_cfg_set_default(&stream_cfg);
    if (ret != IM_AF_OK) {
        IM_LOGE("im_af play stream: stream config failed ret=%d", ret);
        im_af_player_deinit();
        return ret;
    }
    stream_cfg.pcm_input_format = format;
    ret = im_af_player_open_stream(&stream_cfg, &task_cfg, &handle);
    if (ret != IM_AF_OK) {
        IM_LOGE("im_af play stream: open failed ret=%d", ret);
        im_af_player_deinit();
        return ret;
    }
    for (i = 0u; i < IM_AF_EXAMPLE_STREAM_CHUNKS; ++i) {
        im_af_example_fill_tone(buffer, IM_AF_EXAMPLE_STREAM_FRAMES, &phase);
        ret = im_af_player_write(handle, buffer, sizeof(buffer), 1000u);
        if (ret < 0) {
            IM_LOGE("im_af play stream: write chunk %lu failed ret=%d",
                    (unsigned long)i, ret);
            break;
        }
    }
    if (ret >= 0) {
        ret = im_af_player_set_eos(handle);
        if (ret != IM_AF_OK) {
            IM_LOGE("im_af play stream: set EOS failed ret=%d", ret);
        }
    }
    if (ret != IM_AF_OK) {
        im_af_player_close(handle);
        im_af_player_deinit();
        return ret;
    }
    ret = im_af_example_wait_player(handle, IM_AF_EXAMPLE_STREAM_WAIT_MS);
    if (ret == IM_AF_OK) {
        IM_LOGI("im_af play stream: playback complete");
    } else {
        IM_LOGE("im_af play stream: playback failed ret=%d", ret);
    }
    im_af_player_close(handle);
    im_af_player_deinit();
    return ret;
}
