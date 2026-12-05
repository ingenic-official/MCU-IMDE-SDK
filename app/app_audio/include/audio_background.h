#ifndef __AUDIO_BACKGROUND_H__
#define __AUDIO_BACKGROUND_H__

#define AUDIO_PCM_FILE_PATH "/fs/audio/pcm/mono_s16le_16000.pcm"

typedef enum audio_bg_play_state {
    BG_PLAY_STOPPED = 0,
    BG_PLAY_PLAYING
} audio_bg_play_state_t;

audio_bg_play_state_t audio_get_bg_play_state(void);
void audio_set_bg_play_state(audio_bg_play_state_t state);
int im_audio_background_start(void);
int im_audio_background_stop(void);

#endif /* __AUDIO_BACKGROUND_H__ */
