/**
 * @file audio_background.h
 * @brief Background PCM playback controls.
 */

#ifndef __AUDIO_BACKGROUND_H__
#define __AUDIO_BACKGROUND_H__

/** @brief Filesystem path to the bundled background PCM track. */
#define AUDIO_PCM_FILE_PATH "/fs/audio/pcm/mono_s16le_16000.pcm"

/** @brief Requested background playback state. */
typedef enum audio_bg_play_state {
    BG_PLAY_STOPPED = 0, /**< Pause playback or keep it idle. */
    BG_PLAY_PLAYING /**< Play or resume the track. */
} audio_bg_play_state_t;

/** @brief Return the requested background playback state. */
audio_bg_play_state_t audio_get_bg_play_state(void);
/**
 * @brief Request a background playback state change.
 * @param state State for the playback worker to apply.
 */
void audio_set_bg_play_state(audio_bg_play_state_t state);
/**
 * @brief Start the background playback worker.
 * @return 0 on success or -1 on failure.
 */
int im_audio_background_start(void);
/**
 * @brief Stop the background playback worker and close its player task.
 * @return 0 on success or an error code if waiting for the worker or closing the task fails.
 */
int im_audio_background_stop(void);

#endif /* __AUDIO_BACKGROUND_H__ */
