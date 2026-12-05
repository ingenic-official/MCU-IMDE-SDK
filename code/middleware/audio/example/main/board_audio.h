/**
 * @file board_audio.h
 * @brief Board audio assembly supplied by the Audio Core example.
 */
#ifndef AUDIO_EXAMPLE_BOARD_AUDIO_H
#define AUDIO_EXAMPLE_BOARD_AUDIO_H

#include "im_audio_device.h"
#include "im_error.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Register the example-owned AIC, ES8311, PWMA, and DMA resources. */
error_code_t board_audio_register(void);

/** Return the immutable device table used by the example. */
const board_audio_config_t *board_audio_config_get(void);

#ifdef __cplusplus
}
#endif

#endif /* AUDIO_EXAMPLE_BOARD_AUDIO_H */
