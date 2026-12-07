#include <os.h>
#include <stdio.h>
#include "im_af_examples.h"
#include "im_log.h"
#include "im_af_player.h"

#define IM_AF_EXAMPLE_MP3_FILE_PATH "/mscblk1p0/music.mp3"
#define IM_AF_EXAMPLE_MP3_FILE_WAIT_MS 120000u

static const char *im_af_example_mp3_file_event_name(
    im_af_player_event_t event)
{
    switch (event) {
    case IM_AF_PLAYER_EVENT_COMPLETE: return "complete";
    case IM_AF_PLAYER_EVENT_INTERRUPTED: return "interrupted";
    case IM_AF_PLAYER_EVENT_RESUMED: return "resumed";
    case IM_AF_PLAYER_EVENT_PAUSED: return "paused";
    case IM_AF_PLAYER_EVENT_STOPPED: return "stopped";
    case IM_AF_PLAYER_EVENT_ERROR: return "error";
    default: return "unknown";
    }
}

static void im_af_example_mp3_file_event(im_af_player_handle_t handle,
                                         im_af_player_event_t event,
                                         void *user_data)
{
    (void)user_data;
    IM_LOGI("im_af mp3 file: handle=%lu event=%s",
            (unsigned long)handle, im_af_example_mp3_file_event_name(event));
}

int im_af_example_play_mp3_file(void)
{
    im_af_player_cfg_t cfg;
    im_af_player_task_cfg_t task_cfg;
    im_af_player_file_cfg_t file_cfg;
    im_af_player_handle_t handle = IM_AF_PLAYER_INVALID_HANDLE;
    uint32_t elapsed = 0u;
    int ret;

    ret = im_af_player_cfg_default(&cfg);
    if (ret != IM_AF_OK) {
        return ret;
    }
    /* MP3 file input is decoded inside the player, and the file may not match
     * the output format, so both layers are required. */
    cfg.enable_decoder = true;
    cfg.enable_fmt_conv = true;
    ret = im_af_player_init(&cfg);
    if (ret != IM_AF_OK) {
        return ret;
    }

    ret = im_af_player_task_cfg_set_default(&task_cfg);
    if (ret != IM_AF_OK) {
        goto out;
    }
    task_cfg.name = "im_af_play_mp3_file";
    task_cfg.pri = IM_AF_PLAYER_PRI_LOW;
    task_cfg.event_cb = im_af_example_mp3_file_event;
    ret = im_af_player_file_cfg_set_default(&file_cfg);
    if (ret != IM_AF_OK) {
        goto out;
    }
    file_cfg.file_type = IM_AF_PLAYER_FILE_TYPE_MP3;
    ret = im_af_player_open_file(IM_AF_EXAMPLE_MP3_FILE_PATH, &file_cfg, &task_cfg,
                                 &handle);
    if (ret != IM_AF_OK) {
        goto out;
    }
    IM_LOGI("im_af mp3 file: playing %s", IM_AF_EXAMPLE_MP3_FILE_PATH);
    while (elapsed < IM_AF_EXAMPLE_MP3_FILE_WAIT_MS) {
        im_af_player_task_state_t state;

        ret = im_af_player_get_state(handle, &state);
        if (ret == IM_AF_ERR_NOT_FOUND) {
            IM_LOGI("im_af mp3 file: playback complete");
            ret = IM_AF_OK;
            goto out;
        }
        if (ret != IM_AF_OK) {
            goto out;
        }
        if (state == IM_AF_PLAYER_COMPLETED) {
            IM_LOGI("im_af mp3 file: playback complete");
            ret = IM_AF_OK;
            goto out;
        }
        if (state == IM_AF_PLAYER_ERROR || state == IM_AF_PLAYER_STOPPED) {
            ret = IM_AF_ERR_IO;
            goto out;
        }
        os_msleep(10u);
        elapsed += 10u;
    }
    ret = IM_AF_ERR_TIMEOUT;

out:
    if (ret != IM_AF_OK) {
        IM_LOGE("im_af mp3 file: failed, ret=%d", ret);
    }
    if (handle != IM_AF_PLAYER_INVALID_HANDLE) {
        im_af_player_close(handle);
    }
    im_af_player_deinit();
    return ret;
}
