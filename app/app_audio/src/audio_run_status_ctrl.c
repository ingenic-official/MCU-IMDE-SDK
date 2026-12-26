/**
 * @file audio_run_status_ctrl.c
 * @brief Shared lifecycle transitions and polling for audio workers.
 */

#include <stddef.h>
#include <os.h>
#include "audio_run_status_ctrl.h"
#include "im_log.h"

static struct mutex audio_run_status_mutex;
static bool audio_run_status_mutex_inited; /**< True once the state mutex has been initialized; false otherwise. */

void im_audio_run_status_lock_init(void)
{
    if (audio_run_status_mutex_inited)
        return;

    os_mutex_init(&audio_run_status_mutex);
    audio_run_status_mutex_inited = true;
}

bool im_audio_run_status_set(volatile audio_run_status_t *status,
                             audio_run_status_t target, const char *name)
{
    bool set_success = false;
    audio_run_status_t cur_status;

    if (status == NULL)
        return false;

    os_mutex_lock(&audio_run_status_mutex);
    cur_status = *status;
    switch (target) {
    case AUDIO_RUN_INIT:
        set_success = (cur_status == AUDIO_RUN_RUNNING ||
                       cur_status == AUDIO_RUN_STOP);
        break;
    case AUDIO_RUN_RUNNING:
        set_success = (cur_status == AUDIO_RUN_INIT);
        break;
    case AUDIO_RUN_STOP:
        set_success = (cur_status == AUDIO_RUN_INIT ||
                       cur_status == AUDIO_RUN_RUNNING);
        break;
    default:
        break;
    }
    if (set_success)
        *status = target;
    os_mutex_unlock(&audio_run_status_mutex);

    if (!set_success) {
        IM_LOGE("%s status set failed, current:%d target:%d\n",
                     name != NULL ? name : "audio_run",
                     cur_status, target);
    }
    return set_success;
}

int im_audio_run_status_wait(volatile audio_run_status_t *status,
                             audio_run_status_t target, int timeout_ms,
                             const char *name)
{
    int elapsed_ms = 0;
    const int sleep_ms = 5;

    if (status == NULL)
        return -1;

    while (*status != target) {
        if (timeout_ms >= 0 && elapsed_ms >= timeout_ms) {
            IM_LOGE("%s release timeout, status:%d target:%d\n",
                         name != NULL ? name : "audio_run",
                         *status, target);
            return -1;
        }
        if (elapsed_ms > 25 && (elapsed_ms % 150) == 0) {
            IM_LOGI("%s release waiting, status:%d target:%d\n",
                        name != NULL ? name : "audio_run",
                        *status, target);
        }
        os_msleep(sleep_ms);
        elapsed_ms += sleep_ms;
    }
    return 0;
}
