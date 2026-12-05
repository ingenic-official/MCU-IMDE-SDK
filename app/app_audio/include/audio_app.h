#ifndef __AUDIO_APP_H__
#define __AUDIO_APP_H__

#include <stdbool.h>

int im_audio_app_start(void);
int im_audio_app_stop(void);
bool im_audio_app_is_busy(void);

#endif /* __AUDIO_APP_H__ */
