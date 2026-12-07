#ifndef IM_URL_AUDIO_PLAYER_SINK_H
#define IM_URL_AUDIO_PLAYER_SINK_H

#include <stdbool.h>
#include <stdint.h>

#include "im_af_player.h"

typedef struct {
    im_af_player_handle_t handle;
    const char *name;
    im_af_player_priority_t priority;
    uint32_t write_timeout_ms;
    bool external_handle;
} url_audio_player_sink_cfg_t;

typedef struct {
    bool inited;
    bool own_handle;
    bool external_handle;
    const char *name;
    im_af_player_priority_t priority;
    uint32_t write_timeout_ms;
    im_af_player_handle_t handle;
} url_audio_player_sink_t;

void url_audio_player_sink_init(url_audio_player_sink_t *sink,
                                const url_audio_player_sink_cfg_t *cfg);
void url_audio_player_sink_deinit(url_audio_player_sink_t *sink, bool stop_first);
int url_audio_player_sink_pause(url_audio_player_sink_t *sink);
int url_audio_player_sink_resume(url_audio_player_sink_t *sink);
int url_audio_player_sink_stop(url_audio_player_sink_t *sink, bool close_after_stop);
int url_audio_player_sink_set_eos(url_audio_player_sink_t *sink);
bool url_audio_player_sink_is_finished(url_audio_player_sink_t *sink);
int url_audio_player_sink_start(url_audio_player_sink_t *sink);
int url_audio_player_sink_mp3_callback(const uint8_t *data,
                                       size_t bytes,
                                       void *user_data);

#endif
