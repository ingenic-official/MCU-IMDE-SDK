#ifndef IM_TTS_APP_H
#define IM_TTS_APP_H

#include <stdbool.h>
#include <stdint.h>

#include <os/mutex.h>

#include "im_tts_types.h"

/*
 * TTS app public entry points. The app owns one playback worker per page session; the UI submits
 * playback/browse commands through im_tts_hmi.h and writes parameter targets directly. The controls and
 * directory browsing are handled directly by the HMI service thread; only synthesis runs on the worker.
 */

/* State shared by the UI, HMI service thread and playback worker. */
typedef struct {
    /*
     * Guards the fields that cannot be published as a single word: the play_file buffer (copied whole
     * by the HMI thread, read whole by the worker), the parameter snapshot shared by the UI and worker,
     * and the compound read-modify-write of play_state in the pause/resume rollback.
     * The single-word volatile state fields below are written without it.
     */
    struct mutex lock;

    /* App lifecycle: INIT -> RUNNING -> STOP -> INIT. STOP is the teardown signal. */
    volatile im_tts_app_state_t app_state;

    /*
     * Playback state and the requests the worker polls: PAUSED (pause backpressure) and
     * STOPPING (abort the running playback). Publishes are single words and need no lock; only the
     * pause/resume rollback takes 'lock' because it reads the state back before rewriting it.
     */
    volatile im_tts_play_state_t play_state;

    /* Parameters: UI writes and worker snapshots use lock; the worker compares its last applied values. */
    float    target_speed;
    uint16_t target_tone;

    /* Single slot: the TXT file the worker plays; the HMI thread fills it, the worker reads it once. */
    char play_file[IM_TTS_FILE_PATH_MAX];
} im_tts_app_ctx_t;

/* Shared app state; callers follow the locking and publication rules above. */
im_tts_app_ctx_t *im_tts_app_get_context(void);

/* Lifecycle */
int im_tts_app_init(void); /* enter: start session thread, load model */
int im_tts_app_deinit(void);           /* service thread: stop, release model, join worker */

#endif /* IM_TTS_APP_H */
