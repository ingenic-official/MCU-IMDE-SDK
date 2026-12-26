/** @file
 * @brief Aliyun adapter API for URL audio playback.
 * @details Cloud text-to-speech stops running or paused URL audio regardless
 * of the playback scene. Releasing dialog audio focus can start a queued
 * request but does not resume paused audio. A successful stop does not
 * guarantee that background tasks have exited.
 * @see aliyun_url_audio_service_wait_finish() for playback drain.
 */
#ifndef IM_ALIYUN_URL_AUDIO_SERVICE_H
#define IM_ALIYUN_URL_AUDIO_SERVICE_H

#include <stdint.h>

/** @brief URL audio playback scenarios used by the application layer. */
typedef enum {
    ALIYUN_URL_AUDIO_SCENE_SHORT_PROMPT = 0, /**< Short audio prompt. */
    ALIYUN_URL_AUDIO_SCENE_NEWS, /**< News audio. */
    ALIYUN_URL_AUDIO_SCENE_MUSIC, /**< Music audio. */
} aliyun_url_audio_scene_t;

/** @brief Policy for interrupting URL playback during voice interaction or KWS wake-up. */
typedef enum {
    ALIYUN_URL_AUDIO_INTERRUPT_STOP = 0, /**< Stop playback on interruption. */
    ALIYUN_URL_AUDIO_INTERRUPT_PAUSE, /**< Pause playback so it can be resumed. */
} aliyun_url_audio_interrupt_policy_t;

/** @brief URL audio playback states exposed to the Aliyun application layer. */
typedef enum {
    ALIYUN_URL_AUDIO_IDLE = 0, /**< No playback request is active. */
    ALIYUN_URL_AUDIO_WAIT_TTS_DONE, /**< A request is waiting for the dialog block to clear. */
    ALIYUN_URL_AUDIO_RUNNING, /**< A playback request is running. */
    ALIYUN_URL_AUDIO_PAUSED_BY_KWS, /**< Playback is paused after a KWS interruption. */
    ALIYUN_URL_AUDIO_STOPPED, /**< Playback was stopped. */
    ALIYUN_URL_AUDIO_FINISHED, /**< The pipeline submitted all audio; the player may still be draining. */
    ALIYUN_URL_AUDIO_ERROR, /**< Playback failed. */
} aliyun_url_audio_state_t;

/**
 * @brief Initialize the Aliyun URL audio adapter and create its service instance.
 * @return 0 on success or if already initialized; -1 on failure.
 */
int aliyun_url_audio_service_init(void);
/** @brief Destroy the Aliyun URL audio adapter and release its resources. */
void aliyun_url_audio_service_deinit(void);
/**
 * @brief Submit a new URL playback request.
 * @param[in] url Nonempty audio URL, valid for the duration of the call.
 * @param[in] scene Playback category; it does not affect playback behavior.
 * @param[in] policy Policy to apply on a keyword-detection interrupt.
 * @return 0 if accepted, whether started or deferred; nonzero on failure.
 */
int aliyun_url_audio_service_submit(const char *url,
                                    aliyun_url_audio_scene_t scene,
                                    aliyun_url_audio_interrupt_policy_t policy);
/**
 * @brief Defer new URL playback while dialog audio holds focus.
 * @return 0 on success or if the adapter is inactive; nonzero on failure.
 */
int aliyun_url_audio_service_block_dialog(void);
/**
 * @brief Clear the dialog block so queued URL playback can start.
 * @return 0 on success or if the adapter is inactive; nonzero on failure.
 */
int aliyun_url_audio_service_unblock_dialog(void);
/**
 * @brief Notify the adapter that cloud TTS has started.
 * @details Defers queued playback and stops a running or paused request.
 * @return 0 if no stop is needed; otherwise, the result of stopping playback.
 */
int aliyun_url_audio_service_on_tts_start(void);
/**
 * @brief Notify the adapter that cloud TTS has ended and clear the dialog block.
 * @return 0 on success or if the adapter is inactive; nonzero on failure.
 */
int aliyun_url_audio_service_on_tts_end(void);
/**
 * @brief Apply the configured interruption policy on a KWS wake-up.
 * @return 0 on success or if no interruption is needed; nonzero on failure.
 */
int aliyun_url_audio_service_on_kws_interrupt(void);
/**
 * @brief Resume URL playback after a pause-type interruption.
 * @return 0 on success; nonzero if playback cannot be resumed.
 */
int aliyun_url_audio_service_resume(void);
/**
 * @brief Stop the current URL playback request and clear any pending request.
 * @return 0 on success or if the adapter is inactive; nonzero on failure.
 */
int aliyun_url_audio_service_stop(void);
/**
 * @brief Query the URL audio state exposed to the Aliyun application layer.
 * @return Current playback state, or ALIYUN_URL_AUDIO_IDLE if not initialized.
 */
aliyun_url_audio_state_t aliyun_url_audio_service_get_state(void);
/**
 * @brief Wait for URL playback to finish and the player to drain.
 * @param[in] timeout_ms Timeout in milliseconds; 0 disables the timeout.
 * @note Stopping playback does not complete this wait.
 * @retval 0 Playback completed.
 * @retval -1 The adapter is not initialized or a playback error occurred.
 * @retval -2 The wait timed out.
 */
int aliyun_url_audio_service_wait_finish(uint32_t timeout_ms);

#endif
