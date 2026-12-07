#ifndef AUDIO_INTERNAL_H
#define AUDIO_INTERNAL_H

#include "im_error.h"
#include "im_types.h"

void audio_stream_pool_reset(void);
uint32_t audio_stream_open_count_get(void);
/** Deinitialize every board-declared device and its shared endpoints. */
error_code_t audio_devices_deinit(void);

#endif /* AUDIO_INTERNAL_H */
