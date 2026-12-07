/**
 * @file im_bt_audio_source.h
 * @brief Non-blocking PCM handoff from an audio worker to a Bluetooth Host.
 */
#ifndef IM_BT_AUDIO_SOURCE_H
#define IM_BT_AUDIO_SOURCE_H

#include "im_error.h"
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define IM_BT_AUDIO_SOURCE_CHANNELS 2U
#define IM_BT_AUDIO_SOURCE_CAPACITY_FRAMES 8192U

typedef struct {
    uint32_t sample_rate_hz;
    uint32_t generation;
    uint32_t buffered_frames;
    bool active;
    bool eos;
} im_bt_audio_source_status_t;

/** Host-only: publish negotiated S16LE stereo format, invalidate old producers. */
void im_bt_audio_source_configure(uint32_t sample_rate_hz);
/** Host-only: discard the session; clear_format also forgets the sample rate. */
void im_bt_audio_source_reset(bool clear_format);
/** Worker: start a fresh file after the old A2DP stream has stopped. */
error_code_t im_bt_audio_source_begin(uint32_t *generation_out);
/** Copy whole stereo frames; BUSY means no data was copied. Never blocks. */
error_code_t im_bt_audio_source_write(uint32_t generation, const int16_t *pcm, uint32_t frames);
error_code_t im_bt_audio_source_eos(uint32_t generation);
error_code_t im_bt_audio_source_status_get(im_bt_audio_source_status_t *status_out);
/** Host-only: obtain one SBC input block; pad the final partial block at EOF. */
error_code_t im_bt_audio_source_read(int16_t *pcm_out, uint32_t frames);

#ifdef __cplusplus
}
#endif
#endif /* IM_BT_AUDIO_SOURCE_H */
