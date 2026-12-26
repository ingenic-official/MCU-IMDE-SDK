/* SPDX-License-Identifier: Apache-2.0 */

#include "ape_decoder.h"
#include "audio/audio.h"
#include "board_msc.h"
#include "im_cache.h"
#include "im_log.h"
#include "im_msc_device.h"
#include "os.h"

#include <errno.h>

#define APE_EXAMPLE_PATH "/mscblk1p0/music.ape"
#define APE_EXAMPLE_MOUNT_POLL_COUNT 60U
#define APE_EXAMPLE_MOUNT_POLL_MS 50U
#define APE_EXAMPLE_DEVICE_NAME "pwma-playback"
#define APE_EXAMPLE_PERIOD_FRAMES 320U
#define APE_EXAMPLE_PERIOD_COUNT 8U
#define APE_EXAMPLE_PREFILL_FRAMES (6U * APE_EXAMPLE_PERIOD_FRAMES)
#define APE_EXAMPLE_WAIT_MS 1000U

typedef struct {
    audio_stream_t *stream;
    uint64_t written_frames;
    bool is_started;
} ape_example_playback_t;

static _Alignas(IM_CACHE_MAX_LINE_SIZE_BYTES)
    int16_t s_playback_ring[APE_EXAMPLE_PERIOD_FRAMES * APE_EXAMPLE_PERIOD_COUNT];

static error_code_t ape_example_open_sd_file(FILE **file_out) {
    error_code_t ret = board_msc_register_devices();
    if (ret == IM_OK) {
        ret = im_msc_device_start_all();
    }
    if (ret != IM_OK) {
        IM_LOGE("APE example: MSC1 start failed, ret=%d", (int)ret);
        return ret;
    }

    /* DFS auto-mounts the EVB's first microSD partition at /mscblk1p0. */
    for (unsigned int poll = 0U; poll < APE_EXAMPLE_MOUNT_POLL_COUNT; ++poll) {
        *file_out = fopen(APE_EXAMPLE_PATH, "rb");
        if (*file_out != NULL) {
            return IM_OK;
        }
        if (errno != ENOENT && errno != ENODEV) {
            IM_LOGE("APE example: fopen %s failed, errno=%d", APE_EXAMPLE_PATH, errno);
            return IM_ERR_IO;
        }
        os_msleep(APE_EXAMPLE_MOUNT_POLL_MS);
    }

    IM_LOGE("APE example: %s not found; check the microSD and its FAT partition",
            APE_EXAMPLE_PATH);
    return IM_ERR_NOT_FOUND;
}

static error_code_t ape_example_open_stream(audio_stream_t **stream_out) {
    audio_device_t *device;
    error_code_t ret = audio_device_get(APE_EXAMPLE_DEVICE_NAME, &device);
    if (ret != IM_OK) {
        return ret;
    }

    const audio_stream_open_config_t config = {
        .stream = {
            .format = {
                .sample_rate = IM_AUDIO_SAMPLE_RATE_16000_HZ,
                .sample_width = IM_AUDIO_SAMPLE_WIDTH_16_BITS,
                .channels = 1U,
            },
            .period_frames = APE_EXAMPLE_PERIOD_FRAMES,
            .period_count = APE_EXAMPLE_PERIOD_COUNT,
        },
        .buffer = {
            .data = s_playback_ring,
            .data_bytes = sizeof(s_playback_ring),
        },
    };
    return audio_stream_open(device, &config, stream_out);
}

static error_code_t ape_example_wait_period(audio_stream_t *stream) {
    const uint32_t error_mask = AUDIO_EVENT_XRUN | AUDIO_EVENT_ERROR;
    uint32_t events;
    error_code_t ret = audio_stream_wait(stream, AUDIO_EVENT_PERIOD_DONE | error_mask,
                                         APE_EXAMPLE_WAIT_MS, &events);
    if (ret == IM_OK && (events & error_mask) != 0U) {
        IM_LOGE("APE example: PWMA error or underrun, events=0x%lx", (unsigned long)events);
        return IM_ERR_HARDWARE;
    }
    return ret;
}

static error_code_t ape_example_start_stream(ape_example_playback_t *playback) {
    error_code_t ret = audio_stream_start(playback->stream);
    playback->is_started = ret == IM_OK;
    return ret;
}

static error_code_t ape_example_write_pcm(const int16_t *pcm, uint32_t frame_count,
                                          void *context) {
    ape_example_playback_t *playback = context;
    uint32_t offset = 0U;

    while (offset < frame_count) {
        uint32_t written = 0U;
        error_code_t ret = audio_stream_write(playback->stream, pcm + offset,
                                              frame_count - offset, &written);
        if (ret == IM_ERR_NOT_READY && written == 0U && playback->is_started) {
            ret = ape_example_wait_period(playback->stream);
            if (ret != IM_OK) {
                return ret;
            }
            continue;
        }
        if (ret != IM_OK || written == 0U) {
            return ret != IM_OK ? ret : IM_ERR_IO;
        }
        offset += written;
        playback->written_frames += written;

        if (!playback->is_started && playback->written_frames >= APE_EXAMPLE_PREFILL_FRAMES) {
            ret = ape_example_start_stream(playback);
            if (ret != IM_OK) {
                return ret;
            }
        }
    }
    return IM_OK;
}

static error_code_t ape_example_drain(ape_example_playback_t *playback) {
    /* Round the last real samples up to a DMA period, then queue a silent period
     * so DMA cannot immediately underrun when the last real period completes. */
    static const int16_t silence[2U * APE_EXAMPLE_PERIOD_FRAMES];
    uint32_t partial = (uint32_t)(playback->written_frames % APE_EXAMPLE_PERIOD_FRAMES);
    uint32_t tail_padding = (APE_EXAMPLE_PERIOD_FRAMES - partial) % APE_EXAMPLE_PERIOD_FRAMES;
    uint64_t drain_frame = playback->written_frames + tail_padding;
    error_code_t ret = ape_example_write_pcm(silence, tail_padding + APE_EXAMPLE_PERIOD_FRAMES,
                                            playback);
    if (ret == IM_OK && !playback->is_started) {
        ret = ape_example_start_stream(playback);
    }
    while (ret == IM_OK) {
        audio_timestamp_t position;
        ret = audio_stream_position_get(playback->stream, &position);
        if (ret != IM_OK || position.frame_index >= drain_frame) {
            break;
        }
        ret = ape_example_wait_period(playback->stream);
    }
    return ret;
}

static error_code_t ape_example_close_stream(ape_example_playback_t *playback,
                                             error_code_t ret) {
    if (playback->is_started) {
        error_code_t stop_ret = audio_stream_stop(playback->stream, AUDIO_STOP_MODE_DROP);
        if (ret == IM_OK) {
            ret = stop_ret;
        }
    }
    error_code_t close_ret = audio_stream_close(playback->stream);
    return ret == IM_OK ? close_ret : ret;
}

static error_code_t ape_example_play_file(FILE *file) {
    if (file == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    error_code_t ret = audio_init();
    if (ret != IM_OK) {
        return ret;
    }

    ape_example_playback_t playback = {0};
    ret = ape_example_open_stream(&playback.stream);
    if (ret == IM_OK) {
        ret = ape_example_decode_file(file, ape_example_write_pcm, &playback);
        if (ret == IM_OK) {
            ret = ape_example_drain(&playback);
        }
        ret = ape_example_close_stream(&playback, ret);
    }
    error_code_t deinit_ret = audio_deinit();
    return ret == IM_OK ? deinit_ret : ret;
}

int main(void) {
    FILE *file = NULL;
    error_code_t ret = ape_example_open_sd_file(&file);
    if (ret == IM_OK) {
        IM_LOGI("APE example: playing %s through PWMA", APE_EXAMPLE_PATH);
        ret = ape_example_play_file(file);
        if (fclose(file) != 0 && ret == IM_OK) {
            ret = IM_ERR_IO;
        }
    }
    if (ret == IM_OK) {
        IM_LOGI("APE example: playback complete");
    } else {
        IM_LOGE("APE example: playback failed, ret=%d", (int)ret);
    }
    return (int)ret;
}
