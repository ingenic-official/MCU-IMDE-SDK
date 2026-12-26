#include <os.h>

#include "im_af_examples.h"
#include "im_af_player.h"
#include "im_log.h"

#define IM_AF_EXAMPLE_APE_FILE_PATH "/mscblk1p0/music.ape"
#define IM_AF_EXAMPLE_APE_FILE_WAIT_MS 1800000u

static int im_af_example_ape_file_wait_complete(im_af_player_handle_t handle)
{
    uint32_t elapsed_ms = 0u;

    while (elapsed_ms < IM_AF_EXAMPLE_APE_FILE_WAIT_MS) {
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
        elapsed_ms += 10u;
    }
    return IM_AF_ERR_TIMEOUT;
}

int im_af_example_play_ape_file(void)
{
    im_af_player_cfg_t player_cfg;
    im_af_player_task_cfg_t task_cfg;
    im_af_player_file_cfg_t file_cfg;
    im_af_player_handle_t handle = IM_AF_PLAYER_INVALID_HANDLE;
    int ret;

    ret = im_af_player_cfg_default(&player_cfg);
    if (ret != IM_AF_OK) {
        return ret;
    }
    player_cfg.output_format.sample_rate_hz = 16000u;
    player_cfg.output_format.channels = 1u;
    player_cfg.output_format.bits_per_sample = 16u;
    player_cfg.output_format.sample_format = IM_AF_SAMPLE_S16LE;
    player_cfg.enable_decoder = true;
    player_cfg.enable_fmt_conv = true;
    ret = im_af_player_init(&player_cfg);
    if (ret != IM_AF_OK) {
        return ret;
    }

    ret = im_af_player_task_cfg_set_default(&task_cfg);
    if (ret != IM_AF_OK) {
        goto out;
    }
    task_cfg.name = "im_af_play_ape_file";
    ret = im_af_player_file_cfg_set_default(&file_cfg);
    if (ret != IM_AF_OK) {
        goto out;
    }
    file_cfg.file_type = IM_AF_PLAYER_FILE_TYPE_APE;
    ret = im_af_player_open_file(IM_AF_EXAMPLE_APE_FILE_PATH, &file_cfg,
                                 &task_cfg, &handle);
    if (ret != IM_AF_OK) {
        goto out;
    }

    IM_LOGI("im_af ape file: playing %s with PCM conversion to 16 kHz mono S16LE",
            IM_AF_EXAMPLE_APE_FILE_PATH);
    ret = im_af_example_ape_file_wait_complete(handle);

out:
    if (ret != IM_AF_OK) {
        IM_LOGE("im_af ape file: failed, ret=%d", ret);
    } else {
        IM_LOGI("im_af ape file complete");
    }
    if (handle != IM_AF_PLAYER_INVALID_HANDLE) {
        im_af_player_close(handle);
    }
    im_af_player_deinit();
    return ret;
}
