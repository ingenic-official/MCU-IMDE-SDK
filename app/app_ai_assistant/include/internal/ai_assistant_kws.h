/** @file ai_assistant_kws.h
 * @brief Keyword spotting lifecycle and callback interfaces.
 */
#ifndef IM_AI_ASSISTANT_KWS_H
#define IM_AI_ASSISTANT_KWS_H

#include <stdint.h>

/**
 * @brief Start keyword spotting and wait for the capture subscription to become ready.
 * @param timeout_ms Maximum wait in milliseconds after the worker is created.
 * @retval 0 The model and capture subscription are ready to receive frames.
 * @retval -ETIMEDOUT The wait expired and shutdown was requested; the worker may still be exiting.
 * @return Other negative values indicate startup failure or cancellation.
 */
int im_va_kws_start(unsigned int timeout_ms);
/** @brief Stop keyword spotting and wait for the worker to exit.
 * @return 0 when stopped, or -ETIMEDOUT if the worker is still exiting.
 */
int im_va_kws_stop(void);

/** @brief Callbacks for keyword spotting and the voice backend. */
typedef struct {
    /**
     * @brief Notify the backend that wake-up is complete.
     *
     * Invoked after the prompt ends, or when no prompt can be played.
     * @param user_data Callback context supplied at registration.
     */
    void (*on_wakeup_response_play_end)(void *user_data);

    /**
     * @brief Receive raw microphone PCM from the KWS task.
     * @param frame PCM buffer valid only during the callback. This is not the 3A detection stream.
     * @param bytes Number of PCM bytes.
     * @param user_data Callback context supplied at registration.
     */
    void (*on_audio_frame)(uint8_t *frame, int bytes, void *user_data);
} ai_assistant_kws_core_ops_t;

/**
 * @brief Install or detach the keyword spotting callback table.
 * @param callbacks Static callback table, or NULL to detach it.
 * @param user_data Context passed to each callback.
 */
void im_va_kws_set_callbacks(const ai_assistant_kws_core_ops_t *callbacks, void *user_data);

#endif
