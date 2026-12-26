/**
 * @file ai_assistant.c
 * @brief Manage voice service state, backend operations, and event delivery.
 */
#include "ai_assistant.h"

#include <errno.h>
#include <stdbool.h>
#include <stdint.h>

#include "adapters/backend/ai_assistant_backend.h"
#include "hmi_service.h"
#include "im_log.h"
#include "os/mutex.h"
#include "FreeRTOS.h"
#include "queue.h"
#include "task.h"

#define VA_EVENT_QUEUE_DEPTH 16
#define VA_EVENT_TASK_STACK_BYTES (8 * 1024)
#define VA_EVENT_RESET (-1)
#define VA_STATUS_NOTIFY_RETRY_MS 100U

/**
 * Keep the backend operation lock separate from the state lock because backend
 * operations can report events synchronously. Invoke subscribers from the event
 * task without holding either lock.
 */
static DEFINE_MUTEX(g_va_lock);
static DEFINE_MUTEX(g_va_state_lock);
static bool g_va_initialized;
static const ai_assistant_backend_ops_t *g_va_backend;
static bool g_va_accept_events;
static bool g_va_event_lost;
static bool g_va_resync_required;
static unsigned g_va_epoch;
static QueueHandle_t g_va_event_queue;
static va_svc_state_t g_va_state = VA_SVC_STATE_IDLE;
static va_service_status_t g_va_status = VA_STATUS_NOT_READY;
static va_event_cb_t g_va_event_cb;
static void *g_va_event_user;

typedef struct {
    unsigned epoch;
    int event;
    int result;
} va_service_event_t;

static const char *va_state_name(va_svc_state_t state)
{
    switch (state) {
    case VA_SVC_STATE_IDLE: return "IDLE";
    case VA_SVC_STATE_WAKEUP_CONFIRM: return "WAKEUP_CONFIRM";
    case VA_SVC_STATE_LISTENING: return "LISTENING";
    case VA_SVC_STATE_PROCESSING: return "PROCESSING";
    case VA_SVC_STATE_SPEAKING: return "SPEAKING";
    case VA_SVC_STATE_PLAYING_URL: return "PLAYING_URL";
    default: return "UNKNOWN";
    }
}

static const char *va_reason_name(va_state_reason_t reason)
{
    switch (reason) {
    case VA_STATE_REASON_SERVICE_STARTED: return "service_started";
    case VA_STATE_REASON_SERVICE_STOPPED: return "service_stopped";
    case VA_STATE_REASON_SPEECH_REQUESTED: return "speech_requested";
    case VA_STATE_REASON_ASR_ENDED: return "asr_end";
    case VA_STATE_REASON_TTS_STARTED: return "local_tts_start";
    case VA_STATE_REASON_TTS_COMPLETED: return "local_tts_complete";
    case VA_STATE_REASON_TTS_ABORTED: return "local_tts_abort";
    case VA_STATE_REASON_DISCONNECTED: return "disconnected";
    case VA_STATE_REASON_SPEECH_FAILED: return "speech_failed";
    case VA_STATE_REASON_EVENT_LOST: return "event_lost";
    default: return "unknown";
    }
}

/**
 * @brief Enqueue an event without waiting for queue space.
 * @pre The caller holds g_va_state_lock.
 */
static void va_enqueue_locked(int event, int result)
{
    va_service_event_t msg = {g_va_epoch, event, result};

    if (xQueueSend(g_va_event_queue, &msg, 0) != pdPASS) {
        g_va_event_lost = true;
        IM_LOGE("voice assistant: event queue full, state resync required");
    }
}

static void va_on_backend_event(va_backend_event_t event, int result, void *user)
{
    os_mutex_lock(&g_va_state_lock);
    /** Reject callbacks from a service session that has stopped or been superseded. */
    if (g_va_accept_events && (unsigned)(uintptr_t)user == g_va_epoch) {
        va_enqueue_locked(event, result);
    }
    os_mutex_unlock(&g_va_state_lock);
}

/**
 * @brief Read the connection snapshot without waiting for network availability.
 * @pre The caller holds g_va_state_lock.
 */
static va_service_status_t va_get_status_locked(void)
{
    ai_assistant_backend_connection_t connection;

    if (!g_va_accept_events || g_va_backend->get_connection == NULL) {
        return VA_STATUS_NOT_READY;
    }

    connection = g_va_backend->get_connection();
    if (connection == AI_ASSISTANT_BACKEND_CONNECTION_NOT_READY) {
        return VA_STATUS_NOT_READY;
    }
    if (connection == AI_ASSISTANT_BACKEND_CONNECTION_OFFLINE) {
        return VA_STATUS_OFFLINE;
    }
    if (connection == AI_ASSISTANT_BACKEND_CONNECTION_PENDING) {
        return VA_STATUS_CONNECTING;
    }
    if (g_va_state == VA_SVC_STATE_WAKEUP_CONFIRM || g_va_state == VA_SVC_STATE_LISTENING ||
        g_va_state == VA_SVC_STATE_PROCESSING || g_va_state == VA_SVC_STATE_SPEAKING) {
        return VA_STATUS_IN_DIALOG;
    }
    return VA_STATUS_CONNECTED;
}

static void va_process_event(const va_service_event_t *msg)
{
    va_state_change_t change;
    va_event_cb_t cb;
    void *user;
    int error = 0;
    bool tts_started = false;
    bool tts_ended = false;
    va_tts_end_reason_t end_reason = VA_TTS_END_COMPLETED;

    os_mutex_lock(&g_va_state_lock);
    change.previous = g_va_state;
    change.current = g_va_state;
    change.reason = VA_STATE_REASON_EVENT_LOST;
    if (g_va_event_lost) {
        /** Discard queued events after overflow and resynchronize on the next explicit speech request. */
        xQueueReset(g_va_event_queue);
        g_va_event_lost = false;
        g_va_resync_required = true;
        change.current = VA_SVC_STATE_IDLE;
        error = -ENOBUFS;
    } else if (msg->epoch != g_va_epoch) {
        os_mutex_unlock(&g_va_state_lock);
        return;
    } else if (msg->event == VA_EVENT_RESET) {
        change.current = VA_SVC_STATE_IDLE;
        change.reason = (va_state_reason_t)msg->result;
        g_va_resync_required = false;
    } else if (!g_va_accept_events ||
               (g_va_resync_required && msg->event != VA_BACKEND_SPEECH_REQUESTED &&
                msg->event != VA_BACKEND_CONNECTION_CHANGED)) {
        os_mutex_unlock(&g_va_state_lock);
        return;
    } else {
        switch (msg->event) {
        case VA_BACKEND_SPEECH_REQUESTED:
            g_va_resync_required = false;
            change.current = VA_SVC_STATE_LISTENING;
            change.reason = VA_STATE_REASON_SPEECH_REQUESTED;
            break;
        case VA_BACKEND_SPEECH_STARTED:
            /** Audio upload confirms the current interaction; it does not start another one. */
            break;
        case VA_BACKEND_ASR_ENDED:
            if (g_va_state == VA_SVC_STATE_LISTENING) {
                change.current = VA_SVC_STATE_PROCESSING;
                change.reason = VA_STATE_REASON_ASR_ENDED;
            }
            break;
        case VA_BACKEND_TTS_STARTED:
            if (g_va_state == VA_SVC_STATE_LISTENING ||
                g_va_state == VA_SVC_STATE_PROCESSING) {
                change.current = VA_SVC_STATE_SPEAKING;
                change.reason = VA_STATE_REASON_TTS_STARTED;
                tts_started = true;
            }
            break;
        case VA_BACKEND_TTS_COMPLETED:
        case VA_BACKEND_TTS_ABORTED:
            /**
             * Do not apply a TTS completion to the listening phase of a new interaction.
             * The backend does not identify the originating turn for every event.
             */
            if (g_va_state == VA_SVC_STATE_SPEAKING) {
                change.current = VA_SVC_STATE_IDLE;
                tts_ended = true;
                if (msg->event == VA_BACKEND_TTS_ABORTED) {
                    change.reason = VA_STATE_REASON_TTS_ABORTED;
                    end_reason = VA_TTS_END_ABORTED;
                } else {
                    change.reason = VA_STATE_REASON_TTS_COMPLETED;
                }
            }
            break;
        case VA_BACKEND_DISCONNECTED:
            change.current = VA_SVC_STATE_IDLE;
            change.reason = VA_STATE_REASON_DISCONNECTED;
            error = -ENOTCONN;
            break;
        case VA_BACKEND_SPEECH_FAILED:
            change.current = VA_SVC_STATE_IDLE;
            change.reason = VA_STATE_REASON_SPEECH_FAILED;
            error = msg->result;
            break;
        default:
            break;
        }
    }
    g_va_state = change.current;
    g_va_status = va_get_status_locked();
    cb = g_va_event_cb;
    user = g_va_event_user;
    os_mutex_unlock(&g_va_state_lock);

    if (change.previous != change.current) {
        IM_LOGD("voice assistant: state %s -> %s, reason=%s",
                va_state_name(change.previous), va_state_name(change.current),
                va_reason_name(change.reason));
        if (cb != NULL) {
            cb(VA_EVENT_STATE_CHANGED, &change, sizeof(change), user);
        }
    }
    if (cb != NULL) {
        if (tts_started) {
            cb(VA_EVENT_TTS_START, NULL, 0, user);
        }
        if (tts_ended) {
            cb(VA_EVENT_TTS_END, &end_reason, sizeof(end_reason), user);
        }
        if (error != 0) {
            cb(VA_EVENT_ERROR, &error, sizeof(error), user);
        }
    }
}

static void va_event_task(void *arg)
{
    va_service_event_t msg;
    va_service_status_t notified_status = VA_STATUS_NOT_READY;
    bool notify_pending = false;

    (void)arg;
    for (;;) {
        TickType_t wait = portMAX_DELAY;
        va_service_status_t status;

        if (notify_pending) {
            wait = pdMS_TO_TICKS(VA_STATUS_NOTIFY_RETRY_MS);
        }
        if (xQueueReceive(g_va_event_queue, &msg, wait) == pdPASS) {
            va_process_event(&msg);
        }

        status = im_va_service_get_status();
        if (notify_pending || status != notified_status) {
            /**
             * The UI reads the current status on receipt. Retry a failed notification even
             * if the status returns to the last successfully reported value.
             */
            notify_pending = !im_try_send_ui_notification(IM_HMI_TYPE_VOICE_ASSISTANT,
                                                         VA_HMI_UI_CMD_STATUS_CHANGED);
            if (!notify_pending) {
                notified_status = status;
            }
        }
    }
}

static void va_service_hmi_handler(const im_hmi_msg_t *msg)
{
    int ret;

    if (msg == NULL) {
        return;
    }

    switch (msg->cmd) {
    case VA_HMI_CMD_STOP_URL:
    case VA_HMI_CMD_WAKEUP:
    case VA_HMI_CMD_CANCEL:
        if (msg->data != NULL || msg->len != 0) {
            ret = -EINVAL;
        } else if (msg->cmd == VA_HMI_CMD_STOP_URL) {
            ret = im_va_service_stop_url();
        } else if (msg->cmd == VA_HMI_CMD_WAKEUP) {
            ret = im_va_service_trigger_wakeup();
        } else {
            ret = im_va_service_cancel();
        }
        break;
    default:
        ret = -ENOSYS;
        break;
    }

    if (ret != 0) {
        IM_LOGD("voice assistant: HMI cmd=%u failed ret=%d", (unsigned)msg->cmd, ret);
    }
}

int im_va_service_init(void)
{
    int ret = 0;

    os_mutex_lock(&g_va_lock);
    if (!g_va_initialized) {
        g_va_backend = ai_assistant_backend_default();
        if (g_va_backend == NULL || g_va_backend->start == NULL || g_va_backend->stop == NULL) {
            IM_LOGE("voice assistant: no valid backend configured");
            os_mutex_unlock(&g_va_lock);
            return -ENODEV;
        }
        if (g_va_event_queue == NULL) {
            g_va_event_queue = xQueueCreate(VA_EVENT_QUEUE_DEPTH, sizeof(va_service_event_t));
            if (g_va_event_queue == NULL) {
                IM_LOGW("voice assistant: event queue allocation failed");
                os_mutex_unlock(&g_va_lock);
                return -ENOMEM;
            }
            if (xTaskCreate(va_event_task, "va_events",
                            VA_EVENT_TASK_STACK_BYTES / sizeof(StackType_t),
                            NULL, 3, NULL) != pdPASS) {
                vQueueDelete(g_va_event_queue);
                g_va_event_queue = NULL;
                IM_LOGE("voice assistant: event task creation failed");
                os_mutex_unlock(&g_va_lock);
                return -ENOMEM;
            }
        }
        ret = im_hmi_register_service_handler(IM_HMI_TYPE_VOICE_ASSISTANT,
                                             va_service_hmi_handler,
                                             "voice_assistant");
        if (ret == 0) {
            g_va_initialized = true;
            IM_LOGD("voice assistant: service initialized, HMI type=%u",
                    (unsigned)IM_HMI_TYPE_VOICE_ASSISTANT);
        } else {
            IM_LOGE("voice assistant: service init failed, ret=%d", ret);
        }
    }
    os_mutex_unlock(&g_va_lock);
    return ret;
}

int im_va_service_start(void)
{
    int ret;
    unsigned epoch;

    /** Ensure the event queue and HMI handler are available before starting the backend. */
    ret = im_va_service_init();
    if (ret != 0) {
        return ret;
    }

    os_mutex_lock(&g_va_lock);
    os_mutex_lock(&g_va_state_lock);
    if (!g_va_accept_events) {
        ++g_va_epoch;
        g_va_accept_events = true;
        va_enqueue_locked(VA_EVENT_RESET, VA_STATE_REASON_SERVICE_STARTED);
    }
    epoch = g_va_epoch;
    os_mutex_unlock(&g_va_state_lock);
    ret = g_va_backend->start(va_on_backend_event, (void *)(uintptr_t)epoch);
    if (ret < 0 || ret == AI_ASSISTANT_BACKEND_START_DISABLED) {
        os_mutex_lock(&g_va_state_lock);
        g_va_accept_events = false;
        ++g_va_epoch;
        if (ret < 0) {
            va_enqueue_locked(VA_EVENT_RESET, VA_STATE_REASON_SPEECH_FAILED);
        } else {
            va_enqueue_locked(VA_EVENT_RESET, VA_STATE_REASON_SERVICE_STOPPED);
        }
        os_mutex_unlock(&g_va_state_lock);
    }

    if (ret < 0) {
        IM_LOGE("voice assistant: backend start failed, ret=%d", ret);
    } else if (ret == AI_ASSISTANT_BACKEND_START_DISABLED) {
        IM_LOGD("voice assistant: backend disabled");
    } else if (ret == AI_ASSISTANT_BACKEND_START_ALREADY_ACTIVE) {
        IM_LOGD("voice assistant: backend already active");
    } else {
        IM_LOGD("voice assistant: backend start returned, ret=0; cloud readiness not implied");
    }
    os_mutex_unlock(&g_va_lock);

    if (ret < 0) {
        return ret;
    }
    if (ret == AI_ASSISTANT_BACKEND_START_DISABLED) {
        return VA_SERVICE_START_CONFIG_DISABLED;
    }
    return 0;
}

int im_va_service_stop(void)
{
    int ret = 0;

    os_mutex_lock(&g_va_lock);
    if (g_va_initialized) {
        /** Disable event acceptance and invalidate callback contexts before stopping the backend. */
        os_mutex_lock(&g_va_state_lock);
        g_va_accept_events = false;
        ++g_va_epoch;
        va_enqueue_locked(VA_EVENT_RESET, VA_STATE_REASON_SERVICE_STOPPED);
        os_mutex_unlock(&g_va_state_lock);
        ret = g_va_backend->stop();
        if (ret == 0) {
            IM_LOGD("voice assistant: backend stop returned, ret=0");
        } else {
            IM_LOGE("voice assistant: backend stop failed, ret=%d", ret);
        }
    } else {
        IM_LOGD("voice assistant: stop skipped, service not initialized");
    }
    os_mutex_unlock(&g_va_lock);
    return ret;
}

va_svc_state_t im_va_service_get_state(void)
{
    va_svc_state_t state;

    os_mutex_lock(&g_va_state_lock);
    state = g_va_state;
    os_mutex_unlock(&g_va_state_lock);
    return state;
}

va_service_status_t im_va_service_get_status(void)
{
    va_service_status_t status;

    os_mutex_lock(&g_va_state_lock);
    status = g_va_status;
    os_mutex_unlock(&g_va_state_lock);
    return status;
}

int im_va_service_play_url(const char *url)
{
    int ret;

    if (url == NULL || url[0] == '\0') {
        IM_LOGD("voice assistant: URL submit rejected, empty URL");
        return -EINVAL;
    }

    os_mutex_lock(&g_va_lock);
    if (!g_va_initialized) {
        ret = -EAGAIN;
    } else if (g_va_backend->play_url == NULL) {
        ret = -ENOSYS;
    } else {
        ret = g_va_backend->play_url(url);
    }
    if (ret == 0) {
        IM_LOGD("voice assistant: URL request submitted (may wait for dialog)");
    } else {
        IM_LOGD("voice assistant: URL submit failed, ret=%d", ret);
    }
    os_mutex_unlock(&g_va_lock);
    return ret;
}

int im_va_service_stop_url(void)
{
    int ret;

    os_mutex_lock(&g_va_lock);
    if (!g_va_initialized) {
        ret = -EAGAIN;
    } else if (g_va_backend->stop_url == NULL) {
        ret = -ENOSYS;
    } else {
        ret = g_va_backend->stop_url();
    }
    if (ret == 0) {
        IM_LOGD("voice assistant: URL stop returned, ret=0");
    } else {
        IM_LOGE("voice assistant: URL stop failed, ret=%d", ret);
    }
    os_mutex_unlock(&g_va_lock);
    return ret;
}

int im_va_service_trigger_wakeup(void)
{
    return -ENOSYS;
}

int im_va_service_cancel(void)
{
    /** Cancellation requires stopping cloud recognition, response generation, and playback. */
    return -ENOSYS;
}

int im_va_service_register_event_cb(va_event_cb_t cb, void *user)
{
    int ret;

    ret = im_va_service_init();
    if (ret != 0) {
        return ret;
    }
    os_mutex_lock(&g_va_state_lock);
    g_va_event_cb = cb;
    g_va_event_user = user;
    os_mutex_unlock(&g_va_state_lock);
    return 0;
}

int im_va_service_register_intent_cb(va_intent_cb_t cb, void *user)
{
    (void)cb;
    (void)user;
    return -ENOSYS;
}

void im_va_service_unregister_intent_cb(va_intent_cb_t cb)
{
    /** Intent callbacks are not registered by this service. */
    (void)cb;
}
