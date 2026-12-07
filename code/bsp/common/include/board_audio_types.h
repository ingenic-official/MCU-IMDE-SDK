/**
 * @file board_audio_types.h
 * @brief Board-declared audio resources and fixed signal connections.
 *
 * This header is intentionally middleware-independent: it only describes the
 * audio hardware a board carries. Consumers that build Audio Core additionally use
 * im_audio_device.h for the device table; consumers that only use a codec
 * device or controller driver do not need Audio Core types at all.
 */
#ifndef BOARD_AUDIO_TYPES_H
#define BOARD_AUDIO_TYPES_H

#include <stdint.h>

#include "im_gpio.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Controller types that may appear in one board audio connection. */
typedef enum {
    BOARD_AUDIO_CONTROLLER_AIC = 0U,
    BOARD_AUDIO_CONTROLLER_PWMA,
} board_audio_controller_type_t;

/** @brief Codec endpoint types that may appear in one board connection. */
typedef enum {
    BOARD_AUDIO_CODEC_NONE = 0U,
    BOARD_AUDIO_CODEC_ES8311,
    BOARD_AUDIO_CODEC_ICODEC,
} board_audio_codec_type_t;

/** @brief Physical controller streams exposed by one fixed board connection. */
#define BOARD_AUDIO_DIRECTION_PLAYBACK (1UL << 0U)
#define BOARD_AUDIO_DIRECTION_CAPTURE  (1UL << 1U)
#define BOARD_AUDIO_DIRECTION_LOOP     (1UL << 2U)

/** @brief Immutable board resources for one ES8311 instance. */
typedef struct {
    im_gpio_signal_t gpio_i2c_scl;
    im_gpio_signal_t gpio_i2c_sda;
    im_gpio_signal_t speaker_enable;
    uint8_t i2c_address;
    uint8_t initial_adc_gain_code;
    uint8_t initial_dac_gain_code;
} board_audio_es8311_resource_t;

#ifdef __cplusplus
}
#endif

#endif /* BOARD_AUDIO_TYPES_H */
