#include <os.h>
#include <stdio.h>
#include "im_af_examples.h"
#include "im_log.h"
#include "im_af_player.h"

#define IM_AF_EXAMPLE_MP3_MIX_BACKGROUND_PATH "/mscblk1p0/story.mp3"
#define IM_AF_EXAMPLE_MP3_MIX_PROMPT_PATH "/mscblk1p0/wozai.wav"
#define IM_AF_EXAMPLE_MP3_MIX_PROMPT_DELAY_MS 5000u
#define IM_AF_EXAMPLE_MP3_MIX_TIMEOUT_MS 120000u

static const char *im_af_example_mp3_mix_event_name(
    im_af_player_event_t event)
{
    switch (event) {
    case IM_AF_PLAYER_EVENT_COMPLETE:
        return "complete";
    case IM_AF_PLAYER_EVENT_ERROR:
        return "error";
    case IM_AF_PLAYER_EVENT_STOPPED:
        return "stopped";
    default:
        return "state";
    }
}

static void im_af_example_mp3_mix_event(im_af_player_handle_t handle,
                                        im_af_player_event_t event,
                                        void *user_data)
{
    (void)user_data;
    IM_LOGI("im_af mp3 mix: handle=%lu event=%s",
            (unsigned long)handle,
            im_af_example_mp3_mix_event_name(event));
}

static int im_af_example_mp3_mix_wait_complete(
    im_af_player_handle_t handle, uint32_t timeout_ms)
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

/**
 * @brief Play an MP3 story in the background and mix a WAV prompt over it.
 * @return IM_AF_OK when both files complete, or a negative IM_AF error code.
 */
int im_af_example_play_mp3_mix(void)
{
    im_af_player_cfg_t cfg;
    im_af_player_task_cfg_t background_attr;
    im_af_player_task_cfg_t prompt_attr;
    im_af_player_file_cfg_t background_file_cfg;
    im_af_player_file_cfg_t prompt_file_cfg;
    im_af_player_handle_t background = IM_AF_PLAYER_INVALID_HANDLE;
    im_af_player_handle_t prompt = IM_AF_PLAYER_INVALID_HANDLE;
    int ret;

    ret = im_af_player_cfg_default(&cfg);
    if (ret != IM_AF_OK) {
        return ret;
    }
    /* The background is MP3, so the player needs its decoder. */
    cfg.enable_decoder = true;
    cfg.enable_fmt_conv = true;
    cfg.mix.enable_mix = true;
    cfg.mix.max_mix_inputs = 4u;
    ret = im_af_player_init(&cfg);
    if (ret != IM_AF_OK) {
        return ret;
    }

    ret = im_af_player_task_cfg_set_default(&background_attr);
    if (ret != IM_AF_OK) {
        goto out;
    }
    background_attr.name = "im_af_mp3_mix_story";
    background_attr.pri = IM_AF_PLAYER_PRI_LOW;
    background_attr.event_cb = im_af_example_mp3_mix_event;
    background_attr.mix.enable_mix = true;
    background_attr.mix.gain_q8_8 = 512u;
    background_attr.mix.duckable = true;
    ret = im_af_player_file_cfg_set_default(&background_file_cfg);
    if (ret != IM_AF_OK) {
        goto out;
    }
    background_file_cfg.file_type = IM_AF_PLAYER_FILE_TYPE_MP3;
    ret = im_af_player_open_file(IM_AF_EXAMPLE_MP3_MIX_BACKGROUND_PATH,
                                 &background_file_cfg, &background_attr, &background);
    if (ret != IM_AF_OK) {
        goto out;
    }
    IM_LOGI("im_af mp3 mix: background=%s",
            IM_AF_EXAMPLE_MP3_MIX_BACKGROUND_PATH);

    os_msleep(IM_AF_EXAMPLE_MP3_MIX_PROMPT_DELAY_MS * 2);

    ret = im_af_player_task_cfg_set_default(&prompt_attr);
    if (ret != IM_AF_OK) {
        goto out;
    }
    prompt_attr.name = "im_af_mp3_mix_prompt";
    prompt_attr.pri = IM_AF_PLAYER_PRI_LOW;
    prompt_attr.event_cb = im_af_example_mp3_mix_event;
    prompt_attr.mix.enable_mix = true;
    prompt_attr.mix.gain_q8_8 = 512u;
    prompt_attr.mix.duck_background = true;
    ret = im_af_player_file_cfg_set_default(&prompt_file_cfg);
    if (ret != IM_AF_OK) {
        goto out;
    }
    prompt_file_cfg.file_type = IM_AF_PLAYER_FILE_TYPE_WAV;
    ret = im_af_player_open_file(IM_AF_EXAMPLE_MP3_MIX_PROMPT_PATH,
                                 &prompt_file_cfg, &prompt_attr, &prompt);
    if (ret != IM_AF_OK) {
        goto out;
    }
    IM_LOGI("im_af mp3 mix: prompt=%s, background duck=-12 dB",
            IM_AF_EXAMPLE_MP3_MIX_PROMPT_PATH);

    ret = im_af_example_mp3_mix_wait_complete(
        prompt, IM_AF_EXAMPLE_MP3_MIX_TIMEOUT_MS);
    if (ret != IM_AF_OK) {
        goto out;
    }
    IM_LOGI("im_af mp3 mix: prompt complete; background continues");
    ret = im_af_example_mp3_mix_wait_complete(
        background, IM_AF_EXAMPLE_MP3_MIX_TIMEOUT_MS);

out:
    if (ret != IM_AF_OK) {
        IM_LOGE("im_af mp3 mix: failed, ret=%d", ret);
    } else {
        IM_LOGE("im_af mp3 mix play complete");
    }

    if (prompt != IM_AF_PLAYER_INVALID_HANDLE) {
        im_af_player_close(prompt);
    }
    if (background != IM_AF_PLAYER_INVALID_HANDLE) {
        im_af_player_close(background);
    }

    im_af_player_deinit();
    return ret;
}
