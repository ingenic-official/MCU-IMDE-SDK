/**
 * @file im_bt_source_file.h
 * @brief Asynchronous WAV/MP3/PCM file playback to the active A2DP Source peer.
 */
#ifndef IM_BT_SOURCE_FILE_H
#define IM_BT_SOURCE_FILE_H

#include "im_bt.h"

#ifdef __cplusplus
extern "C" {
#endif

#define IM_BT_SOURCE_PATH_MAX 256U

typedef enum {
    IM_BT_SOURCE_FILE_IDLE,
    IM_BT_SOURCE_FILE_LOADING,
    IM_BT_SOURCE_FILE_PLAYING,
    IM_BT_SOURCE_FILE_PAUSED,
    IM_BT_SOURCE_FILE_DRAINING,
    IM_BT_SOURCE_FILE_COMPLETE,
    IM_BT_SOURCE_FILE_ERROR,
} im_bt_source_file_state_t;

typedef struct {
    im_bt_source_file_state_t state;
    error_code_t last_error;
    uint32_t sample_rate_hz;
    char path[IM_BT_SOURCE_PATH_MAX];
} im_bt_source_file_status_t;

typedef struct {
    uint32_t sample_rate_hz;
    uint8_t channels;
} im_bt_source_pcm_format_t;

/** Copy a path and enqueue playback. Requires a connected, negotiated Source.
 * WAV: PCM16 little-endian mono/stereo, 8..48 kHz. MP3 uses the IMAF decoder.
 * Raw .pcm uses S16LE, 16 kHz mono by default; use play_pcm_file to override.
 * Only /data, /fs and /mscblk1p0 paths are accepted. A new request replaces
 * the file that is playing: the current stream is cancelled and this one
 * starts once the worker has released it. */
error_code_t im_bt_service_source_play_file(const char *path);
error_code_t im_bt_service_source_play_pcm_file(const char *path,
                                                const im_bt_source_pcm_format_t *format);
/** Non-blocking cancellation; the file worker stops A2DP and closes its file. */
error_code_t im_bt_service_source_stop(void);
/** Non-blocking pause/resume request, executed by the file worker. */
error_code_t im_bt_service_source_pause(bool pause);
error_code_t im_bt_service_source_file_status_get(im_bt_source_file_status_t *status_out);

#ifdef __cplusplus
}
#endif
#endif /* IM_BT_SOURCE_FILE_H */
