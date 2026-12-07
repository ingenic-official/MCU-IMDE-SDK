#include <os.h>
#include <stdint.h>
#include "im_af_cap.h"
#include "im_af_examples.h"
#include "im_af_player.h"
#include "im_log.h"

#define IM_AF_EXAMPLE_DUPLEX_FRAMES 320u
#define IM_AF_EXAMPLE_DUPLEX_CHUNKS 150u
#define IM_AF_EXAMPLE_DUPLEX_WAIT_MS 10000u

typedef struct {
    volatile uint64_t frames;
} im_af_example_duplex_cap_context_t;

static void im_af_example_duplex_cap_cb(im_af_cap_output_t output_mask,
                                        const im_af_frame_t *frame,
                                        void *user_data)
{
    im_af_example_duplex_cap_context_t *context =
        (im_af_example_duplex_cap_context_t *)user_data;

    (void)output_mask;
    if (context != NULL && frame != NULL) {
        context->frames += frame->info.frame_count;
    }
}

static void im_af_example_duplex_fill_tone(int16_t *buffer, uint32_t frames, uint32_t *phase)
{
    uint32_t i;

    for (i = 0u; i < frames; ++i) {
        buffer[i] = ((*phase & 0x100u) != 0u) ? 10000 : -10000;
        *phase += 11u;
    }
}

static int im_af_example_duplex_wait(im_af_player_handle_t handle)
{
    uint32_t elapsed = 0u;

    while (elapsed < IM_AF_EXAMPLE_DUPLEX_WAIT_MS) {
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

int im_af_example_play_and_cap(void)
{
    const im_af_pcm_format_t format = {
        .sample_rate_hz = 16000u,
        .channels = 1u,
        .bits_per_sample = 16u,
        .sample_format = IM_AF_SAMPLE_S16LE,
    };
    im_af_cap_cfg_t cap_cfg;
    im_af_example_duplex_cap_context_t cap_context = {0};
    im_af_player_cfg_t player_cfg;
    im_af_player_task_cfg_t task_cfg;
    im_af_player_stream_cfg_t stream_cfg;
    im_af_player_handle_t player = IM_AF_PLAYER_INVALID_HANDLE;
    bool player_initialized = false;
    int16_t buffer[IM_AF_EXAMPLE_DUPLEX_FRAMES];
    uint32_t phase = 0u;
    uint32_t i;
    int ret;

    ret = im_af_cap_cfg_default(&cap_cfg);
    if (ret != IM_AF_OK) {
        goto out;
    }
    ret = im_af_cap_init(&cap_cfg);
    if (ret != IM_AF_OK) {
        goto out;
    }

    im_af_cap_set_volume(76);

    ret = im_af_cap_subscribe(im_af_example_duplex_cap_cb, &cap_context);
    if (ret != IM_AF_OK) {
        goto out;
    }
    ret = im_af_cap_start();
    if (ret != IM_AF_OK) {
        goto out;
    }

    ret = im_af_player_cfg_default(&player_cfg);
    if (ret != IM_AF_OK) {
        goto out;
    }
    ret = im_af_player_init(&player_cfg);
    if (ret != IM_AF_OK) {
        goto out;
    }
    player_initialized = true;
    ret = im_af_player_task_cfg_set_default(&task_cfg);
    if (ret != IM_AF_OK) {
        goto out;
    }
    task_cfg.name = "im_af_play_cap";
    task_cfg.pri = IM_AF_PLAYER_PRI_LOW;
    ret = im_af_player_stream_cfg_set_default(&stream_cfg);
    if (ret != IM_AF_OK) {
        goto out;
    }
    stream_cfg.pcm_input_format = format;
    ret = im_af_player_open_stream(&stream_cfg, &task_cfg, &player);
    if (ret != IM_AF_OK) {
        goto out;
    }
    for (i = 0u; i < IM_AF_EXAMPLE_DUPLEX_CHUNKS; ++i) {
        im_af_example_duplex_fill_tone(buffer,
                                      IM_AF_EXAMPLE_DUPLEX_FRAMES, &phase);
        ret = im_af_player_write(player, buffer, sizeof(buffer), 1000u);
        if (ret < 0) {
            break;
        }
    }
    if (ret < 0) {
        goto out;
    }
    ret = im_af_player_set_eos(player);
    if (ret != IM_AF_OK) {
        goto out;
    }
    ret = im_af_example_duplex_wait(player);

out:
    if (ret == IM_AF_OK) {
        IM_LOGI("im_af play and cap complete");
    } else {
        IM_LOGE("im_af play and cap example: failed ret=%d", ret);
    }
    if (player != IM_AF_PLAYER_INVALID_HANDLE) {
        im_af_player_close(player);
    }
    if (player_initialized) {
        im_af_player_deinit();
    }
    im_af_cap_stop();
    im_af_cap_unsubscribe(im_af_example_duplex_cap_cb, &cap_context);
    im_af_cap_deinit();
    return ret;
}
