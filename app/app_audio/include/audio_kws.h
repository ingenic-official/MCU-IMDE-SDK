/**
 * @file audio_kws.h
 * @brief Keyword spotting lifecycle and client callbacks.
 */

#ifndef __AUDIO_KWS_H
#define __AUDIO_KWS_H

#include <stdint.h>
#include <stdbool.h>

/**
 * @brief Client callbacks for keyword spotting (KWS).
 */
typedef struct im_audio_kws_core_ops_t {
    /**
     * @brief Called after the wake-up response finishes playing.
     * @param user_data Context supplied during registration.
     */
    void (*on_wakeup_response_play_end)(void *user_data);

    /**
     * @brief Receive a raw microphone PCM frame from the KWS worker.
     * @param frame PCM data, valid only for the duration of the callback.
     * @param size Length of the PCM frame in bytes.
     * @param user_data Context supplied during registration.
     */
    void (*on_audio_frame)(uint8_t *frame, int size, void *user_data);
} im_audio_kws_core_ops_t;

/**
 * @brief Register the core KWS event callbacks.
 * @param ops Callback table. The worker stores this pointer without copying the table.
 * @param user_data Context forwarded to the callbacks.
 * @return 0 on success, or -1 if ops is NULL.
 * @note Registration replaces the active table. Keep the table and context valid while callbacks can run.
 */
int im_audio_kws_core_register_ops(const im_audio_kws_core_ops_t *ops, void *user_data);

/**
 * @brief Unregister the active KWS callback table.
 * @param ops Pointer to the table to unregister.
 * @return 0 on success or -1 if the active table does not match.
 * @note Unregistering does not wait for callbacks that are already in progress.
 */
int im_audio_kws_core_unregister_ops(const im_audio_kws_core_ops_t *ops);

/** @brief Name of the KWS worker thread. */
#define AUDIO_APP_KWS_NAME "audio_kws"

/**
 * @brief Subscribe to audio capture and start the KWS worker.
 * @return 0 when the worker is launched, or an error code on failure.
 * @note The worker loads the model asynchronously. The Audio page serializes start and stop calls.
 */
int im_audio_kws_start(void);
/**
 * @brief Unsubscribe from audio capture and wait for the KWS worker to exit.
 * @return 0 on success or -ETIMEDOUT if the worker does not exit in time.
 * @note Stop successfully before releasing the capture service.
 */
int im_audio_kws_stop(void);

#endif /* __AUDIO_KWS_H */
