#include <os.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "im_af_examples.h"
#include "im_log.h"
#include "im_af_player.h"

#define IM_AF_EXAMPLE_OPUS_STREAM_PATH "/mscblk1p0/music.opus"
#define IM_AF_EXAMPLE_OPUS_STREAM_READ_BYTES 2048u
#define IM_AF_EXAMPLE_OPUS_STREAM_WAIT_MS 120000u

static int im_af_example_opus_stream_wait_complete(im_af_player_handle_t handle)
{
    uint32_t elapsed = 0u;

    while (elapsed < IM_AF_EXAMPLE_OPUS_STREAM_WAIT_MS) {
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

static int im_af_example_opus_stream_player_init(void)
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

static int im_af_example_opus_stream_write(im_af_player_handle_t handle,
                                           const uint8_t *buffer, uint32_t bytes)
{
    uint32_t written_bytes = 0u;

    while (written_bytes < bytes) {
        int written = im_af_player_write(handle, buffer + written_bytes,
                                         bytes - written_bytes, 1000u);

        if (written > 0) {
            written_bytes += (uint32_t)written;
            continue;
        }
        if (written == IM_AF_ERR_TIMEOUT) {
            im_af_player_task_state_t state;

            if (im_af_player_get_state(handle, &state) != IM_AF_OK ||
                state == IM_AF_PLAYER_ERROR ||
                state == IM_AF_PLAYER_STOPPED ||
                state == IM_AF_PLAYER_COMPLETED) {
                return IM_AF_ERR_IO;
            }
            continue;
        }
        return written < 0 ? written : IM_AF_ERR_IO;
    }
    return IM_AF_OK;
}

/* Use file chunks to simulate an application-fed Ogg Opus byte stream. */
static int im_af_example_opus_stream_feed(im_af_player_handle_t handle,
                                          FILE *file, uint8_t *buffer)
{
    for (;;) {
        size_t read_bytes = fread(buffer, 1u,
                                  IM_AF_EXAMPLE_OPUS_STREAM_READ_BYTES, file);
        int ret;

        if (read_bytes == 0u) {
            if (ferror(file) || !feof(file)) {
                return IM_AF_ERR_IO;
            }
            return IM_AF_OK;
        }
        ret = im_af_example_opus_stream_write(handle, buffer, (uint32_t)read_bytes);
        if (ret != IM_AF_OK) {
            return ret;
        }
    }
}

int im_af_example_play_opus_stream(void)
{
    im_af_player_task_cfg_t task_cfg;
    im_af_player_stream_cfg_t stream_cfg;
    im_af_player_handle_t handle = IM_AF_PLAYER_INVALID_HANDLE;
    uint8_t *buffer = NULL;
    FILE *file = NULL;
    int ret;

    ret = im_af_example_opus_stream_player_init();
    if (ret != IM_AF_OK) {
        return ret;
    }
    file = fopen(IM_AF_EXAMPLE_OPUS_STREAM_PATH, "rb");
    if (file == NULL) {
        ret = IM_AF_ERR_NOT_FOUND;
        goto out;
    }
    buffer = (uint8_t *)malloc(IM_AF_EXAMPLE_OPUS_STREAM_READ_BYTES);
    if (buffer == NULL) {
        ret = IM_AF_ERR_NO_RESOURCE;
        goto out;
    }
    ret = im_af_player_task_cfg_set_default(&task_cfg);
    if (ret != IM_AF_OK) {
        goto out;
    }
    task_cfg.name = "im_af_play_opus_stream";
    ret = im_af_player_stream_cfg_set_default(&stream_cfg);
    if (ret != IM_AF_OK) {
        goto out;
    }
    stream_cfg.stream_type = IM_AF_PLAYER_STREAM_TYPE_OPUS;
    stream_cfg.input_buffer_bytes = 16u * 1024u;
    ret = im_af_player_open_stream(&stream_cfg, &task_cfg, &handle);
    if (ret != IM_AF_OK) {
        goto out;
    }

    IM_LOGI("im_af opus stream: reading %s", IM_AF_EXAMPLE_OPUS_STREAM_PATH);
    ret = im_af_example_opus_stream_feed(handle, file, buffer);
    if (ret != IM_AF_OK) {
        goto out;
    }
    ret = im_af_player_set_eos(handle);
    if (ret != IM_AF_OK) {
        goto out;
    }
    ret = im_af_example_opus_stream_wait_complete(handle);

out:
    if (ret != IM_AF_OK) {
        IM_LOGE("im_af opus stream: failed, ret=%d", ret);
    } else {
        IM_LOGI("im_af opus stream play complete");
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
