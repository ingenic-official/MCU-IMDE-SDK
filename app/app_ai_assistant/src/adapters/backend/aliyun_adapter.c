/** @file aliyun_adapter.c
 * @brief Adapt the Aliyun voice service to the AI assistant backend interface.
 */
#include <errno.h>
#include <stddef.h>
#include <stdint.h>

#include "adapters/backend/ai_assistant_aliyun_navigation.h"
#include "adapters/backend/aliyun_adapter.h"
#include "aliyun.h"
#include "aliyun_business.h"
#include "internal/ai_assistant_kws.h"
#include "os/mutex.h"

static const ai_assistant_kws_core_ops_t g_aliyun_kws_ops = {
    .on_wakeup_response_play_end = im_aliyun_on_wakeup_ready,
    .on_audio_frame = im_aliyun_on_pcm_frame,
};

static DEFINE_MUTEX(g_adapter_lock);
static va_backend_event_cb_t g_event_cb;
static void *g_event_user;
static uintptr_t g_binding_cookie;

static void aliyun_adapter_on_event(aliyun_business_event_t event, int result,
                                   uintptr_t cookie)
{
    va_backend_event_t mapped;
    va_backend_event_cb_t cb;
    void *user;

    switch (event) {
    case ALIYUN_BUSINESS_SPEECH_REQUESTED: mapped = VA_BACKEND_SPEECH_REQUESTED; break;
    case ALIYUN_BUSINESS_SPEECH_STARTED:   mapped = VA_BACKEND_SPEECH_STARTED; break;
    case ALIYUN_BUSINESS_ASR_ENDED:        mapped = VA_BACKEND_ASR_ENDED; break;
    case ALIYUN_BUSINESS_TTS_STARTED:      mapped = VA_BACKEND_TTS_STARTED; break;
    case ALIYUN_BUSINESS_TTS_COMPLETED:    mapped = VA_BACKEND_TTS_COMPLETED; break;
    case ALIYUN_BUSINESS_TTS_ABORTED:      mapped = VA_BACKEND_TTS_ABORTED; break;
    case ALIYUN_BUSINESS_DISCONNECTED:     mapped = VA_BACKEND_DISCONNECTED; break;
    case ALIYUN_BUSINESS_SPEECH_FAILED:    mapped = VA_BACKEND_SPEECH_FAILED; break;
    case ALIYUN_BUSINESS_CONNECTION_CHANGED:
        mapped = VA_BACKEND_CONNECTION_CHANGED;
        break;
    default: return;
    }

    os_mutex_lock(&g_adapter_lock);
    /** Discard events from registrations that belong to an inactive service session. */
    if (cookie != g_binding_cookie) {
        os_mutex_unlock(&g_adapter_lock);
        return;
    }
    cb = g_event_cb;
    user = g_event_user;
    os_mutex_unlock(&g_adapter_lock);

    if (cb != NULL) {
        cb(mapped, result, user);
    }
}

static void aliyun_adapter_bind(va_backend_event_cb_t cb, void *user)
{
    os_mutex_lock(&g_adapter_lock);
    /** Keep the current binding when the callback and context are unchanged. */
    if (g_event_cb != cb || g_event_user != user) {
        ++g_binding_cookie;
        g_event_cb = cb;
        g_event_user = user;
        if (cb != NULL) {
            im_aliyun_set_business_event_cb(aliyun_adapter_on_event, g_binding_cookie);
        } else {
            im_aliyun_set_business_event_cb(NULL, 0);
        }
    }
    os_mutex_unlock(&g_adapter_lock);
}

static int aliyun_adapter_start(va_backend_event_cb_t cb, void *user)
{
    int ret;

    aliyun_adapter_bind(cb, user);
    aliyun_navigation_register();
    ret = im_aliyun_init_with_status();
    switch (ret) {
    case ALIYUN_INIT_OK:
        im_va_kws_set_callbacks(&g_aliyun_kws_ops, NULL);
        return AI_ASSISTANT_BACKEND_START_OK;
    case ALIYUN_INIT_ALREADY_ACTIVE:
        return AI_ASSISTANT_BACKEND_START_ALREADY_ACTIVE;
    case ALIYUN_INIT_DISABLED:
        aliyun_adapter_bind(NULL, NULL);
        return AI_ASSISTANT_BACKEND_START_DISABLED;
    default:
        aliyun_adapter_bind(NULL, NULL);
        if (ret < 0) {
            return ret;
        }
        return -EIO;
    }
}

static int aliyun_adapter_stop(void)
{
    im_va_kws_set_callbacks(NULL, NULL);
    aliyun_adapter_bind(NULL, NULL);
    return im_aliyun_uninit();
}

static ai_assistant_backend_connection_t aliyun_adapter_get_connection(void)
{
    switch (im_aliyun_get_connection_status()) {
    case ALIYUN_CONNECTION_OFFLINE:
        return AI_ASSISTANT_BACKEND_CONNECTION_OFFLINE;
    case ALIYUN_CONNECTION_CONNECTING:
        return AI_ASSISTANT_BACKEND_CONNECTION_PENDING;
    case ALIYUN_CONNECTION_CONNECTED:
        return AI_ASSISTANT_BACKEND_CONNECTION_READY;
    case ALIYUN_CONNECTION_NOT_READY:
    default:
        return AI_ASSISTANT_BACKEND_CONNECTION_NOT_READY;
    }
}

const ai_assistant_backend_ops_t ai_aliyun_backend = {
    .start = aliyun_adapter_start,
    .stop = aliyun_adapter_stop,
    .play_url = im_aliyun_play_url,
    .stop_url = im_aliyun_stop_url_audio,
    .get_connection = aliyun_adapter_get_connection,
};
