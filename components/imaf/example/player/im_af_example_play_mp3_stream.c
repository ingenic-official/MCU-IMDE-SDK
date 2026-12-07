#include <os.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "im_af_examples.h"
#include "im_log.h"
#include "im_af_player.h"

#define IM_AF_EXAMPLE_MP3_PATH "/mscblk1p0/music.mp3"
#define IM_AF_EXAMPLE_MP3_READ_BYTES 2048u
#define IM_AF_EXAMPLE_MP3_WAIT_MS 120000u

static int im_af_example_mp3_wait_complete(im_af_player_handle_t handle, uint32_t timeout_ms)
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

int im_af_example_play_mp3_stream(void)
{
    im_af_player_cfg_t player_cfg;
    im_af_player_task_cfg_t task_cfg;
    im_af_player_stream_cfg_t stream_cfg;
    im_af_player_handle_t handle = IM_AF_PLAYER_INVALID_HANDLE;
    FILE *file = NULL;
    uint8_t *buffer = NULL;
    int ret;

    ret = im_af_player_cfg_default(&player_cfg);
    if (ret != IM_AF_OK) {
        return ret;
    }
    /* Encoded stream input is decoded inside the player. */
    player_cfg.enable_decoder = true;
    player_cfg.enable_fmt_conv = true;
    ret = im_af_player_init(&player_cfg);
    if (ret != IM_AF_OK) {
        return ret;
    }

    file = fopen(IM_AF_EXAMPLE_MP3_PATH, "rb");
    if (file == NULL) {
        ret = IM_AF_ERR_NOT_FOUND;
        goto out;
    }
    buffer = (uint8_t *)malloc(IM_AF_EXAMPLE_MP3_READ_BYTES);
    if (buffer == NULL) {
        ret = IM_AF_ERR_NO_RESOURCE;
        goto out;
    }

    ret = im_af_player_task_cfg_set_default(&task_cfg);
    if (ret != IM_AF_OK) {
        goto out;
    }
    task_cfg.name = "im_af_play_mp3_stream";
    task_cfg.pri = IM_AF_PLAYER_PRI_LOW;
    ret = im_af_player_stream_cfg_set_default(&stream_cfg);
    if (ret != IM_AF_OK) {
        goto out;
    }
    stream_cfg.stream_type = IM_AF_PLAYER_STREAM_TYPE_MP3;
    stream_cfg.input_buffer_bytes = 16u * 1024u;
    ret = im_af_player_open_stream(&stream_cfg, &task_cfg, &handle);
    if (ret != IM_AF_OK) {
        goto out;
    }
    IM_LOGI("im_af mp3 stream: reading %s", IM_AF_EXAMPLE_MP3_PATH);
    while (1) {
        size_t read_bytes = fread(buffer, 1u, IM_AF_EXAMPLE_MP3_READ_BYTES,
                                  file);
        size_t written_bytes = 0u;

        if (read_bytes == 0u) {
            if (!feof(file)) {
                ret = IM_AF_ERR_IO;
                goto out;
            }
            break;
        }
        while (written_bytes < read_bytes) {
            ret = im_af_player_write(handle, buffer + written_bytes,
                                    (uint32_t)(read_bytes - written_bytes),
                                    1000u);
            if (ret > 0) {
                written_bytes += (size_t)ret;
                continue;
            }
            if (ret == IM_AF_ERR_TIMEOUT) {
                im_af_player_task_state_t state;

                if (im_af_player_get_state(handle, &state) != IM_AF_OK ||
                    state == IM_AF_PLAYER_ERROR ||
                    state == IM_AF_PLAYER_STOPPED ||
                    state == IM_AF_PLAYER_COMPLETED) {
                    ret = IM_AF_ERR_IO;
                    goto out;
                }
                continue;
            }
            ret = ret < 0 ? ret : IM_AF_ERR_IO;
            goto out;
        }
    }

    ret = im_af_player_set_eos(handle);
    if (ret != IM_AF_OK) {
        goto out;
    }
    IM_LOGI("im_af mp3 stream: input complete, draining decoded PCM");
    ret = im_af_example_mp3_wait_complete(handle,
                                          IM_AF_EXAMPLE_MP3_WAIT_MS);
    if (ret != IM_AF_OK) {
        goto out;
    }
    IM_LOGI("im_af mp3 stream: playback complete");

out:
    if (ret != IM_AF_OK) {
        IM_LOGE("im_af mp3 stream: failed, ret=%d", ret);
    }
    if (file != NULL) {
        fclose(file);
    }
    free(buffer);
    if (handle != IM_AF_PLAYER_INVALID_HANDLE) {
        im_af_player_close(handle);
    }
    im_af_player_deinit();
    return ret;
}
