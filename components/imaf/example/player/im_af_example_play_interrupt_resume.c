#include <os.h>
#include <stdio.h>
#include "im_af_examples.h"
#include "im_log.h"
#include "im_af_player.h"

#define IM_AF_EXAMPLE_INTERRUPT_BACKGROUND_PATH "/mscblk1p0/mono_s16le_16000.pcm"
#define IM_AF_EXAMPLE_INTERRUPT_PROMPT_PATH "/mscblk1p0/wozai.wav"
#define IM_AF_EXAMPLE_INTERRUPT_INTERVAL_MS 5000u
#define IM_AF_EXAMPLE_INTERRUPT_COUNT 10u
#define IM_AF_EXAMPLE_INTERRUPT_TIMEOUT_MS 10000u
#define IM_AF_EXAMPLE_INTERRUPT_TAIL_MS 10000u

typedef struct {
    struct mutex lock;
    thread_cond_t cond;
    bool done;
    im_af_player_event_t event;
} im_af_example_interrupt_wait_t;

static const char *im_af_example_interrupt_event_name(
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

static void im_af_example_interrupt_event(im_af_player_handle_t handle,
                                          im_af_player_event_t event,
                                          void *user_data)
{
    im_af_example_interrupt_wait_t *wait =
        (im_af_example_interrupt_wait_t *)user_data;

    IM_LOGI("im_af interrupt: handle=%lu event=%s",
            (unsigned long)handle, im_af_example_interrupt_event_name(event));
    if (wait == NULL) {
        return;
    }
    os_mutex_lock(&wait->lock);
    wait->event = event;
    wait->done = true;
    os_thread_cond_broadcast(&wait->cond);
    os_mutex_unlock(&wait->lock);
}

static int im_af_example_interrupt_wait_event(
    im_af_example_interrupt_wait_t *wait, uint32_t timeout_ms)
{
    int wait_ret;
    im_af_player_event_t event;

    os_mutex_lock(&wait->lock);
    while (!wait->done) {
        wait_ret = os_thread_cond_wait_timeout(&wait->cond, &wait->lock,
                                            timeout_ms);
        if (wait_ret < 0 && !wait->done) {
            os_mutex_unlock(&wait->lock);
            return IM_AF_ERR_TIMEOUT;
        }
    }
    event = wait->event;
    os_mutex_unlock(&wait->lock);
    return event == IM_AF_PLAYER_EVENT_COMPLETE ? IM_AF_OK : IM_AF_ERR_IO;
}

static int im_af_example_interrupt_play_prompt(
    im_af_player_handle_t *handle_out)
{
    im_af_example_interrupt_wait_t wait;
    im_af_player_task_cfg_t task_cfg;
    im_af_player_file_cfg_t file_cfg;
    im_af_player_handle_t handle = IM_AF_PLAYER_INVALID_HANDLE;
    int ret;

    os_mutex_init(&wait.lock);
    os_thread_cond_init(&wait.cond);
    wait.done = false;
    wait.event = IM_AF_PLAYER_EVENT_ERROR;

    ret = im_af_player_task_cfg_set_default(&task_cfg);
    if (ret != IM_AF_OK) {
        return ret;
    }
    task_cfg.name = "im_af_interrupt_prompt";
    task_cfg.pri = IM_AF_PLAYER_PRI_URGENT;
    task_cfg.event_cb = im_af_example_interrupt_event;
    task_cfg.user_data = &wait;
    ret = im_af_player_file_cfg_set_default(&file_cfg);
    if (ret != IM_AF_OK) {
        return ret;
    }
    file_cfg.file_type = IM_AF_PLAYER_FILE_TYPE_WAV;
    ret = im_af_player_open_file(IM_AF_EXAMPLE_INTERRUPT_PROMPT_PATH, &file_cfg,
                                &task_cfg, &handle);
    if (ret != IM_AF_OK) {
        return ret;
    }
    ret = im_af_example_interrupt_wait_event(
        &wait, IM_AF_EXAMPLE_INTERRUPT_TIMEOUT_MS);
    if (ret != IM_AF_OK) {
        im_af_player_close(handle);
        return ret;
    }
    *handle_out = handle;
    return IM_AF_OK;
}

int im_af_example_play_interrupt_resume(void)
{
    im_af_player_cfg_t cfg;
    im_af_player_task_cfg_t background_attr;
    im_af_player_file_cfg_t background_file_cfg;
    im_af_player_handle_t background = IM_AF_PLAYER_INVALID_HANDLE;
    im_af_player_handle_t prompt = IM_AF_PLAYER_INVALID_HANDLE;
    unsigned int i;
    int ret;

    ret = im_af_player_cfg_default(&cfg);
    if (ret != IM_AF_OK) {
        return ret;
    }
    ret = im_af_player_init(&cfg);
    if (ret != IM_AF_OK) {
        return ret;
    }

    ret = im_af_player_task_cfg_set_default(&background_attr);
    if (ret != IM_AF_OK) {
        im_af_player_deinit();
        return ret;
    }
    background_attr.name = "im_af_interrupt_background";
    background_attr.pri = IM_AF_PLAYER_PRI_LOW;
    background_attr.event_cb = im_af_example_interrupt_event;
    ret = im_af_player_file_cfg_set_default(&background_file_cfg);
    if (ret != IM_AF_OK) {
        im_af_player_deinit();
        return ret;
    }
    IM_LOGI("im_af interrupt resume: playing");
    ret = im_af_player_open_file(IM_AF_EXAMPLE_INTERRUPT_BACKGROUND_PATH,
                                 &background_file_cfg, &background_attr, &background);
    if (ret != IM_AF_OK) {
        im_af_player_deinit();
        return ret;
    }
    for (i = 0u; i < IM_AF_EXAMPLE_INTERRUPT_COUNT; ++i) {
        os_msleep(IM_AF_EXAMPLE_INTERRUPT_INTERVAL_MS);
        IM_LOGI("im_af interrupt: open prompt task, round=%u", i + 1u);
        ret = im_af_example_interrupt_play_prompt(&prompt);
        if (ret != IM_AF_OK) {
            goto out;
        }
        IM_LOGI("im_af interrupt: prompt complete; scheduler should have "
                "resumed background, round=%u", i + 1u);
        im_af_player_close(prompt);
        prompt = IM_AF_PLAYER_INVALID_HANDLE;
    }

    IM_LOGI("im_af interrupt: all rounds complete; background continues for "
            "%u ms", IM_AF_EXAMPLE_INTERRUPT_TAIL_MS);
    os_msleep(IM_AF_EXAMPLE_INTERRUPT_TAIL_MS);

out:
    if (ret != IM_AF_OK) {
        IM_LOGE("im_af interrupt: failed, ret=%d", ret);
    }
    if (prompt != IM_AF_PLAYER_INVALID_HANDLE) {
        im_af_player_close(prompt);
    }
    if (background != IM_AF_PLAYER_INVALID_HANDLE) {
        IM_LOGI("im_af interrupt: stopping background during test cleanup");
        im_af_player_stop(background);
        im_af_player_close(background);
    }
    IM_LOGI("im_af interrupt play complete");
    im_af_player_deinit();
    return ret;
}
