#ifndef _AUDIO_RUN_STATUS_CTRL_H_
#define _AUDIO_RUN_STATUS_CTRL_H_

#include <stdbool.h>

#define AUDIO_EXIT_TIMEOUT_MS 2000

typedef enum {
    AUDIO_RUN_INIT = 0,
    AUDIO_RUN_RUNNING,
    AUDIO_RUN_STOP,
} audio_run_status_t;

void im_audio_run_status_lock_init(void);
bool im_audio_run_status_set(volatile audio_run_status_t *status,
                             audio_run_status_t target, const char *name);
int im_audio_run_status_wait(volatile audio_run_status_t *status,
                             audio_run_status_t target, int timeout_ms,
                             const char *name);

#endif /* _AUDIO_RUN_STATUS_CTRL_H_ */
