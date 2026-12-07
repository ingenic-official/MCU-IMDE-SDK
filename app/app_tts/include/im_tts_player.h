#ifndef IM_TTS_PLAYER_H
#define IM_TTS_PLAYER_H

#include <stdbool.h>
#include <stdint.h>

#include "im_af_player.h"
#include "im_tts_types.h"

/*
 * The TTS player manages its PCM stream task; it does not
 * manage text, algorithms, or page state. IMAF is a service shared with the other applications, so
 * this module brings it up in im_tts_player_init() at app init and releases it when the page
 * session ends: whatever app page runs next re-initializes the service with its own configuration.
 * The SDK consumer thread writes PCM; the synthesis thread waits for those callbacks and playback
 * completion, while the HMI service thread handles pause and stop. IMAF task events update this
 * module through the player callback.
 */

/*
 * One open stream task plus the state latched by the IMAF event callback.
 * Writes and waits use the app's PLAY_STOPPING / APP_STOP states for cancellation.
 */
typedef struct {
    im_af_player_handle_t handle;  /* Written by open()/close() on the synthesis thread. */
    volatile bool complete;        /* Latched by the IMAF event callback. */
    volatile bool error;           /* Latched by PCM write failures and IMAF events. */
    volatile bool paused;          /* Latched by the IMAF event callback. */
} im_tts_player_ctx_t;

/* The single player instance; defined in im_tts_player.c. */
extern im_tts_player_ctx_t g_im_tts_player;

/*
 * Prepare reusable stream/task configuration and bring up the shared IMAF player service before
 * the first job. Called from im_tts_app_init(); safe to repeat, including when IMAF is already up.
 * It opens no stream and does not change the volume. Returns IM_TTS_ERR_NONE on success,
 * IM_TTS_ERR_PLAYER when configuration or service initialization fails.
 */
int im_tts_player_init(void);

/*
 * Open a 16 kHz/mono/16-bit stream on the shared IMAF player with the service's current global
 * output volume. im_tts_player_init() must prepare the configuration and shared service first.
 * Per-playback state is reset and playback starts automatically. Returns IM_TTS_ERR_PLAYER when the stream
 * cannot be opened. The UI sets the output volume; open does not change it.
 */
int im_tts_player_open(void);

/*
 * Write sample_count 16-bit samples, not bytes. The caller owns the input and it is not modified.
 * PCM is passed directly to IMAF; writes retry when the input buffer is full and return promptly after stop.
 */
int im_tts_player_write(const int16_t *samples, uint32_t sample_count);

/*
 * Mark end-of-stream and wait for the queued PCM to finish. timeout_ms is the budget for
 * continuous lack of progress, not the total audio duration; user-initiated pause does not
 * consume the budget, and stop/error returns early.
 */
int im_tts_player_drain(uint32_t timeout_ms);

/* Pause the current stream from the HMI service thread and wait for the PAUSED event. */
int im_tts_player_pause(void);

/*
 * Called by the synthesis thread during cleanup: stop the stream and release its task handle.
 * The shared IMAF service itself is left running for other users.
 */
int im_tts_player_close(void);

/*
 * Called when the page session ends, after the stream task is closed: release the shared IMAF
 * service so the next page owner can initialize it with its own configuration.
 */
void im_tts_player_deinit(void);

#endif /* IM_TTS_PLAYER_H */
