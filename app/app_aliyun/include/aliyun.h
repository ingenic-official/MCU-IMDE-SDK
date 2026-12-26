/** @file
 * @brief Aliyun voice interaction and playback API.
 */
#ifndef IM_ALIYUN_H
#define IM_ALIYUN_H


#include "app_module.h"

/** @brief Event types the Aliyun application layer uses to notify the UI. */
typedef enum {
    ALI_CMD_SPEECH_PREPARE, /**< Speech interaction is about to begin. */
    ALI_CMD_SPEECH_START, /**< Speech interaction has begun. */
    ALI_CMD_ASR_START, /**< Automatic speech recognition has begun. */
    ALI_CMD_ASR_INCOMPLETE, /**< Partial speech recognition result. */
    ALI_CMD_ASR_COMPLETE, /**< Final speech recognition result. */
    ALI_CMD_ASR_END, /**< The speech recognition session has ended. */
    ALI_CMD_LLM_INCOMPLETE, /**< Partial language model response. */
    ALI_CMD_LLM_COMPLETE, /**< Final language model response. */
    ALI_CMD_TTS_START, /**< Cloud text-to-speech has begun. */
    ALI_CMD_TTS_END, /**< Cloud text-to-speech has ended. */
    ALI_CMD_CONNECTION_CHANGED /**< No payload; read the current Aliyun connection state. */
} im_aliyun_event_t;

/** @brief Aliyun connection state, independent of any UI or dialog state. */
typedef enum {
    ALIYUN_CONNECTION_NOT_READY = 0, /**< The service has not started, is disabled, or is stopping. */
    ALIYUN_CONNECTION_OFFLINE,       /**< The service is running without an available network. */
    ALIYUN_CONNECTION_CONNECTING,    /**< Network available; cloud connection not established. */
    ALIYUN_CONNECTION_CONNECTED,     /**< Network available and cloud connected. */
} im_aliyun_connection_status_t;

/** @brief Read the current connection state without waiting for the cloud connection. */
im_aliyun_connection_status_t im_aliyun_get_connection_status(void);

/** @brief Start a new voice interaction from the application layer. */
void im_ali_start_speech(void);
/**
 * @brief Submit a URL audio request, such as music or news.
 * @param[in] url Nonempty audio URL, valid for the duration of the call.
 * @return 0 if accepted, whether started or deferred; nonzero on failure.
 */
int im_aliyun_play_url(const char *url);
/**
 * @brief Stop the current URL audio playback request.
 * @return 0 on success or if the service is inactive; nonzero on failure.
 */
int im_aliyun_stop_url_audio(void);
/**
 * @brief Read the playback volume saved in the shared volume configuration.
 * @return Saved volume as a percentage, or a negative value on failure.
 */
int im_aliyun_get_play_volume(void);
/**
 * @brief Apply the configured startup playback and capture levels without saving them.
 * @pre Initialize the player and capture subsystem before calling.
 * @return 0 on success; a nonzero audio error code on failure.
 */
int im_aliyun_apply_volume(void);
/**
 * @brief Apply and save the shared playback volume.
 * @param[in] vol Requested percentage, clamped to the supported range.
 * @return 0 on success; nonzero on failure.
 */
int im_aliyun_set_play_volume(int vol);
/**
 * @brief Initialize the Aliyun application layer and its supporting services.
 * @retval 0 Initialization completed or Aliyun is disabled by invalid or missing configuration.
 * @retval 1 The application layer is not in its initial state.
 * @return A negative error code if initialization fails.
 */
int im_aliyun_init(void);
/**
 * @brief Shut down the Aliyun application layer and release supporting services.
 * @retval 0 Shutdown completed or the application layer was not running.
 * @retval -ETIMEDOUT The background task did not stop before the deadline.
 */
int im_aliyun_uninit(void);

#endif
