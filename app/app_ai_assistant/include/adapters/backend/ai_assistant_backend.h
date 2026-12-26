/**
 * @file ai_assistant_backend.h
 * @brief Backend operations and event contract for the AI assistant service.
 *
 * The backend reports events without modifying service state. It invokes the
 * callback synchronously from its task context; the callback queues the event
 * without blocking the backend.
 */
#ifndef AI_ASSISTANT_BACKEND_H
#define AI_ASSISTANT_BACKEND_H

typedef enum {
    VA_BACKEND_SPEECH_REQUESTED, /**< Voice interaction requested; cloud audio reception is not yet confirmed. */
    VA_BACKEND_SPEECH_STARTED, /**< Audio upload has started. */
    VA_BACKEND_ASR_ENDED,      /**< Speech recognition has ended. */
    VA_BACKEND_TTS_STARTED,    /**< The local player has started TTS playback. */
    VA_BACKEND_TTS_COMPLETED,  /**< Local TTS playback completed normally. */
    VA_BACKEND_TTS_ABORTED,    /**< Local TTS playback was interrupted. */
    VA_BACKEND_DISCONNECTED,   /**< The cloud connection was lost. */
    VA_BACKEND_SPEECH_FAILED,  /**< A speech request failed; result contains the backend error code. */
    VA_BACKEND_CONNECTION_CHANGED, /**< Connection state changed; query the current state through get_connection. */
} va_backend_event_t;

typedef void (*va_backend_event_cb_t)(va_backend_event_t event, int result, void *user);

typedef enum {
    AI_ASSISTANT_BACKEND_START_OK = 0,
    AI_ASSISTANT_BACKEND_START_ALREADY_ACTIVE,
    AI_ASSISTANT_BACKEND_START_DISABLED,
} ai_assistant_backend_start_result_t;

typedef enum {
    AI_ASSISTANT_BACKEND_CONNECTION_OFFLINE,   /**< Network unavailable. */
    AI_ASSISTANT_BACKEND_CONNECTION_PENDING,   /**< Network available, cloud disconnected. */
    AI_ASSISTANT_BACKEND_CONNECTION_READY,     /**< Cloud connected. */
    AI_ASSISTANT_BACKEND_CONNECTION_NOT_READY, /**< Backend not running. */
} ai_assistant_backend_connection_t;

/**
 * @brief Operations for the selected voice backend.
 *
 * The service serializes start and stop. Start can be called repeatedly and does
 * not wait for a network connection. Detach callbacks on failed or disabled
 * startup and on stop. An event already in progress retains its callback context.
 * URL operations are optional. A backend that defers a URL request must copy it.
 */
typedef struct {
    int (*start)(va_backend_event_cb_t cb, void *user);
    int (*stop)(void);
    int (*play_url)(const char *url);
    int (*stop_url)(void);
    /** @brief Return the current connection state without waiting for a connection or starting or stopping the backend. */
    ai_assistant_backend_connection_t (*get_connection)(void);
} ai_assistant_backend_ops_t;

/** @brief Return the static operations table for the configured backend. */
const ai_assistant_backend_ops_t *ai_assistant_backend_default(void);

#endif /* AI_ASSISTANT_BACKEND_H */
