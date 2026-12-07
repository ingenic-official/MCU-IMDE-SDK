#include <os.h>
#include "im_af_examples.h"
#include "im_af_player.h"
#include "im_log.h"

#define IM_AF_EXAMPLE_FILE_PATH "/mscblk1p0/mono_s16le_16000.pcm"

int im_af_example_play_file(void)
{
    im_af_player_cfg_t cfg;
    im_af_player_task_cfg_t task_cfg;
    im_af_player_file_cfg_t file_cfg;
    im_af_player_handle_t handle = IM_AF_PLAYER_INVALID_HANDLE;
    int ret;

    ret = im_af_player_cfg_default(&cfg);
    if (ret != IM_AF_OK) {
        IM_LOGE("im_af play file: default config failed ret=%d", ret);
        return ret;
    }
    ret = im_af_player_init(&cfg);
    if (ret != IM_AF_OK) {
        IM_LOGE("im_af play file: player init failed ret=%d", ret);
        return ret;
    }

    ret = im_af_player_task_cfg_set_default(&task_cfg);
    if (ret != IM_AF_OK) {
        goto out;
    }
    task_cfg.name = "im_af_play_file";
    task_cfg.pri = IM_AF_PLAYER_PRI_NORMAL;
    ret = im_af_player_file_cfg_set_default(&file_cfg);
    // file_cfg.file_type = IM_AF_PLAYER_FILE_TYPE_WAV;
    if (ret != IM_AF_OK) {
        goto out;
    }
    IM_LOGI("im_af play file: playing %s", IM_AF_EXAMPLE_FILE_PATH);
    ret = im_af_player_open_file(IM_AF_EXAMPLE_FILE_PATH, &file_cfg, &task_cfg, &handle);
    if (ret != IM_AF_OK) {
        IM_LOGE("im_af play file: open %s failed ret=%d",
                IM_AF_EXAMPLE_FILE_PATH, ret);
        goto out;
    }
    os_msleep(60000);
    IM_LOGI("im_af play file: playback complete");

out:
    im_af_player_close(handle);
    im_af_player_deinit();

    return ret;
}
