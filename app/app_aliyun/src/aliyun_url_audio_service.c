#include <string.h>

#include "aliyun_url_audio_service.h"
#include "url_audio_service.h"
#include "internal/url_audio_common.h"

/** @brief URL audio adapter context for the Aliyun application layer. */
typedef struct {
    bool inited;
    url_audio_service_t *service;
    aliyun_url_audio_interrupt_policy_t policy;
} aliyun_url_audio_service_ctx_t;

static aliyun_url_audio_service_ctx_t g_url_audio_service;

static url_audio_interrupt_policy_t aliyun_url_audio_map_policy(
    aliyun_url_audio_interrupt_policy_t policy)
{
    return (policy == ALIYUN_URL_AUDIO_INTERRUPT_PAUSE)
               ? URL_AUDIO_INTERRUPT_PAUSE
               : URL_AUDIO_INTERRUPT_STOP;
}

static aliyun_url_audio_state_t aliyun_url_audio_map_state(url_audio_service_state_t state)
{
    switch (state) {
        case URL_AUDIO_SERVICE_WAIT_START:
            return ALIYUN_URL_AUDIO_WAIT_TTS_DONE;
        case URL_AUDIO_SERVICE_RUNNING:
            return ALIYUN_URL_AUDIO_RUNNING;
        case URL_AUDIO_SERVICE_PAUSED:
            return ALIYUN_URL_AUDIO_PAUSED_BY_KWS;
        case URL_AUDIO_SERVICE_STOPPED:
            return ALIYUN_URL_AUDIO_STOPPED;
        case URL_AUDIO_SERVICE_FINISHED:
            return ALIYUN_URL_AUDIO_FINISHED;
        case URL_AUDIO_SERVICE_ERROR:
            return ALIYUN_URL_AUDIO_ERROR;
        case URL_AUDIO_SERVICE_IDLE:
        default:
            return ALIYUN_URL_AUDIO_IDLE;
    }
}

/* Initialize the Aliyun URL audio adapter and its default service instance. */
int aliyun_url_audio_service_init(void)
{
    url_audio_service_cfg_t cfg;

    if (g_url_audio_service.inited) {
        return 0;
    }

    memset(&g_url_audio_service, 0, sizeof(g_url_audio_service));
    url_audio_service_fill_default_cfg(&cfg);
    cfg.player.name = "aliyun_url";
    cfg.player.priority = IM_AF_PLAYER_PRI_HIGH;
    cfg.player.handle = IM_AF_PLAYER_INVALID_HANDLE;
    cfg.player.external_handle = false;
    g_url_audio_service.service = url_audio_service_create(&cfg);
    if (g_url_audio_service.service == NULL) {
        return -1;
    }

    g_url_audio_service.policy = ALIYUN_URL_AUDIO_INTERRUPT_STOP;
    g_url_audio_service.inited = true;
    URL_AUDIO_LOG_I("aliyun URL audio adapter initialized");
    return 0;
}

/* Shut down the Aliyun URL audio adapter. */
void aliyun_url_audio_service_deinit(void)
{
    if (!g_url_audio_service.inited) {
        return;
    }

    url_audio_service_destroy(g_url_audio_service.service);
    memset(&g_url_audio_service, 0, sizeof(g_url_audio_service));
}

/* Submit a new URL playback request through the adapter. */
int aliyun_url_audio_service_submit(const char *url,
                                    aliyun_url_audio_scene_t scene,
                                    aliyun_url_audio_interrupt_policy_t policy)
{
    url_audio_service_request_t request;

    (void)scene;

    if (url == NULL || url[0] == '\0') {
        return -1;
    }
    if (!g_url_audio_service.inited && aliyun_url_audio_service_init() != 0) {
        return -1;
    }

    request.url = url;
    request.interrupt_policy = aliyun_url_audio_map_policy(policy);
    g_url_audio_service.policy = policy;
    return url_audio_service_submit(g_url_audio_service.service, &request);
}

/* Defer new URL playback while dialog audio holds focus. */
int aliyun_url_audio_service_block_dialog(void)
{
    if (!g_url_audio_service.inited) {
        return 0;
    }

    return url_audio_service_block(g_url_audio_service.service, URL_AUDIO_BLOCK_FOCUS);
}

/* Clear the dialog block so queued URL playback can start. */
int aliyun_url_audio_service_unblock_dialog(void)
{
    if (!g_url_audio_service.inited) {
        return 0;
    }

    return url_audio_service_unblock(g_url_audio_service.service, URL_AUDIO_BLOCK_FOCUS);
}

/* Notify the adapter that cloud TTS has started. */
int aliyun_url_audio_service_on_tts_start(void)
{
    url_audio_service_state_t state;

    if (!g_url_audio_service.inited) {
        return 0;
    }

    state = url_audio_service_get_state(g_url_audio_service.service);
    aliyun_url_audio_service_block_dialog();
    if (state == URL_AUDIO_SERVICE_RUNNING || state == URL_AUDIO_SERVICE_PAUSED) {
        URL_AUDIO_LOG_W("TTS started while URL audio running, stop current URL playback");
        return url_audio_service_stop(g_url_audio_service.service);
    }

    return 0;
}

/* Notify the adapter that cloud TTS has ended. */
int aliyun_url_audio_service_on_tts_end(void)
{
    return aliyun_url_audio_service_unblock_dialog();
}

/* Apply the configured interruption policy on a KWS wake-up. */
int aliyun_url_audio_service_on_kws_interrupt(void)
{
    int ret;

    if (!g_url_audio_service.inited) {
        return 0;
    }

    ret = url_audio_service_interrupt(g_url_audio_service.service);
    if (ret == 0) {
        if (g_url_audio_service.policy == ALIYUN_URL_AUDIO_INTERRUPT_PAUSE) {
            URL_AUDIO_LOG_I("URL audio paused by KWS");
        } else {
            URL_AUDIO_LOG_I("URL audio stopped by KWS");
        }
    }
    return ret;
}

/* Resume URL playback after a pause-type interruption. */
int aliyun_url_audio_service_resume(void)
{
    if (!g_url_audio_service.inited) {
        return -1;
    }

    return url_audio_service_resume(g_url_audio_service.service);
}

/* Stop the current URL playback request. */
int aliyun_url_audio_service_stop(void)
{
    if (!g_url_audio_service.inited) {
        return 0;
    }

    return url_audio_service_stop(g_url_audio_service.service);
}

/* Get the URL playback state exposed by the adapter. */
aliyun_url_audio_state_t aliyun_url_audio_service_get_state(void)
{
    if (!g_url_audio_service.inited) {
        return ALIYUN_URL_AUDIO_IDLE;
    }

    return aliyun_url_audio_map_state(url_audio_service_get_state(g_url_audio_service.service));
}

/* Wait for playback to complete, fail, or time out; stopping does not end the wait. */
int aliyun_url_audio_service_wait_finish(uint32_t timeout_ms)
{
    if (!g_url_audio_service.inited) {
        return -1;
    }

    return url_audio_service_wait_finish(g_url_audio_service.service, timeout_ms);
}
