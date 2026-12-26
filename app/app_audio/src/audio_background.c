/**
 * @file audio_background.c
 * @brief Worker for looping the bundled background PCM track.
 */

#include <os.h>
#include "audio_background.h"
#include "audio_run_status_ctrl.h"
#include "im_af_player.h"
#include "im_log.h"

static volatile audio_bg_play_state_t bg_state = BG_PLAY_STOPPED;
static volatile audio_run_status_t audio_background_status = AUDIO_RUN_INIT;
static volatile im_af_player_handle_t audio_bg_task_id = IM_AF_PLAYER_INVALID_HANDLE;

audio_bg_play_state_t audio_get_bg_play_state(void)
{
    return bg_state;
}

void audio_set_bg_play_state(audio_bg_play_state_t state)
{
    bg_state = state;
}

static void audio_background_file_play_cb(im_af_player_handle_t handle,
                                          im_af_player_event_t event,
                                          void *user_data)
{
    (void)user_data;

    if ((event == IM_AF_PLAYER_EVENT_COMPLETE ||
         event == IM_AF_PLAYER_EVENT_STOPPED) &&
        audio_bg_task_id == handle) {
        audio_bg_task_id = IM_AF_PLAYER_INVALID_HANDLE;
    }
}

static void im_audio_background_process(void *arg)
{
    int pre_state = BG_PLAY_STOPPED;

    /** Shutdown waits for the worker to report its idle state rather than joining the detached thread. */
    os_thread_detach(NULL);

    while (audio_background_status == AUDIO_RUN_RUNNING) {
        if (pre_state != bg_state) {
            pre_state = bg_state;
            if (bg_state == BG_PLAY_STOPPED) {
                if (audio_bg_task_id != IM_AF_PLAYER_INVALID_HANDLE) {
                    IM_LOGI("pause background player:%u\n", audio_bg_task_id);
                    im_af_player_pause(audio_bg_task_id);
                }
            } else {
                if (audio_bg_task_id != IM_AF_PLAYER_INVALID_HANDLE) {
                    IM_LOGI("resume background player:%u\n", audio_bg_task_id);
                    im_af_player_resume(audio_bg_task_id);
                }
            }
        }

        if (bg_state == BG_PLAY_STOPPED) {
            os_msleep(50);
            continue;
        }

        if (audio_bg_task_id == IM_AF_PLAYER_INVALID_HANDLE) {
            im_af_player_task_cfg_t task_cfg;
            im_af_player_handle_t new_handle = IM_AF_PLAYER_INVALID_HANDLE;
            int ret;

            im_af_player_task_cfg_set_default(&task_cfg);
            task_cfg.name = "audio_background";
            task_cfg.pri = IM_AF_PLAYER_PRI_NORMAL;
            task_cfg.event_cb = audio_background_file_play_cb;
            ret = im_af_player_open_file(AUDIO_PCM_FILE_PATH, NULL, &task_cfg,
                                         &new_handle);
            if (ret != IM_AF_OK) {
                audio_bg_task_id = IM_AF_PLAYER_INVALID_HANDLE;
                IM_LOGE("open background pcm failed path=%s ret=%d\n",
                             AUDIO_PCM_FILE_PATH, ret);
            } else {
                audio_bg_task_id = new_handle;
                IM_LOGI("Play pcm file %s handle:%u\n",
                            AUDIO_PCM_FILE_PATH, audio_bg_task_id);
            }
        }
        for (int i = 0; audio_background_status == AUDIO_RUN_RUNNING && i < 10; ++i) {
            os_msleep(50);
        }
    }

    im_audio_run_status_set(&audio_background_status, AUDIO_RUN_INIT, "audio_background");
}

int im_audio_background_start(void)
{
    if (audio_background_status != AUDIO_RUN_INIT) {
        IM_LOGI("background already started\n");
        return -1;
    }

    if (!im_audio_run_status_set(&audio_background_status, AUDIO_RUN_RUNNING, "audio_background")) {
        return -1;
    }
    if (os_thread_create("audio_background", 8 * 1024, im_audio_background_process, NULL) == NULL) {
        im_audio_run_status_set(&audio_background_status, AUDIO_RUN_INIT, "audio_background");
        return -1;
    }

    return 0;
}

int im_audio_background_stop(void)
{
    im_af_player_handle_t handle;
    int ret;

    bg_state = BG_PLAY_STOPPED;
    if (audio_background_status == AUDIO_RUN_RUNNING) {
        im_audio_run_status_set(&audio_background_status, AUDIO_RUN_STOP, "audio_background");
    }
    ret = im_audio_run_status_wait(&audio_background_status, AUDIO_RUN_INIT,
                                   AUDIO_EXIT_TIMEOUT_MS, "audio_background");
    if (ret != 0) {
        return ret;
    }

    /** The worker is idle and can no longer open another playback task. */
    handle = audio_bg_task_id;
    if (handle != IM_AF_PLAYER_INVALID_HANDLE) {
        ret = im_af_player_close(handle);
        if (ret != IM_AF_OK) {
            return ret;
        }
        audio_bg_task_id = IM_AF_PLAYER_INVALID_HANDLE;
    }
    return 0;
}
