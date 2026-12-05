#include <os.h>
#include <stdio.h>
#include "im_af_examples.h"
#include "im_log.h"
#include "im_af_player.h"

#define IM_AF_EXAMPLE_OPUS_MP3_INTERRUPT_BACKGROUND_PATH "/mscblk1p0/music.opus"
#define IM_AF_EXAMPLE_OPUS_MP3_INTERRUPT_PROMPT_PATH "/mscblk1p0/wozai.mp3"
#define IM_AF_EXAMPLE_OPUS_MP3_INTERRUPT_PROMPT_DELAY_MS 5000u
#define IM_AF_EXAMPLE_OPUS_MP3_INTERRUPT_TIMEOUT_MS 120000u

static const char *im_af_example_opus_mp3_interrupt_event_name(
    im_af_player_event_t event)
{
    switch (event) {
    case IM_AF_PLAYER_EVENT_COMPLETE:
        return "complete";
    case IM_AF_PLAYER_EVENT_INTERRUPTED:
        return "interrupted";
    case IM_AF_PLAYER_EVENT_RESUMED:
        return "resumed";
    case IM_AF_PLAYER_EVENT_PAUSED:
        return "paused";
    case IM_AF_PLAYER_EVENT_STOPPED:
        return "stopped";
    case IM_AF_PLAYER_EVENT_ERROR:
    default:
        return "error";
    }
}

static void im_af_example_opus_mp3_interrupt_event(
    im_af_player_handle_t handle, im_af_player_event_t event, void *user_data)
{
    (void)user_data;
    IM_LOGI("im_af opus mp3 interrupt: handle=%lu event=%s",
            (unsigned long)handle,
            im_af_example_opus_mp3_interrupt_event_name(event));
}

static int im_af_example_opus_mp3_interrupt_wait_complete(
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

static int im_af_example_opus_mp3_interrupt_open(
    const char *path, im_af_player_file_type_t file_type, const char *name,
    im_af_player_priority_t pri, im_af_player_handle_t *handle_out)
{
    im_af_player_task_cfg_t task_cfg;
    im_af_player_file_cfg_t file_cfg;
    int ret;

    ret = im_af_player_task_cfg_set_default(&task_cfg);
    if (ret != IM_AF_OK) {
        return ret;
    }
    task_cfg.name = name;
    task_cfg.pri = pri;
    task_cfg.event_cb = im_af_example_opus_mp3_interrupt_event;
    ret = im_af_player_file_cfg_set_default(&file_cfg);
    if (ret != IM_AF_OK) {
        return ret;
    }
    file_cfg.file_type = file_type;
    ret = im_af_player_open_file(path, &file_cfg, &task_cfg, handle_out);
    if (ret != IM_AF_OK) {
        return ret;
    }
    return IM_AF_OK;
}

/**
 * @brief Play an Ogg Opus file as background music and let an MP3 prompt take
 *        exclusive playback, then resume the music where it left off.
 * @return IM_AF_OK when both files complete, or a negative IM_AF error code.
 * @note Neither task enables mixing, so a task holds playback focus while it
 *       runs and the other one is interrupted; the prompt outranks the
 *       background by task priority. The background worker notices the higher
 *       priority candidate within one worker period, stops its backend, and
 *       restarts it with an IM_AF_PLAYER_EVENT_RESUMED once the prompt exits.
 * @note Requires Opus decoding, MP3 decoding, and format conversion support.
 */
int im_af_example_play_opus_mp3_interrupt(void)
{
    im_af_player_cfg_t cfg;
    im_af_player_handle_t background = IM_AF_PLAYER_INVALID_HANDLE;
    im_af_player_handle_t prompt = IM_AF_PLAYER_INVALID_HANDLE;
    int ret;

    ret = im_af_player_cfg_default(&cfg);
    if (ret != IM_AF_OK) {
        return ret;
    }
    /* Opus decodes at 48 kHz and both files render at the 16 kHz output
     * format, so the decoder and format conversion are both required. */
    cfg.enable_decoder = true;
    cfg.enable_fmt_conv = true;
    ret = im_af_player_init(&cfg);
    if (ret != IM_AF_OK) {
        return ret;
    }

    ret = im_af_example_opus_mp3_interrupt_open(
        IM_AF_EXAMPLE_OPUS_MP3_INTERRUPT_BACKGROUND_PATH,
        IM_AF_PLAYER_FILE_TYPE_OPUS, "im_af_opus_mp3_music",
        IM_AF_PLAYER_PRI_LOW, &background);
    if (ret != IM_AF_OK) {
        goto out;
    }
    IM_LOGI("im_af opus mp3 interrupt: background=%s",
            IM_AF_EXAMPLE_OPUS_MP3_INTERRUPT_BACKGROUND_PATH);

    os_msleep(IM_AF_EXAMPLE_OPUS_MP3_INTERRUPT_PROMPT_DELAY_MS);

    ret = im_af_example_opus_mp3_interrupt_open(
        IM_AF_EXAMPLE_OPUS_MP3_INTERRUPT_PROMPT_PATH,
        IM_AF_PLAYER_FILE_TYPE_MP3, "im_af_opus_mp3_prompt",
        IM_AF_PLAYER_PRI_URGENT, &prompt);
    if (ret != IM_AF_OK) {
        goto out;
    }
    IM_LOGI("im_af opus mp3 interrupt: prompt=%s; background is interrupted",
            IM_AF_EXAMPLE_OPUS_MP3_INTERRUPT_PROMPT_PATH);

    ret = im_af_example_opus_mp3_interrupt_wait_complete(
        prompt, IM_AF_EXAMPLE_OPUS_MP3_INTERRUPT_TIMEOUT_MS);
    if (ret != IM_AF_OK) {
        goto out;
    }
    im_af_player_close(prompt);
    prompt = IM_AF_PLAYER_INVALID_HANDLE;

    IM_LOGI("im_af opus mp3 interrupt: prompt complete; background resumes");
    ret = im_af_example_opus_mp3_interrupt_wait_complete(
        background, IM_AF_EXAMPLE_OPUS_MP3_INTERRUPT_TIMEOUT_MS);

out:
    if (prompt != IM_AF_PLAYER_INVALID_HANDLE) {
        im_af_player_close(prompt);
    }
    if (background != IM_AF_PLAYER_INVALID_HANDLE) {
        im_af_player_stop(background);
        im_af_player_close(background);
    }
    if (ret != IM_AF_OK) {
        IM_LOGE("im_af opus mp3 interrupt: failed, ret=%d", ret);
    } else {
        IM_LOGI("im_af opus mp3 interrupt complete");
    }
    im_af_player_deinit();
    return ret;
}
