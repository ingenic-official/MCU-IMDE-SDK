/**
 * @file ai_assistant.h
 * @brief AI assistant lifecycle, status, URL audio control, and event interfaces.
 *
 * The audio backend starts the resident assistant after the player, capture, and
 * KWS resources become ready. Successful service startup does not indicate a cloud
 * connection. The event task remains available after shutdown for subsequent startup.
 *
 * The service reports interaction phases, local TTS playback, and errors. The UI
 * receives status notifications through HMI and reads the latest status on receipt.
 * ASR and LLM text reaches the Audio page through a separate HMI path. Software
 * wake-up, conversation cancellation, and intent registration return -ENOSYS.
 */

#ifndef IM_AI_ASSISTANT_H
#define IM_AI_ASSISTANT_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Service startup result for a backend disabled by configuration. */
enum {
    VA_SERVICE_START_CONFIG_DISABLED = 1, /**< Backend disabled by configuration; no cloud service was started. */
};

/* Interaction phases */

/**
 * @brief Voice interaction phase, independent of network connectivity.
 *
 * A speech request enters LISTENING. ASR completion advances to PROCESSING, and
 * local TTS playback enters SPEAKING. TTS completion or interruption, backend
 * disconnection, speech failure, or service shutdown returns to IDLE. The service
 * does not enter WAKEUP_CONFIRM or PLAYING_URL.
 */
typedef enum {
    VA_SVC_STATE_IDLE,             /**< No active interaction; does not indicate backend, network, or KWS readiness. */
    VA_SVC_STATE_WAKEUP_CONFIRM,   /**< Reserved for wake-up prompt playback. */
    VA_SVC_STATE_LISTENING,        /**< Voice interaction requested; audio upload may not have started. */
    VA_SVC_STATE_PROCESSING,       /**< Speech recognition ended; awaiting a response. */
    VA_SVC_STATE_SPEAKING,         /**< Local TTS playback is active. */
    VA_SVC_STATE_PLAYING_URL,      /**< Reserved for URL audio playback. */
} va_svc_state_t;

/** @brief Assistant status for presentation by UI clients. */
typedef enum {
    VA_STATUS_NOT_READY,          /**< Service not ready. */
    VA_STATUS_OFFLINE,            /**< Network unavailable. */
    VA_STATUS_CONNECTING,         /**< Network available; cloud connection not established. */
    VA_STATUS_CONNECTED,          /**< Cloud connected; no active interaction. */
    VA_STATUS_IN_DIALOG,          /**< Cloud connected; interaction active. */
} va_service_status_t;

/* Service events */

/**
 * @brief Service events delivered through va_event_cb_t.
 *
 * The callback reports interaction transitions, local TTS playback, and errors.
 * The service does not emit the reserved ASR and LLM text events.
 */
typedef enum {
    VA_EVENT_STATE_CHANGED,        /**< Phase transition; data points to va_state_change_t. */
    VA_EVENT_ASR_PARTIAL,          /**< Reserved for partial ASR text. */
    VA_EVENT_ASR_FINAL,            /**< Reserved for final ASR text. */
    VA_EVENT_LLM_PARTIAL,          /**< Reserved for partial LLM text. */
    VA_EVENT_LLM_FINAL,            /**< Reserved for final LLM text. */
    VA_EVENT_TTS_START,            /**< Local TTS playback started; data is NULL. */
    VA_EVENT_TTS_END,              /**< Local TTS playback ended; data points to va_tts_end_reason_t. */
    VA_EVENT_ERROR,                /**< Service error; data points to an int error code. */
} va_event_t;

/** @brief Service-defined reasons for interaction phase transitions. */
typedef enum {
    VA_STATE_REASON_SERVICE_STARTED,
    VA_STATE_REASON_SERVICE_STOPPED,
    VA_STATE_REASON_SPEECH_REQUESTED,
    VA_STATE_REASON_ASR_ENDED,
    VA_STATE_REASON_TTS_STARTED,
    VA_STATE_REASON_TTS_COMPLETED,
    VA_STATE_REASON_TTS_ABORTED,
    VA_STATE_REASON_DISCONNECTED,
    VA_STATE_REASON_SPEECH_FAILED,
    VA_STATE_REASON_EVENT_LOST,
} va_state_reason_t;

typedef struct {
    va_svc_state_t previous;
    va_svc_state_t current;
    va_state_reason_t reason;
} va_state_change_t;

typedef enum {
    VA_TTS_END_COMPLETED,
    VA_TTS_END_ABORTED,
} va_tts_end_reason_t;

/**
 * @brief Receive an assistant service event.
 * @param event Event type.
 * @param data Event data, or NULL if the event has no payload. Valid during the callback only.
 * @param len Payload size in bytes, or 0 if there is no payload.
 * @param user Callback context supplied at registration.
 */
typedef void (*va_event_cb_t)(va_event_t event, const void *data, int len, void *user);

/* HMI commands */

/**
 * @brief Commands from the UI to the assistant service.
 *
 * Use message type IM_HMI_TYPE_VOICE_ASSISTANT with data == NULL and len == 0.
 * Command ID 0x102 is reserved.
 */
typedef enum {
    VA_HMI_CMD_WAKEUP   = 0x100, /**< Reserved for software wake-up; not supported. */
    VA_HMI_CMD_CANCEL   = 0x101, /**< Reserved for conversation cancellation; not supported. */
    VA_HMI_CMD_STOP_URL = 0x103, /**< Stop URL audio playback. */
} va_hmi_cmd_t;

/**
 * @brief Notifications from the service to the UI.
 *
 * Use message type IM_HMI_TYPE_VOICE_ASSISTANT. Status notifications use
 * data == NULL and len == 0; VA_HMI_UI_CMD_OPEN_APP carries a
 * va_hmi_open_app_payload_t in data. Cloud chat events use the separate
 * ALI_CMD_* identifiers.
 */
typedef enum {
    VA_HMI_UI_CMD_STATUS_CHANGED = 0x200, /**< Read the latest assistant status. */
    VA_HMI_UI_CMD_OPEN_APP        = 0x300, /**< Open the application identified by the payload. */
} va_hmi_ui_cmd_t;

/**
 * @brief Application identifiers carried by VA_HMI_UI_CMD_OPEN_APP.
 *
 * These identify application actions, not UI pages. The UI maps each
 * identifier to its own page ID.
 */
typedef enum {
    VA_HMI_APP_ID_NONE = 0,
    VA_HMI_APP_ID_CAMERA = 1,
    VA_HMI_APP_ID_AUDIO = 2,
    VA_HMI_APP_ID_SETTINGS = 3,
    VA_HMI_APP_ID_SMART_TRACK = 4,
    VA_HMI_APP_ID_TTS = 5,
    VA_HMI_APP_ID_BLUETOOTH = 6,
    VA_HMI_APP_ID_CLOCK = 7,
    VA_HMI_APP_ID_WEATHER_TIME = 8,
} va_hmi_app_id_t;

/** @brief Payload for VA_HMI_UI_CMD_OPEN_APP. */
typedef struct {
    uint32_t app_id; /**< One of va_hmi_app_id_t. */
} va_hmi_open_app_payload_t;

/* Reserved intent types */

/** @brief Structured intent types reserved for integration. The service does not emit intent events. */
typedef enum {
    VA_INTENT_NONE,                /**< No structured intent. */
    VA_INTENT_PLAY_MUSIC,          /**< Play music; data type is va_intent_music_t. */
    VA_INTENT_STOP_MUSIC,          /**< Stop music playback. */
    VA_INTENT_TAKE_PHOTO,          /**< Take a photo; data type is va_intent_photo_t. */
    VA_INTENT_OPEN_APP,            /**< Open an application; data type is va_intent_open_app_t. */
    VA_INTENT_VOLUME_UP,           /**< Increase volume. */
    VA_INTENT_VOLUME_DOWN,         /**< Decrease volume. */
    VA_INTENT_CUSTOM,              /**< Custom intent; data type is va_intent_custom_t. */
} va_intent_t;

/** @brief Data for a music playback intent. */
typedef struct {
    char url[128];                 /**< Music URL, or an empty string. */
    char title[64];                /**< Track title, or an empty string. */
    int  url_truncated;            /**< 0: URL is complete. 1: URL is truncated. */
} va_intent_music_t;

/** @brief Data for a photo capture intent. */
typedef struct {
    int  mode;                     /**< 0: standard capture. 1: face recognition. */
} va_intent_photo_t;

/** @brief Data for an application launch intent. */
typedef struct {
    int  app_id;                   /**< Target application identifier. */
    char param[64];                /**< Optional launch parameters. */
} va_intent_open_app_t;

/** @brief Data for a custom intent. */
typedef struct {
    char key[32];                  /**< Intent identifier. */
    char value[128];               /**< JSON string or application-defined data. */
} va_intent_custom_t;

/** @brief Structured intent result. Select the data member according to type. */
typedef struct {
    va_intent_t type;
    union {
        va_intent_music_t    music;
        va_intent_photo_t    photo;
        va_intent_open_app_t open_app;
        va_intent_custom_t   custom;
    } data;
} va_intent_result_t;

/**
 * @brief Reserved intent callback type. The service does not invoke this callback.
 * @param intent Intent result.
 * @param user Callback context.
 */
typedef void (*va_intent_cb_t)(const va_intent_result_t *intent, void *user);

/* Lifecycle API */

/**
 * @brief Initialize the assistant service.
 *
 * Create the event queue and task, and register the HMI service handler. Service
 * startup and event callback registration initialize the service as needed.
 * Repeated initialization does not allocate duplicate resources.
 * @return 0 on success or if already initialized; a negative error code on failure.
 */
int im_va_service_init(void);

/**
 * @brief Start the assistant service without waiting for a cloud connection.
 * @retval 0 The backend started or was already running; cloud readiness is not implied.
 * @retval VA_SERVICE_START_CONFIG_DISABLED The configuration disables the backend. Retry only after the configuration changes.
 * @return A negative error code on startup failure.
 */
int im_va_service_start(void);

/**
 * @brief Stop backend event delivery and shut down the backend.
 *
 * The event task and HMI handler remain available for subsequent startup. Clients
 * sharing the audio backend must release their references through the audio backend.
 * @return 0 on success or if not initialized; a negative error code on failure.
 */
int im_va_service_stop(void);

/* Query API */

/**
 * @brief Return the most recently processed voice interaction phase.
 *
 * Pending backend events may not yet be reflected. The phase does not report
 * wake-up prompt or URL audio playback status.
 */
va_svc_state_t im_va_service_get_state(void);

/**
 * @brief Return the most recent assistant status snapshot.
 *
 * This query neither initiates a connection nor waits for backend startup or shutdown.
 */
va_service_status_t im_va_service_get_status(void);

/* Command API */

/**
 * @brief Reserved software wake-up operation.
 * @retval -ENOSYS The operation is not supported and does not trigger wake-up.
 */
int im_va_service_trigger_wakeup(void);

/**
 * @brief Reserved conversation cancellation operation.
 * @retval -ENOSYS The operation is not supported and does not change state or stop playback.
 */
int im_va_service_cancel(void);

/**
 * @brief Submit an audio URL to the backend for playback.
 *
 * The backend may defer playback during a conversation. Acceptance does not
 * indicate that playback has started.
 * @param url Nonempty, null-terminated HTTP or HTTPS URL.
 * @retval 0 The backend accepted the request.
 * @retval -EINVAL The URL is NULL or empty.
 * @retval -EAGAIN The service is not initialized.
 * @retval -ENOSYS The backend does not support URL playback.
 * @return Other nonzero values are backend error codes.
 */
int im_va_service_play_url(const char *url);

/**
 * @brief Request that the backend stop URL audio playback.
 * @retval 0 The backend accepted or completed the stop request.
 * @retval -EAGAIN The service is not initialized.
 * @retval -ENOSYS The backend does not support the operation.
 * @return Other nonzero values are backend error codes.
 */
int im_va_service_stop_url(void);

/* Callback registration */

/**
 * @brief Register the callback for interaction phases, local TTS playback, and errors.
 *
 * The service supports one subscriber. Registration replaces the current callback
 * and initializes the service as needed. The event task invokes callbacks serially
 * without holding service locks. Do not block waiting for another event. Copy any
 * event data needed after the callback returns. Unregistration does not wait for
 * in-flight callbacks; keep the user context valid until those callbacks complete.
 * Registration does not replay events. Query the current phase with im_va_service_get_state().
 * @param cb Callback to install, or NULL to unregister.
 * @param user Context passed to the callback.
 * @return 0 on success or a negative initialization error.
 */
int im_va_service_register_event_cb(va_event_cb_t cb, void *user);

/**
 * @brief Reserved intent callback registration operation.
 * @param cb Intent callback.
 * @param user Callback context.
 * @retval -ENOSYS Registration is not supported.
 */
int im_va_service_register_intent_cb(va_intent_cb_t cb, void *user);

/**
 * @brief Reserved intent callback unregistration operation. No action is taken.
 * @param cb Intent callback.
 */
void im_va_service_unregister_intent_cb(va_intent_cb_t cb);

/* Constants */

/** @brief Reserved intent callback capacity; not used by the service. */
#define VA_INTENT_CB_MAX_COUNT  8

#ifdef __cplusplus
}
#endif

#endif /* IM_AI_ASSISTANT_H */
