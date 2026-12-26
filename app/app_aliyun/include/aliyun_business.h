/**
 * @file aliyun_business.h
 * @brief Aliyun session events, initialization results, and wake-word input hooks.
 */

#ifndef IM_ALIYUN_BUSINESS_H
#define IM_ALIYUN_BUSINESS_H

#include <stdint.h>

/** @brief Session and connectivity events delivered to an Aliyun observer. */
typedef enum {
    ALIYUN_BUSINESS_SPEECH_REQUESTED, /**< A voice interaction was requested. */
    ALIYUN_BUSINESS_SPEECH_STARTED, /**< The voice interaction started. */
    ALIYUN_BUSINESS_ASR_ENDED, /**< Automatic speech recognition ended. */
    ALIYUN_BUSINESS_TTS_STARTED, /**< Local text-to-speech playback started. */
    ALIYUN_BUSINESS_TTS_COMPLETED, /**< Local text-to-speech playback completed. */
    ALIYUN_BUSINESS_TTS_ABORTED, /**< Local text-to-speech playback was interrupted. */
    ALIYUN_BUSINESS_DISCONNECTED, /**< The cloud session disconnected. */
    ALIYUN_BUSINESS_SPEECH_FAILED, /**< The SDK could not start a voice interaction. */
    ALIYUN_BUSINESS_CONNECTION_CHANGED, /**< Network availability or cloud connection changed. */
} aliyun_business_event_t;

/**
 * @brief Receive an Aliyun session or connectivity event.
 * @param[in] event Event being reported.
 * @param[in] result Zero for notifications or the SDK result for a speech-start failure.
 * @param[in] cookie Caller-provided value from the registration.
 */
typedef void (*aliyun_business_event_cb_t)(aliyun_business_event_t event,
                                          int result, uintptr_t cookie);

/**
 * @brief Register, replace, or unregister the Aliyun event observer.
 * @param[in] cb Observer callback, or NULL to unregister.
 * @param[in] cookie Value passed back to the callback.
 * @note A callback already selected for delivery may still run after replacement or
 *       unregistration. Use the cookie to distinguish registrations.
 */
void im_aliyun_set_business_event_cb(aliyun_business_event_cb_t cb, uintptr_t cookie);

/** @brief Results of initializing the Aliyun application layer. */
typedef enum {
    ALIYUN_INIT_OK = 0, /**< The Aliyun background task started. */
    ALIYUN_INIT_ALREADY_ACTIVE, /**< The application is no longer in its initial state. */
    ALIYUN_INIT_DISABLED, /**< No valid configuration was found; the application did not start. */
} aliyun_init_result_t;

/**
 * @brief Initialize Aliyun and report whether the application started.
 * @return An @ref aliyun_init_result_t value, or a negative error code.
 * @note A successful start does not mean the cloud connection is ready.
 */
int im_aliyun_init_with_status(void);

/**
 * @brief Handle a wake-word detection from the caller-managed keyword spotter.
 * @param[in] user_data Unused callback argument.
 * @note The notification is ignored unless Aliyun is running and connected.
 */
void im_aliyun_on_wakeup_ready(void *user_data);
/**
 * @brief Forward a captured PCM frame to the recorder.
 * @param[in] frame PCM data.
 * @param[in] bytes Frame size in bytes.
 * @param[in] user_data Unused callback argument.
 * @note Frames are ignored unless Aliyun is running and connected.
 */
void im_aliyun_on_pcm_frame(uint8_t *frame, int bytes, void *user_data);

#endif
