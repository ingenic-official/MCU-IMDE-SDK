#include <os.h>
#include <stdint.h>
#include <stdio.h>
#include "im_af_examples.h"
#include "im_log.h"
#include "im_af_player.h"

#define IM_AF_EXAMPLE_OPUS_FILE_PATH "/mscblk1p0/music.opus"
#define IM_AF_EXAMPLE_OPUS_FILE_WAIT_MS 120000u

static int im_af_example_opus_file_wait_complete(im_af_player_handle_t handle)
{
    uint32_t elapsed = 0u;

    while (elapsed < IM_AF_EXAMPLE_OPUS_FILE_WAIT_MS) {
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

static int im_af_example_opus_file_player_init(void)
{
    im_af_player_cfg_t player_cfg;
    int ret;

    ret = im_af_player_cfg_default(&player_cfg);
    if (ret != IM_AF_OK) {
        return ret;
    }
    player_cfg.enable_decoder = true;
    player_cfg.enable_fmt_conv = true;
    return im_af_player_init(&player_cfg);
}

int im_af_example_play_opus_file(void)
{
    im_af_player_task_cfg_t task_cfg;
    im_af_player_file_cfg_t file_cfg;
    im_af_player_handle_t handle = IM_AF_PLAYER_INVALID_HANDLE;
    int ret;

    ret = im_af_example_opus_file_player_init();
    if (ret != IM_AF_OK) {
        return ret;
    }
    ret = im_af_player_task_cfg_set_default(&task_cfg);
    if (ret != IM_AF_OK) {
        goto out;
    }
    task_cfg.name = "im_af_play_opus_file";
    ret = im_af_player_file_cfg_set_default(&file_cfg);
    if (ret != IM_AF_OK) {
        goto out;
    }
    file_cfg.file_type = IM_AF_PLAYER_FILE_TYPE_OPUS;
    ret = im_af_player_open_file(IM_AF_EXAMPLE_OPUS_FILE_PATH, &file_cfg,
                                  &task_cfg, &handle);
    if (ret != IM_AF_OK) {
        goto out;
    }
    IM_LOGI("im_af opus file: playing %s", IM_AF_EXAMPLE_OPUS_FILE_PATH);
    ret = im_af_example_opus_file_wait_complete(handle);

out:
    if (ret != IM_AF_OK) {
        IM_LOGE("im_af opus file: failed, ret=%d", ret);
    } else {
        IM_LOGI("im_af opus file complete");
    }
    if (handle != IM_AF_PLAYER_INVALID_HANDLE) {
        im_af_player_close(handle);
    }
    im_af_player_deinit();
    return ret;
}
