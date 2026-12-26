/**
 * @file url_audio_pipeline.c
 * @brief Buffer downloaded MP3 data and submit it to the playback sink.
 */

#include <stdlib.h>
#include <string.h>

#include "internal/url_audio_pipeline.h"

static void url_audio_pipeline_free_url(url_audio_pipeline_t *pipeline)
{
    if (pipeline && pipeline->url) {
        free(pipeline->url);
        pipeline->url = NULL;
    }
}

static void url_audio_pipeline_mark_error(url_audio_pipeline_t *pipeline, const char *reason)
{
    if (reason) {
        URL_AUDIO_LOG_E("%s", reason);
    }
    pipeline->state = URL_AUDIO_PIPELINE_ERROR;
    pipeline->running = false;
    pipeline->paused = false;
}

static void url_audio_pipeline_download_task(void *arg)
{
    url_audio_pipeline_t *pipeline = (url_audio_pipeline_t *)arg;
    uint8_t *buffer = NULL;
    TaskHandle_t self = xTaskGetCurrentTaskHandle();
    int ret;
    int content_length = -1;

    if (pipeline == NULL || pipeline->http_client == NULL ||
        pipeline->http_client->open_fn == NULL ||
        pipeline->http_client->read_fn == NULL ||
        pipeline->url == NULL) {
        url_audio_pipeline_mark_error(pipeline, "HTTP client not configured");
        goto exit;
    }

    URL_AUDIO_LOG_I("connecting to: %s", pipeline->url);
    pipeline->state = URL_AUDIO_PIPELINE_CONNECTING;

    ret = pipeline->http_client->open_fn(pipeline->http_client->handle, pipeline->url);
    if (ret < 0) {
        URL_AUDIO_LOG_E("open stream failed: %d", ret);
        url_audio_pipeline_mark_error(pipeline, NULL);
        goto exit;
    }

    if (pipeline->http_client->get_content_length_fn) {
        content_length = pipeline->http_client->get_content_length_fn(pipeline->http_client->handle);
    }
    URL_AUDIO_LOG_I("content-length: %d", content_length);

    pipeline->state = URL_AUDIO_PIPELINE_DOWNLOADING;
    buffer = malloc(URL_AUDIO_HTTP_READ_SIZE);
    if (buffer == NULL) {
        url_audio_pipeline_mark_error(pipeline, "alloc download buffer failed");
        goto exit;
    }

    while (pipeline->running) {
        int read_len;

        if (pipeline->paused) {
            vTaskDelay(pdMS_TO_TICKS(URL_AUDIO_RINGBUF_WAIT_SLICE_MS));
            continue;
        }

        read_len = pipeline->http_client->read_fn(pipeline->http_client->handle,
                                                  buffer,
                                                  URL_AUDIO_HTTP_READ_SIZE);
        if (read_len < 0) {
            URL_AUDIO_LOG_E("stream read failed: %d", read_len);
            url_audio_pipeline_mark_error(pipeline, NULL);
            break;
        }
        if (read_len == 0) {
            URL_AUDIO_LOG_I("download complete");
            pipeline->download_finished = true;
            break;
        }

        if (!url_audio_ringbuf_write_wait(&pipeline->ringbuf,
                                          buffer,
                                          (size_t)read_len,
                                          pdMS_TO_TICKS(pipeline->cfg.write_timeout_ms),
                                          &pipeline->running)) {
            if (!pipeline->running) {
                break;
            }
            URL_AUDIO_LOG_W("ring buffer write timeout, drop %d bytes", read_len);
            continue;
        }

        pipeline->total_downloaded += (uint32_t)read_len;
        if ((pipeline->total_downloaded % (50 * 1024U)) < URL_AUDIO_HTTP_READ_SIZE) {
            URL_AUDIO_LOG_I("downloaded: %u KB", pipeline->total_downloaded / 1024U);
        }
    }

exit:
    if (buffer) {
        free(buffer);
    }
    if (pipeline && pipeline->http_client && pipeline->http_client->close_fn) {
        pipeline->http_client->close_fn(pipeline->http_client->handle);
    }
    if (pipeline) {
        pipeline->download_finished = true;
        url_audio_pipeline_free_url(pipeline);
        if (pipeline->http_task == self) {
            pipeline->http_task = NULL;
        }
    }

    URL_AUDIO_LOG_I("HTTP task exit");
    vTaskDelete(NULL);
}

static void url_audio_pipeline_submit_task(void *arg)
{
    url_audio_pipeline_t *pipeline = (url_audio_pipeline_t *)arg;
    TaskHandle_t self = xTaskGetCurrentTaskHandle();
    uint8_t *buffer = NULL;
    size_t read_bytes;
    int ret;

    if (pipeline == NULL) {
        vTaskDelete(NULL);
        return;
    }

    buffer = (uint8_t *)malloc(URL_AUDIO_HTTP_READ_SIZE);
    if (buffer == NULL) {
        url_audio_pipeline_mark_error(pipeline, "alloc MP3 submit buffer failed");
        goto exit;
    }

    URL_AUDIO_LOG_I("MP3 submit task started");
    while (pipeline->running || !pipeline->download_finished ||
           url_audio_ringbuf_used_size(&pipeline->ringbuf) != 0u) {
        if (pipeline->paused) {
            vTaskDelay(pdMS_TO_TICKS(URL_AUDIO_RINGBUF_WAIT_SLICE_MS));
            continue;
        }
        read_bytes = url_audio_ringbuf_read_wait(
            &pipeline->ringbuf, buffer, URL_AUDIO_HTTP_READ_SIZE,
            pdMS_TO_TICKS(URL_AUDIO_RINGBUF_READ_TIMEOUT_MS),
            &pipeline->running, &pipeline->download_finished);
        if (read_bytes == 0u) {
            if (!pipeline->running || pipeline->download_finished) {
                break;
            }
            continue;
        }
        ret = pipeline->data_cb(buffer, read_bytes, pipeline->data_user_data);
        if (ret != 0) {
            url_audio_pipeline_mark_error(pipeline, "MP3 submit failed");
            break;
        }
        pipeline->total_submitted += (uint32_t)read_bytes;
    }

    if (pipeline->state != URL_AUDIO_PIPELINE_ERROR && pipeline->running) {
        pipeline->state = URL_AUDIO_PIPELINE_FINISHED;
        pipeline->running = false;
        pipeline->paused = false;
    }

exit:
    free(buffer);
    if (pipeline->submit_task == self) {
        pipeline->submit_task = NULL;
    }

    URL_AUDIO_LOG_I("MP3 submit finished, total submitted: %u KB",
                    pipeline->total_submitted / 1024U);
    vTaskDelete(NULL);
}

void url_audio_pipeline_fill_default_cfg(url_audio_pipeline_cfg_t *cfg)
{
    if (cfg == NULL) {
        return;
    }

    memset(cfg, 0, sizeof(*cfg));
    cfg->ringbuf_size = URL_AUDIO_RINGBUF_SIZE;
    cfg->write_timeout_ms = URL_AUDIO_RINGBUF_WRITE_TIMEOUT_MS;
}

int url_audio_pipeline_init(url_audio_pipeline_t *pipeline,
                            const url_audio_pipeline_cfg_t *cfg)
{
    url_audio_pipeline_cfg_t local_cfg;

    if (pipeline == NULL) {
        return -1;
    }

    memset(pipeline, 0, sizeof(*pipeline));
    if (cfg == NULL) {
        url_audio_pipeline_fill_default_cfg(&local_cfg);
        cfg = &local_cfg;
    }
    pipeline->cfg = *cfg;
    if (pipeline->cfg.ringbuf_size == 0) {
        pipeline->cfg.ringbuf_size = URL_AUDIO_RINGBUF_SIZE;
    }
    if (pipeline->cfg.write_timeout_ms == 0) {
        pipeline->cfg.write_timeout_ms = URL_AUDIO_RINGBUF_WRITE_TIMEOUT_MS;
    }

    if (!url_audio_ringbuf_init(&pipeline->ringbuf, pipeline->cfg.ringbuf_size)) {
        return -1;
    }

    pipeline->state = URL_AUDIO_PIPELINE_IDLE;
    return 0;
}

void url_audio_pipeline_set_http_client(url_audio_pipeline_t *pipeline,
                                        url_audio_http_client_if_t *client)
{
    if (pipeline == NULL) {
        return;
    }

    pipeline->http_client = client;
}

int url_audio_pipeline_start(url_audio_pipeline_t *pipeline,
                             const char *url,
                             url_audio_pipeline_data_cb data_cb,
                             void *data_user_data)
{
    BaseType_t ret;

    if (pipeline == NULL || url == NULL || data_cb == NULL) {
        URL_AUDIO_LOG_E("invalid pipeline start param");
        return -1;
    }
    if (pipeline->running) {
        URL_AUDIO_LOG_W("pipeline already running");
        return -1;
    }
    if (pipeline->http_client == NULL) {
        URL_AUDIO_LOG_E("pipeline HTTP client not set");
        return -1;
    }

    url_audio_pipeline_free_url(pipeline);
    pipeline->url = malloc(strlen(url) + 1);
    if (pipeline->url == NULL) {
        URL_AUDIO_LOG_E("alloc URL buffer failed");
        return -1;
    }
    strcpy(pipeline->url, url);

    url_audio_ringbuf_reset(&pipeline->ringbuf);
    pipeline->data_cb = data_cb;
    pipeline->data_user_data = data_user_data;
    pipeline->total_downloaded = 0;
    pipeline->total_submitted = 0;
    pipeline->state = URL_AUDIO_PIPELINE_IDLE;
    pipeline->running = true;
    pipeline->paused = false;
    pipeline->download_finished = false;

    ret = xTaskCreate(url_audio_pipeline_submit_task,
                      "url_mp3_submit",
                      URL_AUDIO_TASK_STACK_WORDS(URL_AUDIO_TASK_STACK_SUBMIT),
                      pipeline,
                      URL_AUDIO_TASK_PRIORITY_SUBMIT,
                      &pipeline->submit_task);
    if (ret != pdPASS) {
        URL_AUDIO_LOG_E("create MP3 submit task failed");
        pipeline->running = false;
        pipeline->state = URL_AUDIO_PIPELINE_IDLE;
        url_audio_pipeline_free_url(pipeline);
        return -1;
    }

    ret = xTaskCreate(url_audio_pipeline_download_task,
                      "url_http_dl",
                      URL_AUDIO_TASK_STACK_WORDS(URL_AUDIO_TASK_STACK_HTTP),
                      pipeline,
                      URL_AUDIO_TASK_PRIORITY_HTTP,
                      &pipeline->http_task);
    if (ret != pdPASS) {
        TickType_t start_tick;

        URL_AUDIO_LOG_E("create HTTP task failed");
        pipeline->running = false;
        pipeline->state = URL_AUDIO_PIPELINE_IDLE;
        url_audio_pipeline_free_url(pipeline);

        start_tick = xTaskGetTickCount();
        while (pipeline->submit_task != NULL &&
               (xTaskGetTickCount() - start_tick) < pdMS_TO_TICKS(URL_AUDIO_TASK_STOP_WAIT_MS)) {
            vTaskDelay(pdMS_TO_TICKS(URL_AUDIO_RINGBUF_WAIT_SLICE_MS));
        }
        return -1;
    }

    URL_AUDIO_LOG_I("URL audio pipeline started");
    return 0;
}

void url_audio_pipeline_stop(url_audio_pipeline_t *pipeline)
{
    if (pipeline == NULL) {
        return;
    }

    pipeline->running = false;
    pipeline->paused = false;
    if (pipeline->state != URL_AUDIO_PIPELINE_ERROR &&
        pipeline->state != URL_AUDIO_PIPELINE_FINISHED) {
        pipeline->state = URL_AUDIO_PIPELINE_IDLE;
    }
}

int url_audio_pipeline_pause(url_audio_pipeline_t *pipeline)
{
    if (pipeline == NULL || !pipeline->running) {
        return -1;
    }

    pipeline->paused = true;
    pipeline->state = URL_AUDIO_PIPELINE_PAUSED;
    return 0;
}

int url_audio_pipeline_resume(url_audio_pipeline_t *pipeline)
{
    if (pipeline == NULL || !pipeline->running) {
        return -1;
    }

    pipeline->paused = false;
    if (pipeline->state == URL_AUDIO_PIPELINE_PAUSED) {
        pipeline->state = URL_AUDIO_PIPELINE_DOWNLOADING;
    }
    return 0;
}

url_audio_pipeline_state_t url_audio_pipeline_get_state(const url_audio_pipeline_t *pipeline)
{
    if (pipeline == NULL) {
        return URL_AUDIO_PIPELINE_ERROR;
    }

    return pipeline->state;
}

void url_audio_pipeline_get_stats(const url_audio_pipeline_t *pipeline,
                                  url_audio_pipeline_stats_t *stats)
{
    if (pipeline == NULL || stats == NULL) {
        return;
    }

    stats->downloaded_bytes = pipeline->total_downloaded;
    stats->submitted_bytes = pipeline->total_submitted;
}

void url_audio_pipeline_deinit(url_audio_pipeline_t *pipeline)
{
    TickType_t start_tick;

    if (pipeline == NULL) {
        return;
    }

    url_audio_pipeline_stop(pipeline);
    start_tick = xTaskGetTickCount();
    while ((pipeline->http_task != NULL || pipeline->submit_task != NULL) &&
           (xTaskGetTickCount() - start_tick) < pdMS_TO_TICKS(URL_AUDIO_TASK_STOP_WAIT_MS)) {
        vTaskDelay(pdMS_TO_TICKS(URL_AUDIO_RINGBUF_WAIT_SLICE_MS));
    }

    if (pipeline->http_task != NULL || pipeline->submit_task != NULL) {
        URL_AUDIO_LOG_W("pipeline tasks still running during deinit, skip resource release");
        return;
    }

    url_audio_pipeline_free_url(pipeline);
    url_audio_ringbuf_deinit(&pipeline->ringbuf);
    pipeline->http_client = NULL;
    pipeline->data_cb = NULL;
    pipeline->data_user_data = NULL;
    pipeline->state = URL_AUDIO_PIPELINE_IDLE;
}
