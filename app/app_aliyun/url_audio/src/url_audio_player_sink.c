/**
 * @file url_audio_player_sink.c
 * @brief Manage player streams and write downloaded MP3 data to them.
 */

#include <string.h>

#include "internal/url_audio_common.h"
#include "internal/url_audio_player_sink.h"

int url_audio_player_sink_start(url_audio_player_sink_t *sink)
{
    im_af_player_stream_cfg_t stream_cfg;
    im_af_player_task_cfg_t task_cfg;
    int ret;

    if (sink == NULL) {
        return -1;
    }

    if (!im_af_player_is_initialized()) {
        URL_AUDIO_LOG_E("imaf player is not initialized");
        return -1;
    }

    if (sink->handle != IM_AF_PLAYER_INVALID_HANDLE) {
        if (sink->external_handle) {
            sink->inited = true;
        }
        return 0;
    }

    im_af_player_stream_cfg_set_default(&stream_cfg);
    stream_cfg.stream_type = IM_AF_PLAYER_STREAM_TYPE_MP3;
    stream_cfg.input_buffer_bytes = URL_AUDIO_RINGBUF_SIZE;

    memset(&task_cfg, 0, sizeof(task_cfg));
    task_cfg.name = sink->name;
    task_cfg.pri = sink->priority;
    task_cfg.auto_start = true;
    task_cfg.auto_close = false;
    ret = im_af_player_open_stream(&stream_cfg, &task_cfg, &sink->handle);
    if (ret != IM_AF_OK) {
        URL_AUDIO_LOG_E("open audio player stream failed: %d", ret);
        sink->handle = IM_AF_PLAYER_INVALID_HANDLE;
        return -1;
    }

    sink->inited = true;
    sink->own_handle = true;
    sink->external_handle = false;
    return 0;
}

void url_audio_player_sink_init(url_audio_player_sink_t *sink,
                                const url_audio_player_sink_cfg_t *cfg)
{
    if (sink == NULL) {
        return;
    }

    memset(sink, 0, sizeof(*sink));
    sink->handle = IM_AF_PLAYER_INVALID_HANDLE;
    sink->name = URL_AUDIO_SERVICE_NAME;
    sink->priority = IM_AF_PLAYER_PRI_NORMAL;
    sink->write_timeout_ms = URL_AUDIO_RINGBUF_WRITE_TIMEOUT_MS;
    sink->external_handle = false;
    sink->own_handle = false;

    if (cfg != NULL) {
        sink->handle = cfg->handle;
        if (cfg->name != NULL) {
            sink->name = cfg->name;
        }
        sink->priority = cfg->priority;
        if (cfg->write_timeout_ms != 0u) {
            sink->write_timeout_ms = cfg->write_timeout_ms;
        }
        sink->external_handle = cfg->external_handle;
    }
    sink->inited = sink->handle != IM_AF_PLAYER_INVALID_HANDLE;
}

void url_audio_player_sink_deinit(url_audio_player_sink_t *sink, bool stop_first)
{
    if (sink == NULL) {
        return;
    }

    if (sink->handle != IM_AF_PLAYER_INVALID_HANDLE) {
        if (stop_first) {
            im_af_player_stop(sink->handle);
        }
        if (sink->own_handle) {
            im_af_player_close(sink->handle);
        }
    }

    sink->inited = false;
    sink->own_handle = false;
    sink->external_handle = false;
    sink->handle = IM_AF_PLAYER_INVALID_HANDLE;
}

int url_audio_player_sink_pause(url_audio_player_sink_t *sink)
{
    if (sink == NULL || sink->handle == IM_AF_PLAYER_INVALID_HANDLE) {
        return -1;
    }

    return im_af_player_pause(sink->handle);
}

int url_audio_player_sink_resume(url_audio_player_sink_t *sink)
{
    if (sink == NULL || sink->handle == IM_AF_PLAYER_INVALID_HANDLE) {
        return -1;
    }

    return im_af_player_resume(sink->handle);
}

int url_audio_player_sink_stop(url_audio_player_sink_t *sink, bool close_after_stop)
{
    (void)close_after_stop;

    if (sink == NULL || sink->handle == IM_AF_PLAYER_INVALID_HANDLE) {
        return 0;
    }

    im_af_player_stop(sink->handle);
    /* A stopped stream cannot restart. Release an owned stream so the next
     * playback request can open a new one. */
    if (sink->own_handle) {
        im_af_player_close(sink->handle);
        sink->handle = IM_AF_PLAYER_INVALID_HANDLE;
        sink->inited = false;
        sink->own_handle = false;
        sink->external_handle = false;
    }
    return 0;
}

int url_audio_player_sink_set_eos(url_audio_player_sink_t *sink)
{
    if (sink == NULL || sink->handle == IM_AF_PLAYER_INVALID_HANDLE) {
        return -1;
    }

    return im_af_player_set_eos(sink->handle);
}

bool url_audio_player_sink_is_finished(url_audio_player_sink_t *sink)
{
    im_af_player_task_state_t state;

    if (sink == NULL) {
        return false;
    }
    if (sink->handle == IM_AF_PLAYER_INVALID_HANDLE) {
        return true;
    }

    if (im_af_player_get_state(sink->handle, &state) != IM_AF_OK) {
        return false;
    }

    return state == IM_AF_PLAYER_COMPLETED;
}

int url_audio_player_sink_mp3_callback(const uint8_t *data,
                                       size_t bytes,
                                       void *user_data)
{
    url_audio_player_sink_t *sink = (url_audio_player_sink_t *)user_data;

    if (sink == NULL || data == NULL || bytes == 0u || bytes > UINT32_MAX) {
        return -1;
    }

    if (url_audio_player_sink_start(sink) != 0) {
        return -1;
    }

    if (im_af_player_write(sink->handle, data, (uint32_t)bytes,
                           sink->write_timeout_ms) != (int)bytes) {
        URL_AUDIO_LOG_E("player sink MP3 write failed, bytes=%u", (unsigned int)bytes);
        return -1;
    }

    return 0;
}
