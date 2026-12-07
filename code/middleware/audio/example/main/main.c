/**
 * @file main.c
 * @brief Basic Audio Core record/replay example using AIC, ES8311, and PWMA.
 *
 * Positioning: this is an example, not a full application and not a test.
 * It only demonstrates the minimal Audio Core public API flow and contains no
 * timestamp checks, gain ramps, peak/rail statistics, or other diagnostics.
 *
 * Flow:
 *   audio_init
 *     example-owned board_audio_register()
 *     capture AIC+ES8311: open -> start -> read 20 s -> stop -> close
 *     wait 2 s
 *     playback AIC+ES8311: open -> write -> drain -> stop -> close
 *     wait 2 s
 *     playback PWMA: open -> write -> drain -> stop -> close
 *   audio_deinit
 *
 * The example owns its board resources in main/board_audio.c. Audio Core
 * invokes that local board_audio_register() hook; no selected-BSP board_audio
 * implementation is linked.
 */

#include "im_cache.h"
#include "im_error.h"
#include "im_log.h"
#include "im_time.h"
#include "board_audio.h"
#include "audio/audio.h"

#include <stdint.h>

#define AUDIO_EXAMPLE_SAMPLE_RATE_HZ 16000U   /* sample rate 16 kHz */
#define AUDIO_EXAMPLE_PERIOD_FRAMES  160U     /* 160 frames per period = 10 ms */
#define AUDIO_EXAMPLE_PERIOD_COUNT   4U       /* 4 periods per ring = 40 ms */
#define AUDIO_EXAMPLE_CAPTURE_MS     20000U   /* capture duration 20 s */
#define AUDIO_EXAMPLE_STAGE_GAP_MS   2000U    /* pause between record/play stages */

/* 20-second mono PCM; one 4-period DMA ring per direction */
static int16_t s_recording[AUDIO_EXAMPLE_SAMPLE_RATE_HZ * AUDIO_EXAMPLE_CAPTURE_MS / 1000U];
static int16_t s_capture_ring[AUDIO_EXAMPLE_PERIOD_FRAMES * AUDIO_EXAMPLE_PERIOD_COUNT] __attribute__((aligned(IM_CACHE_MAX_LINE_SIZE_BYTES)));
static int16_t s_playback_ring[AUDIO_EXAMPLE_PERIOD_FRAMES * AUDIO_EXAMPLE_PERIOD_COUNT] __attribute__((aligned(IM_CACHE_MAX_LINE_SIZE_BYTES)));

/* Build the open config: 16 kHz/16 bit/mono, 10 ms period, 4-period ring */
static audio_stream_open_config_t audio_example_open_config(void *ring,
                                                           uint32_t ring_bytes)
{
    audio_stream_open_config_t config = {
        .stream = {
            .format = {
                .sample_rate = IM_AUDIO_SAMPLE_RATE_16000_HZ,
                .sample_width = IM_AUDIO_SAMPLE_WIDTH_16_BITS,
                .channels = 1U,
            },
            .period_frames = AUDIO_EXAMPLE_PERIOD_FRAMES,
            .period_count = AUDIO_EXAMPLE_PERIOD_COUNT,
        },
        .buffer = {
            .data = ring,
            .data_bytes = ring_bytes,
        },
    };

    return config;
}

/* Wait for one completed period; report XRUN/ERROR as failure (no recovery) */
static error_code_t audio_example_wait_period(audio_stream_t *stream)
{
    uint32_t events = 0U;
    error_code_t ret;

    ret = audio_stream_wait(stream,
                           (uint32_t)AUDIO_EVENT_PERIOD_DONE |
                           (uint32_t)AUDIO_EVENT_XRUN |
                           (uint32_t)AUDIO_EVENT_ERROR,
                           1000U,
                           &events);
    if (ret != IM_OK) {
        return ret;
    }
    if ((events & ((uint32_t)AUDIO_EVENT_XRUN |
                   (uint32_t)AUDIO_EVENT_ERROR)) != 0U) {
        return IM_ERR_HARDWARE;
    }
    return IM_OK;
}

/* Capture: loop wait/read after start until the full 20 s is recorded */
static error_code_t audio_example_record(audio_stream_t *capture)
{
    uint32_t recording_frames = (uint32_t)(sizeof(s_recording) / sizeof(s_recording[0]));
    uint32_t captured = 0U;
    error_code_t ret;

    ret = audio_stream_start(capture);
    if (ret != IM_OK) {
        return ret;
    }

    while (captured < recording_frames) {
        uint32_t frames_read = 0U;

        ret = audio_example_wait_period(capture);
        if (ret != IM_OK) {
            break;
        }
        ret = audio_stream_read(capture,
                               &s_recording[captured],
                               recording_frames - captured,
                               &frames_read,
                               NULL);
        if (ret == IM_ERR_NOT_READY) {
            continue;   /* data not ready yet, try again next period */
        }
        if ((ret != IM_OK) || (frames_read == 0U)) {
            if (ret == IM_OK) {
                ret = IM_ERR_IO;
            }
            break;
        }
        captured += frames_read;
    }

    if (ret == IM_OK) {
        ret = audio_stream_stop(capture, AUDIO_STOP_MODE_DROP);
    }
    return ret;
}

/* Playback: prefill 2 periods, start, keep writing; drain before stop */
static error_code_t audio_example_playback(audio_stream_t *playback)
{
    uint32_t recording_frames = (uint32_t)(sizeof(s_recording) / sizeof(s_recording[0]));
    uint32_t written = 0U;
    error_code_t ret;

    /* Prefill 2 periods so the ring cannot underrun right after start */
    while (written < AUDIO_EXAMPLE_PERIOD_FRAMES * 2U) {
        uint32_t frames_written = 0U;

        ret = audio_stream_write(playback,
                                &s_recording[written],
                                AUDIO_EXAMPLE_PERIOD_FRAMES * 2U - written,
                                &frames_written);
        if ((ret != IM_OK) || (frames_written == 0U)) {
            return (ret != IM_OK) ? ret : IM_ERR_IO;
        }
        written += frames_written;
    }

    ret = audio_stream_start(playback);
    if (ret != IM_OK) {
        return ret;
    }

    while (written < recording_frames) {
        uint32_t frames_written = 0U;

        ret = audio_example_wait_period(playback);
        if (ret != IM_OK) {
            break;
        }
        ret = audio_stream_write(playback,
                                &s_recording[written],
                                recording_frames - written,
                                &frames_written);
        if (ret == IM_ERR_NOT_READY) {
            continue;   /* ring full, write again next period */
        }
        if ((ret != IM_OK) || (frames_written == 0U)) {
            if (ret == IM_OK) {
                ret = IM_ERR_IO;
            }
            break;
        }
        written += frames_written;
    }

    /* Wait until the hardware consumes all submitted frames before stop,
     * otherwise the cyclic DMA keeps replaying the tail of the ring. */
    if (ret == IM_OK) {
        uint32_t drain_timeout_ms = recording_frames * 1000U / AUDIO_EXAMPLE_SAMPLE_RATE_HZ + 1000U;
        uint32_t elapsed_ms = 0U;

        while (elapsed_ms < drain_timeout_ms) {
            audio_timestamp_t position;

            ret = audio_stream_position_get(playback, &position);
            if (ret != IM_OK) {
                break;
            }
            if (position.frame_index >= (uint64_t)recording_frames) {
                break;
            }
            sys_time_delay_ms(10U);
            elapsed_ms += 10U;
        }
        if ((ret == IM_OK) && (elapsed_ms >= drain_timeout_ms)) {
            ret = IM_ERR_TIMEOUT;
        }
    }
    if (ret == IM_OK) {
        ret = audio_stream_stop(playback, AUDIO_STOP_MODE_DROP);
    }
    return ret;
}

int main(void)
{
    audio_device_t *capture_device;
    audio_device_t *playback_device;
    audio_device_t *pwma_device;
    audio_stream_open_config_t capture_config;
    audio_stream_open_config_t playback_config;
    audio_stream_t *capture = NULL;
    audio_stream_t *playback = NULL;
    error_code_t ret;

    /* 1. Framework init: the example board hook registers its resources. */
    ret = audio_init();
    if (ret != IM_OK) {
        goto done;
    }
    ret = audio_device_get("es8311-capture",
                           &capture_device);
    if (ret != IM_OK) {
        goto done;
    }
    ret = audio_device_get("es8311-playback",
                           &playback_device);
    if (ret != IM_OK) {
        goto done;
    }
    ret = audio_device_get("pwma-playback",
                           &pwma_device);
    if (ret != IM_OK) {
        goto done;
    }

    /* 2. Capture through AIC + ES8311. */
    capture_config = audio_example_open_config(s_capture_ring,
                                               sizeof(s_capture_ring));
    ret = audio_stream_open(capture_device, &capture_config, &capture);
    if (ret != IM_OK) {
        goto done;
    }

    IM_LOGI("Audio example: recording %u ms", AUDIO_EXAMPLE_CAPTURE_MS);
    sys_time_delay_ms(1000U);   /* leave 1 s to prepare the signal source */
    ret = audio_example_record(capture);
    if (ret != IM_OK) {
        goto done;
    }
    IM_LOGI("Audio example: record done");

    ret = audio_stream_close(capture);
    if (ret != IM_OK) {
        goto done;
    }
    capture = NULL;
    im_time_delay_ms(AUDIO_EXAMPLE_STAGE_GAP_MS);

    /* 3. Playback through AIC + ES8311. */
    playback_config = audio_example_open_config(s_playback_ring,
                                                sizeof(s_playback_ring));
    ret = audio_stream_open(playback_device, &playback_config, &playback);
    if (ret != IM_OK) {
        goto done;
    }
    IM_LOGI("Audio example: replaying captured audio through ES8311");
    ret = audio_example_playback(playback);
    if (ret != IM_OK) {
        goto done;
    }
    ret = audio_stream_close(playback);
    if (ret != IM_OK) {
        goto done;
    }
    playback = NULL;

    im_time_delay_ms(AUDIO_EXAMPLE_STAGE_GAP_MS);

    /* 4. Playback through PWMA using the same captured PCM. */
    playback_config = audio_example_open_config(s_playback_ring,
                                                sizeof(s_playback_ring));
    ret = audio_stream_open(pwma_device, &playback_config, &playback);
    if (ret != IM_OK) {
        goto done;
    }
    IM_LOGI("Audio example: replaying captured audio through PWMA");
    ret = audio_example_playback(playback);

done:
    if (playback != NULL) {
        error_code_t close_ret = audio_stream_close(playback);

        if ((ret == IM_OK) && (close_ret != IM_OK)) {
            ret = close_ret;
        }
    }
    if (capture != NULL) {
        error_code_t close_ret = audio_stream_close(capture);

        if ((ret == IM_OK) && (close_ret != IM_OK)) {
            ret = close_ret;
        }
    }
    if (audio_is_initialized()) {
        error_code_t deinit_ret = audio_deinit();

        if ((ret == IM_OK) && (deinit_ret != IM_OK)) {
            ret = deinit_ret;
        }
    }

    IM_LOGI("Audio example: finished ret=%d", (int)ret);
    return (int)ret;
}
