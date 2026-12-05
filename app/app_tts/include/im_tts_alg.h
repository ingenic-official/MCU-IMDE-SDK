#ifndef IM_TTS_ALG_H
#define IM_TTS_ALG_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "im_tts_types.h"

/* The bundled model provides voice IDs 0 and 1. */
#define IM_TTS_ALG_VOICE_COUNT 2u

/*
 * TTS algorithm module: owns the SDK handle/workspace and exposes the
 * synchronous lifecycle (init/deinit), synthesis/PCM playback (process) and parameter control
 * (set_param). Every public call must come from the app's algorithm thread, which owns
 * the engine for the whole session. The SDK delivers PCM on its internal consumer thread
 * and waits for callbacks before process returns. Engine state, page instances and
 * playback jobs belong to the app layer.
 */

/* SDK synthesis parameters; tone_id is the voice ID applied to the SDK. */
typedef struct {
    float    speed;         /* Speed multiplier; the worker applies the latest UI target. */
    float    pitch;         /* Pitch multiplier; defaults to 1.0. */
    float    volume_dbfs;   /* SDK synthesis volume in dBFS; defaults to 4.0. */
    uint16_t tone_id;       /* 0 = female, 1 = male; must be below VOICE_COUNT. */
} im_tts_alg_cfg_t;

/* SDK defaults; callers override only the fields they change. */
im_tts_alg_cfg_t im_tts_alg_get_default_cfg(void);

/*
 * Create the SDK handle, allocate the workspace, initialize the engine and apply the
 * default parameters. Blocking. Calling it while the engine is already prepared is a no-op.
 */
int im_tts_alg_init(void);

/* Deinitialize/destroy the handle and free the workspace. Blocking. */
int im_tts_alg_deinit(void);

/*
 * Synthesize text_bytes bytes of UTF-8 text and write PCM to the open player stream.
 * The app checks pause between text segments; this call keeps writing the current segment
 * while the player handles stop checks. Writes may block when the buffer is full.
 * text must remain valid until return; a recorded player error returns IM_TTS_ERR_PLAYER.
 * The app handles cancellation at segment boundaries and during playback cleanup.
 */
int im_tts_alg_process(const char *text, size_t text_bytes);

/* Apply the complete SDK parameter set; call between process calls. */
int im_tts_alg_set_param(const im_tts_alg_cfg_t *params);

#endif /* IM_TTS_ALG_H */
