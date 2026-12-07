#ifndef IM_TTS_TYPES_H
#define IM_TTS_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/*
 * Capacity constants are byte capacities, not character counts.
 * Batch size is independent of the total number of files in a directory;
 * directories with 33 or 500 entries are valid.
 */
/* Keep UI batches within the existing 1120-byte HMI payload pool block. */
#define IM_TTS_BATCH_MAX       12
#define IM_TTS_FILE_NAME_MAX   64
#define IM_TTS_DIR_PATH_MAX    192
#define IM_TTS_FILE_PATH_MAX   192

/* Shared speed limits/default and player volume limit; used by the app, algorithm, player and UI. */
#define IM_TTS_SPEED_MIN       0.75f
#define IM_TTS_SPEED_MAX       2.0f
#define IM_TTS_SPEED_DEFAULT   1.0f
#define IM_TTS_VOLUME_MAX      10u

typedef enum {
    IM_TTS_SRC_FROM_FLASH = 0,
    IM_TTS_SRC_FROM_SD,
    IM_TTS_SRC_COUNT
} im_tts_source_t;

/* App lifecycle state: init -> running -> stop -> init. */
typedef enum {
    IM_TTS_APP_INIT = 0,   /* Not started: no session resources are held. */
    IM_TTS_APP_RUNNING,    /* Session up: the worker serves playbacks. */
    IM_TTS_APP_STOP        /* Stop requested: the worker tears the session down. */
} im_tts_app_state_t;

/*
 * Playback state: steady states only. PAUSE/RESUME are applied as the target state and rolled back on
 * failure; STOPPING is kept as a request state so a new PLAY is refused until the stopped playback has
 * unwound on the worker.
 */
typedef enum {
    IM_TTS_PLAY_IDLE = 0,
    IM_TTS_PLAY_PLAYING,
    IM_TTS_PLAY_PAUSED,
    IM_TTS_PLAY_STOPPING,
    IM_TTS_PLAY_ERROR
} im_tts_play_state_t;

/*
 * Algorithm session state as seen by the UI. A page session always loads the engine immediately, so the
 * only observable states are LOADING (coming up), READY, and ERROR; there is no separate unloaded or
 * releasing state to track.
 */
typedef enum {
    IM_TTS_ENGINE_LOADING = 0,
    IM_TTS_ENGINE_READY,
    IM_TTS_ENGINE_ERROR
} im_tts_engine_state_t;

/* Unified event error codes; 0 means success. */
typedef enum {
    IM_TTS_ERR_NONE = 0,
    IM_TTS_ERR_BUSY = -1,
    IM_TTS_ERR_OPEN_DIR = -2,
    IM_TTS_ERR_NO_FILE = -3,
    IM_TTS_ERR_NAME_TOO_LONG = -5,
    IM_TTS_ERR_OPEN_TEXT = -6,
    IM_TTS_ERR_TEXT_EMPTY = -8,
    IM_TTS_ERR_PLAYER = -9,
    IM_TTS_ERR_ENGINE = -10,
    IM_TTS_ERR_NO_SELECTION = -11,
    IM_TTS_ERR_BAD_PATH = -12,       /* Escapes the root, is too long, or has an invalid path/name. */
    IM_TTS_ERR_TEXT_INVALID = -13,   /* Text contains NUL or invalid UTF-8. */
    IM_TTS_ERR_NOT_READY = -14,      /* Engine is not ready; wait for READY or prepare again. */
    IM_TTS_ERR_TIMEOUT = -15,        /* No-progress timeout; time spent paused is excluded. */
    IM_TTS_ERR_INVALID_PARAM = -16,
    IM_TTS_ERR_NO_MEMORY = -17,
    IM_TTS_ERR_IO = -18
} im_tts_error_t;

#endif /* IM_TTS_TYPES_H */
