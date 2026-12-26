/** @file ai_assistant_audio_backend.h
 * @brief Shared audio backend lifecycle and ownership interfaces.
 */
#ifndef IM_AI_ASSISTANT_AUDIO_BACKEND_H
#define IM_AI_ASSISTANT_AUDIO_BACKEND_H

#include <stdbool.h>

/**
 * @brief Request asynchronous startup of the assistant audio backend.
 * @retval 0 The request was accepted, startup is in progress, or the backend is ready for reuse.
 * @retval -EBUSY The backend cannot start in its current state.
 * @retval -ENOMEM The background task could not be created.
 * @note This function does not wait for KWS readiness or cloud connectivity.
 */
int im_ai_assistant_audio_backend_start(void);

/**
 * @brief Release the assistant reference and wait for cancellation or cleanup.
 * @retval 0 The reference was released successfully.
 * @return A nonzero error indicates that resources must not be reassigned. The caller may retry.
 * @warning Do not call from the UI thread.
 */
int im_ai_assistant_audio_backend_stop(void);

/**
 * @brief Check whether the Audio page can reuse the assistant backend.
 * @return true if ready for reuse; false if unavailable or awaiting cleanup.
 */
bool im_ai_assistant_audio_is_owned(void);

/**
 * @brief Acquire a backend reference for the Audio page.
 * @return 0 on success or a nonzero error code.
 */
int im_ai_assistant_audio_acquire_for_page(void);
/** @brief Release the Audio page reference after stopping page-specific recording and playback.
 * @return 0 on success or a nonzero cleanup error.
 */
int im_ai_assistant_audio_release_for_page(void);

#endif /* IM_AI_ASSISTANT_AUDIO_BACKEND_H */
