/**
 * @file url_audio_service.c
 * @brief Manage URL playback requests, audio interruptions, and playback state.
 */

#include <stdlib.h>
#include <string.h>

#include "url_audio_service.h"
#include "internal/url_audio_common.h"
#include "internal/url_audio_pipeline.h"
#include "internal/url_audio_player_sink.h"
#include "internal/url_audio_transport_http.h"

struct url_audio_service {
    bool eos_sent; /**< True after signaling end of stream to the player; false before that. */
    uint32_t block_mask; /**< Active @ref url_audio_block_reason_t flags; zero means no block reasons. */
    char pending_url[URL_AUDIO_HTTP_URL_MAX_LEN];
    char current_url[URL_AUDIO_HTTP_URL_MAX_LEN];
    url_audio_service_state_t state;
    url_audio_interrupt_policy_t interrupt_policy;

    SemaphoreHandle_t lock;
    url_audio_http_client_t client_data;
    url_audio_http_client_if_t default_client_if;
    url_audio_http_client_if_t *http_client;
    url_audio_player_sink_t sink;
    url_audio_pipeline_t pipeline;
};

static void url_audio_service_refresh_locked(url_audio_service_t *service)
{
    url_audio_pipeline_state_t pipeline_state;

    if (service == NULL) {
        return;
    }

    pipeline_state = url_audio_pipeline_get_state(&service->pipeline);
    if (pipeline_state == URL_AUDIO_PIPELINE_ERROR) {
        service->state = URL_AUDIO_SERVICE_ERROR;
        return;
    }

    if (pipeline_state == URL_AUDIO_PIPELINE_FINISHED) {
        if (!service->eos_sent) {
            url_audio_player_sink_set_eos(&service->sink);
            service->eos_sent = true;
        }
        if (service->state == URL_AUDIO_SERVICE_RUNNING ||
            service->state == URL_AUDIO_SERVICE_PAUSED) {
            service->state = URL_AUDIO_SERVICE_FINISHED;
        }
    }
}

static int url_audio_service_start_locked(url_audio_service_t *service, const char *url)
{
    if (service == NULL || url == NULL || url[0] == '\0') {
        return -1;
    }

    url_audio_pipeline_stop(&service->pipeline);
    url_audio_player_sink_stop(&service->sink, false);
    service->eos_sent = false;

    /* Open the player stream before starting the download tasks. */
    if (url_audio_player_sink_start(&service->sink) != 0) {
        service->state = URL_AUDIO_SERVICE_ERROR;
        return -1;
    }

    if (url_audio_pipeline_start(&service->pipeline,
                                 url,
                                 url_audio_player_sink_mp3_callback,
                                 &service->sink) != 0) {
        service->state = URL_AUDIO_SERVICE_ERROR;
        return -1;
    }

    strncpy(service->current_url, url, sizeof(service->current_url) - 1);
    service->current_url[sizeof(service->current_url) - 1] = '\0';
    service->pending_url[0] = '\0';
    service->state = URL_AUDIO_SERVICE_RUNNING;
    return 0;
}

static int url_audio_service_try_start_pending_locked(url_audio_service_t *service)
{
    if (service == NULL) {
        return -1;
    }
    if (service->block_mask != 0u || service->pending_url[0] == '\0') {
        if (service->pending_url[0] != '\0' && service->block_mask != 0u) {
            service->state = URL_AUDIO_SERVICE_WAIT_START;
        }
        return 0;
    }

    return url_audio_service_start_locked(service, service->pending_url);
}

void url_audio_service_fill_default_cfg(url_audio_service_cfg_t *cfg)
{
    if (cfg == NULL) {
        return;
    }

    memset(cfg, 0, sizeof(*cfg));
    cfg->ringbuf_size = URL_AUDIO_RINGBUF_SIZE;
    cfg->write_timeout_ms = URL_AUDIO_RINGBUF_WRITE_TIMEOUT_MS;
    cfg->player.name = URL_AUDIO_SERVICE_NAME;
    cfg->player.priority = IM_AF_PLAYER_PRI_NORMAL;
    cfg->player.handle = IM_AF_PLAYER_INVALID_HANDLE;
    cfg->player.external_handle = false;
}

url_audio_service_t *url_audio_service_create(const url_audio_service_cfg_t *cfg)
{
    url_audio_service_t *service;
    url_audio_service_cfg_t local_cfg;
    url_audio_pipeline_cfg_t pipeline_cfg;
    url_audio_player_sink_cfg_t sink_cfg;

    if (cfg == NULL) {
        url_audio_service_fill_default_cfg(&local_cfg);
        cfg = &local_cfg;
    }

    if ((cfg->player.handle == IM_AF_PLAYER_INVALID_HANDLE && cfg->player.external_handle) ||
        (cfg->player.handle != IM_AF_PLAYER_INVALID_HANDLE && !cfg->player.external_handle)) {
        URL_AUDIO_LOG_E("invalid player cfg: handle=%d external=%d",
                        (int)cfg->player.handle,
                        cfg->player.external_handle ? 1 : 0);
        return NULL;
    }

    service = calloc(1, sizeof(*service));
    if (service == NULL) {
        return NULL;
    }

    service->lock = xSemaphoreCreateMutex();
    if (service->lock == NULL) {
        free(service);
        return NULL;
    }

    url_audio_http_client_init(&service->client_data);
    url_audio_http_client_bind_default(&service->client_data,
                                       &service->default_client_if);
    service->http_client = cfg->http_client ? cfg->http_client : &service->default_client_if;

    memset(&sink_cfg, 0, sizeof(sink_cfg));
    sink_cfg.handle = cfg->player.handle;
    sink_cfg.name = (cfg->player.name != NULL) ? cfg->player.name : URL_AUDIO_SERVICE_NAME;
    sink_cfg.priority = cfg->player.priority;
    sink_cfg.write_timeout_ms = cfg->write_timeout_ms;
    sink_cfg.external_handle = cfg->player.external_handle;
    url_audio_player_sink_init(&service->sink, &sink_cfg);

    url_audio_pipeline_fill_default_cfg(&pipeline_cfg);
    if (cfg->ringbuf_size != 0u) {
        pipeline_cfg.ringbuf_size = cfg->ringbuf_size;
    }
    if (cfg->write_timeout_ms != 0u) {
        pipeline_cfg.write_timeout_ms = cfg->write_timeout_ms;
    }
    if (url_audio_pipeline_init(&service->pipeline, &pipeline_cfg) != 0) {
        url_audio_player_sink_deinit(&service->sink, false);
        vSemaphoreDelete(service->lock);
        free(service);
        return NULL;
    }

    url_audio_pipeline_set_http_client(&service->pipeline, service->http_client);
    service->interrupt_policy = URL_AUDIO_INTERRUPT_STOP;
    service->state = URL_AUDIO_SERVICE_IDLE;
    return service;
}

void url_audio_service_destroy(url_audio_service_t *service)
{
    if (service == NULL) {
        return;
    }

    if (service->lock && xSemaphoreTake(service->lock, portMAX_DELAY) == pdTRUE) {
        url_audio_pipeline_stop(&service->pipeline);
        url_audio_player_sink_stop(&service->sink, true);
        service->pending_url[0] = '\0';
        service->current_url[0] = '\0';
        xSemaphoreGive(service->lock);
    }

    url_audio_pipeline_deinit(&service->pipeline);
    url_audio_player_sink_deinit(&service->sink, false);
    if (service->lock) {
        vSemaphoreDelete(service->lock);
    }
    free(service);
}

int url_audio_service_submit(url_audio_service_t *service,
                             const url_audio_service_request_t *request)
{
    int ret = 0;

    if (service == NULL || request == NULL || request->url == NULL || request->url[0] == '\0') {
        return -1;
    }
    if (xSemaphoreTake(service->lock, portMAX_DELAY) != pdTRUE) {
        return -1;
    }

    url_audio_service_refresh_locked(service);
    strncpy(service->pending_url, request->url, sizeof(service->pending_url) - 1);
    service->pending_url[sizeof(service->pending_url) - 1] = '\0';
    service->interrupt_policy = request->interrupt_policy;

    if (service->block_mask != 0u) {
        service->state = URL_AUDIO_SERVICE_WAIT_START;
        URL_AUDIO_LOG_I("URL queued while blocked: %s", service->pending_url);
    } else {
        ret = url_audio_service_start_locked(service, service->pending_url);
        if (ret == 0) {
            URL_AUDIO_LOG_I("URL playback started: %s", service->current_url);
        }
    }

    xSemaphoreGive(service->lock);
    return ret;
}

int url_audio_service_pause(url_audio_service_t *service)
{
    int ret = -1;

    if (service == NULL) {
        return -1;
    }
    if (xSemaphoreTake(service->lock, portMAX_DELAY) != pdTRUE) {
        return -1;
    }

    url_audio_service_refresh_locked(service);
    if (service->state == URL_AUDIO_SERVICE_RUNNING) {
        ret = url_audio_pipeline_pause(&service->pipeline);
        if (ret == 0) {
            ret = url_audio_player_sink_pause(&service->sink);
        }
        if (ret == 0) {
            service->state = URL_AUDIO_SERVICE_PAUSED;
        }
    }

    xSemaphoreGive(service->lock);
    return ret;
}

int url_audio_service_resume(url_audio_service_t *service)
{
    int ret = -1;

    if (service == NULL) {
        return -1;
    }
    if (xSemaphoreTake(service->lock, portMAX_DELAY) != pdTRUE) {
        return -1;
    }

    url_audio_service_refresh_locked(service);
    if (service->state == URL_AUDIO_SERVICE_PAUSED) {
        ret = url_audio_pipeline_resume(&service->pipeline);
        if (ret == 0) {
            ret = url_audio_player_sink_resume(&service->sink);
        }
        if (ret == 0) {
            service->state = URL_AUDIO_SERVICE_RUNNING;
        }
    }

    xSemaphoreGive(service->lock);
    return ret;
}

int url_audio_service_stop(url_audio_service_t *service)
{
    if (service == NULL) {
        return -1;
    }
    if (xSemaphoreTake(service->lock, portMAX_DELAY) != pdTRUE) {
        return -1;
    }

    url_audio_pipeline_stop(&service->pipeline);
    url_audio_player_sink_stop(&service->sink, false);
    service->pending_url[0] = '\0';
    service->current_url[0] = '\0';
    service->eos_sent = false;
    service->state = URL_AUDIO_SERVICE_STOPPED;
    xSemaphoreGive(service->lock);
    return 0;
}

int url_audio_service_interrupt(url_audio_service_t *service)
{
    int ret = 0;

    if (service == NULL) {
        return -1;
    }
    if (xSemaphoreTake(service->lock, portMAX_DELAY) != pdTRUE) {
        return -1;
    }

    url_audio_service_refresh_locked(service);
    if (service->state == URL_AUDIO_SERVICE_RUNNING) {
        if (service->interrupt_policy == URL_AUDIO_INTERRUPT_PAUSE) {
            ret = url_audio_pipeline_pause(&service->pipeline);
            if (ret == 0) {
                ret = url_audio_player_sink_pause(&service->sink);
            }
            if (ret == 0) {
                service->state = URL_AUDIO_SERVICE_PAUSED;
            }
        } else {
            url_audio_pipeline_stop(&service->pipeline);
            url_audio_player_sink_stop(&service->sink, false);
            service->current_url[0] = '\0';
            service->state = URL_AUDIO_SERVICE_STOPPED;
        }
    }

    xSemaphoreGive(service->lock);
    return ret;
}

int url_audio_service_block(url_audio_service_t *service, uint32_t reason_mask)
{
    if (service == NULL) {
        return -1;
    }
    if (xSemaphoreTake(service->lock, portMAX_DELAY) != pdTRUE) {
        return -1;
    }

    url_audio_service_refresh_locked(service);
    service->block_mask |= reason_mask;
    if (service->pending_url[0] != '\0' && service->state != URL_AUDIO_SERVICE_RUNNING &&
        service->state != URL_AUDIO_SERVICE_PAUSED) {
        service->state = URL_AUDIO_SERVICE_WAIT_START;
    }

    xSemaphoreGive(service->lock);
    return 0;
}

int url_audio_service_unblock(url_audio_service_t *service, uint32_t reason_mask)
{
    int ret = 0;

    if (service == NULL) {
        return -1;
    }
    if (xSemaphoreTake(service->lock, portMAX_DELAY) != pdTRUE) {
        return -1;
    }

    url_audio_service_refresh_locked(service);
    service->block_mask &= ~reason_mask;
    ret = url_audio_service_try_start_pending_locked(service);

    xSemaphoreGive(service->lock);
    return ret;
}

url_audio_service_state_t url_audio_service_get_state(url_audio_service_t *service)
{
    url_audio_service_state_t state = URL_AUDIO_SERVICE_IDLE;

    if (service == NULL) {
        return URL_AUDIO_SERVICE_ERROR;
    }
    if (xSemaphoreTake(service->lock, portMAX_DELAY) != pdTRUE) {
        return URL_AUDIO_SERVICE_ERROR;
    }

    url_audio_service_refresh_locked(service);
    state = service->state;
    xSemaphoreGive(service->lock);
    return state;
}

int url_audio_service_wait_finish(url_audio_service_t *service, uint32_t timeout_ms)
{
    TickType_t start_tick;

    if (service == NULL) {
        return -1;
    }

    start_tick = xTaskGetTickCount();
    while (1) {
        url_audio_service_state_t state = url_audio_service_get_state(service);

        if (state == URL_AUDIO_SERVICE_FINISHED) {
            while (!url_audio_player_sink_is_finished(&service->sink)) {
                if (timeout_ms > 0u &&
                    (xTaskGetTickCount() - start_tick) >= pdMS_TO_TICKS(timeout_ms)) {
                    URL_AUDIO_LOG_W("URL audio wait_finish drain timeout: %u ms", timeout_ms);
                    return -2;
                }
                vTaskDelay(pdMS_TO_TICKS(20));
            }
            return 0;
        }

        if (state == URL_AUDIO_SERVICE_ERROR) {
            return -1;
        }

        if (timeout_ms > 0u &&
            (xTaskGetTickCount() - start_tick) >= pdMS_TO_TICKS(timeout_ms)) {
            return -2;
        }

        vTaskDelay(pdMS_TO_TICKS(100));
    }
}
