#ifndef __AUDIO_KWS_H
#define __AUDIO_KWS_H

#include <stdint.h>
#include <stdbool.h>

/**
 * @brief Core KWS event callbacks.
 * Notifications cover the following events:
 *  1. Wake-up response playback completion.
 *  2. Captured PCM frames received by KWS.
 */
typedef struct im_audio_kws_core_ops_t {
    /**
     * @brief Called after the wake-up response finishes playing.
     * @param user_data Context supplied during registration.
     */
    void (*on_wakeup_response_play_end)(void *user_data);

    /**
     * @brief Receive a PCM frame captured by KWS.
     * @param frame Pointer to 16-bit PCM data.
     * @param size Length of the PCM frame in bytes.
     * @param user_data Context supplied during registration.
     */
    void (*on_audio_frame)(uint8_t *frame, int size, void *user_data);
} im_audio_kws_core_ops_t;

/**
 * @brief Register the core KWS event callbacks.
 * @param ops Callback table to register.
 * @param user_data Context forwarded to the callbacks.
 * @return 0 on success, or -1 if ops is NULL.
 * @note Only one callback table is active at a time. Register before starting the client.
 */
int im_audio_kws_core_register_ops(const im_audio_kws_core_ops_t *ops, void *user_data);

/**
 * @brief Unregister the core KWS event callbacks.
 */
int im_audio_kws_core_unregister_ops(const im_audio_kws_core_ops_t *ops);

#define AUDIO_APP_KWS_NAME "audio_kws"

int im_audio_kws_start(void);
int im_audio_kws_stop(void);

#endif //__AUDIO_KWS_H
