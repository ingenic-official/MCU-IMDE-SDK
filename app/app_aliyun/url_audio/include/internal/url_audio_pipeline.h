#ifndef IM_URL_AUDIO_PIPELINE_H
#define IM_URL_AUDIO_PIPELINE_H

#include <stdbool.h>
#include <stdint.h>

#include "internal/url_audio_ringbuf.h"
#include "internal/url_audio_transport_http.h"

typedef int (*url_audio_pipeline_data_cb)(const uint8_t *data,
                                           size_t bytes,
                                           void *user_data);

typedef enum {
    URL_AUDIO_PIPELINE_IDLE = 0,
    URL_AUDIO_PIPELINE_CONNECTING,
    URL_AUDIO_PIPELINE_DOWNLOADING,
    URL_AUDIO_PIPELINE_PAUSED,
    URL_AUDIO_PIPELINE_ERROR,
    URL_AUDIO_PIPELINE_FINISHED,
} url_audio_pipeline_state_t;

typedef struct {
    uint32_t downloaded_bytes;
    uint32_t submitted_bytes;
} url_audio_pipeline_stats_t;

typedef struct {
    uint32_t ringbuf_size;
    uint32_t write_timeout_ms;
} url_audio_pipeline_cfg_t;

typedef struct {
    url_audio_pipeline_cfg_t cfg;
    url_audio_ringbuf_t ringbuf;
    volatile url_audio_pipeline_state_t state;
    volatile bool running;
    volatile bool paused;
    volatile bool download_finished;

    uint32_t total_downloaded;
    uint32_t total_submitted;

    url_audio_http_client_if_t *http_client;
    url_audio_pipeline_data_cb data_cb;
    void *data_user_data;

    TaskHandle_t http_task;
    TaskHandle_t submit_task;
    char *url;
} url_audio_pipeline_t;

void url_audio_pipeline_fill_default_cfg(url_audio_pipeline_cfg_t *cfg);
int url_audio_pipeline_init(url_audio_pipeline_t *pipeline,
                            const url_audio_pipeline_cfg_t *cfg);
void url_audio_pipeline_set_http_client(url_audio_pipeline_t *pipeline,
                                        url_audio_http_client_if_t *client);
int url_audio_pipeline_start(url_audio_pipeline_t *pipeline,
                             const char *url,
                             url_audio_pipeline_data_cb data_cb,
                             void *data_user_data);
void url_audio_pipeline_stop(url_audio_pipeline_t *pipeline);
int url_audio_pipeline_pause(url_audio_pipeline_t *pipeline);
int url_audio_pipeline_resume(url_audio_pipeline_t *pipeline);
url_audio_pipeline_state_t url_audio_pipeline_get_state(const url_audio_pipeline_t *pipeline);
void url_audio_pipeline_get_stats(const url_audio_pipeline_t *pipeline,
                                  url_audio_pipeline_stats_t *stats);
void url_audio_pipeline_deinit(url_audio_pipeline_t *pipeline);

#endif
