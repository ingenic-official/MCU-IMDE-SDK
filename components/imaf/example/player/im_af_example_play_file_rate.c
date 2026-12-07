#include <os.h>
#include <stdio.h>
#include "im_af_examples.h"
#include "im_log.h"
#include "im_af_player.h"

/* Select exactly one sample rate before building this example. */
// #define IM_AF_EXAMPLE_PLAY_FILE_8K
// #define IM_AF_EXAMPLE_PLAY_FILE_16K
#define IM_AF_EXAMPLE_PLAY_FILE_48K

#if (defined(IM_AF_EXAMPLE_PLAY_FILE_8K) + \
     defined(IM_AF_EXAMPLE_PLAY_FILE_16K) + \
     defined(IM_AF_EXAMPLE_PLAY_FILE_48K)) != 1
#error "Select exactly one PCM sample-rate example"
#endif

#if defined(IM_AF_EXAMPLE_PLAY_FILE_8K)
#define IM_AF_EXAMPLE_FILE_PATH "/mscblk1p0/mono_s16le_8000.pcm"
#define IM_AF_EXAMPLE_SAMPLE_RATE_HZ 8000u
#elif defined(IM_AF_EXAMPLE_PLAY_FILE_16K)
#define IM_AF_EXAMPLE_FILE_PATH "/mscblk1p0/mono_s16le_16000.pcm"
#define IM_AF_EXAMPLE_SAMPLE_RATE_HZ 16000u
#else
#define IM_AF_EXAMPLE_FILE_PATH "/mscblk1p0/mono_s16le_48000.pcm"
#define IM_AF_EXAMPLE_SAMPLE_RATE_HZ 48000u
#endif

#define IM_AF_EXAMPLE_FILE_WAIT_MS 120000u

static int im_af_example_file_rate_wait_player(im_af_player_handle_t handle,
                                               uint32_t timeout_ms)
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

int im_af_example_play_file_rate(void)
{
    im_af_player_cfg_t cfg;
    im_af_player_task_cfg_t task_cfg;
    im_af_player_file_cfg_t file_cfg;
    im_af_player_handle_t handle = IM_AF_PLAYER_INVALID_HANDLE;
    int ret;

    ret = im_af_player_cfg_default(&cfg);
    if (ret != IM_AF_OK) {
        return ret;
    }
    /* Raw PCM has no header, so the output rate must match the selected file. */
    cfg.output_format.sample_rate_hz = IM_AF_EXAMPLE_SAMPLE_RATE_HZ;
    ret = im_af_player_init(&cfg);
    if (ret != IM_AF_OK) {
        return ret;
    }

    ret = im_af_player_task_cfg_set_default(&task_cfg);
    if (ret != IM_AF_OK) {
        goto out;
    }
    task_cfg.name = "im_af_play_file_rate";
    task_cfg.pri = IM_AF_PLAYER_PRI_LOW;
    ret = im_af_player_file_cfg_set_default(&file_cfg);
    if (ret != IM_AF_OK) {
        goto out;
    }
    file_cfg.pcm_format.sample_rate_hz = IM_AF_EXAMPLE_SAMPLE_RATE_HZ;
    IM_LOGI("im_af play file: opening %s (%u Hz)",
            IM_AF_EXAMPLE_FILE_PATH, IM_AF_EXAMPLE_SAMPLE_RATE_HZ);
    ret = im_af_player_open_file(IM_AF_EXAMPLE_FILE_PATH, &file_cfg, &task_cfg, &handle);
    if (ret != IM_AF_OK) {
        goto out;
    }
    IM_LOGI("im_af play file: playing %s (%u Hz)",
            IM_AF_EXAMPLE_FILE_PATH, IM_AF_EXAMPLE_SAMPLE_RATE_HZ);
    ret = im_af_example_file_rate_wait_player(handle, IM_AF_EXAMPLE_FILE_WAIT_MS);
    if (ret != IM_AF_OK) {
        goto out;
    }
    IM_LOGI("im_af play file: playback complete");

out:
    if (ret != IM_AF_OK) {
        IM_LOGE("im_af play file: failed, ret=%d", ret);
    }
    im_af_player_close(handle);
    im_af_player_deinit();
    return ret;
}
