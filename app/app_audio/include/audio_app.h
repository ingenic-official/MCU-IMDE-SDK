/**
 * @file audio_app.h
 * @brief Audio application lifecycle and status.
 */

#ifndef __AUDIO_APP_H__
#define __AUDIO_APP_H__

#include <stdbool.h>

/**
 * @brief Start the audio application and initialize its services.
 * @return 0 on success, -1 if already active, or an error from acquiring the shared audio backend.
 */
int im_audio_app_start(void);
/**
 * @brief Stop the audio application and release its audio resources.
 * @return 0 on success or if already stopped, or an error code if shutdown must be retried.
 */
int im_audio_app_stop(void);
/**
 * @brief Check whether the audio application is active or stopping.
 * @return true while active or stopping; false when idle.
 */
bool im_audio_app_is_busy(void);

#endif /* __AUDIO_APP_H__ */
