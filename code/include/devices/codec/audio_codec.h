/**
 * @file audio_codec.h
 * @brief Common device interface for internal and external audio codecs.
 */
#ifndef AUDIO_CODEC_H
#define AUDIO_CODEC_H

#include "im_error.h"
#include "audio/audio_gain.h"
#include "im_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Audio path exposed by a codec device. */
typedef enum {
    AUDIO_CODEC_STREAM_PLAYBACK = (1UL << 0U),
    AUDIO_CODEC_STREAM_CAPTURE = (1UL << 1U),
} audio_codec_stream_t;

/** @brief Serial audio data format on the codec DAI. */
typedef enum {
    AUDIO_CODEC_DAI_FORMAT_I2S = 0U,
    AUDIO_CODEC_DAI_FORMAT_LEFT_JUSTIFIED,
    AUDIO_CODEC_DAI_FORMAT_RIGHT_JUSTIFIED,
    AUDIO_CODEC_DAI_FORMAT_PCM_A,
    AUDIO_CODEC_DAI_FORMAT_PCM_B,
} audio_codec_dai_format_t;

/** @brief Codec clock role for one DAI clock signal. */
typedef enum {
    AUDIO_CODEC_CLOCK_SLAVE = 0U,
    AUDIO_CODEC_CLOCK_MASTER,
} audio_codec_clock_role_t;

/** @brief Polarity of one codec DAI clock signal. */
typedef enum {
    AUDIO_CODEC_CLOCK_POLARITY_NORMAL = 0U,
    AUDIO_CODEC_CLOCK_POLARITY_INVERTED,
} audio_codec_clock_polarity_t;

/** @brief Logical channel order within one serial audio frame. */
typedef enum {
    AUDIO_CODEC_CHANNEL_LEFT_FIRST = 0U,
    AUDIO_CODEC_CHANNEL_RIGHT_FIRST,
} audio_codec_channel_order_t;

/** @brief Codec-side serial audio interface configuration. */
typedef struct {
    audio_codec_dai_format_t format;
    uint32_t sample_rate_hz;
    uint8_t sample_width_bits;
    uint8_t channels;
    audio_codec_clock_role_t bit_clock_role;
    audio_codec_clock_role_t frame_clock_role;
    audio_codec_clock_polarity_t bit_clock_polarity;
    audio_codec_clock_polarity_t frame_clock_polarity;
    audio_codec_channel_order_t channel_order;
} audio_codec_dai_config_t;

/** @name DAI format capability bits. */
/** @{ */
#define AUDIO_CODEC_FORMAT_MASK_I2S              ((uint8_t)(1U << (uint32_t)AUDIO_CODEC_DAI_FORMAT_I2S))
#define AUDIO_CODEC_FORMAT_MASK_LEFT_JUSTIFIED   ((uint8_t)(1U << (uint32_t)AUDIO_CODEC_DAI_FORMAT_LEFT_JUSTIFIED))
#define AUDIO_CODEC_FORMAT_MASK_RIGHT_JUSTIFIED  ((uint8_t)(1U << (uint32_t)AUDIO_CODEC_DAI_FORMAT_RIGHT_JUSTIFIED))
#define AUDIO_CODEC_FORMAT_MASK_PCM_A            ((uint8_t)(1U << (uint32_t)AUDIO_CODEC_DAI_FORMAT_PCM_A))
#define AUDIO_CODEC_FORMAT_MASK_PCM_B            ((uint8_t)(1U << (uint32_t)AUDIO_CODEC_DAI_FORMAT_PCM_B))
/** @} */

/** @name Sample-rate capability bits. */
/** @{ */
#define AUDIO_CODEC_RATE_MASK_8000   ((uint16_t)(1U << 0U))
#define AUDIO_CODEC_RATE_MASK_12000  ((uint16_t)(1U << 1U))
#define AUDIO_CODEC_RATE_MASK_16000  ((uint16_t)(1U << 2U))
#define AUDIO_CODEC_RATE_MASK_24000  ((uint16_t)(1U << 3U))
#define AUDIO_CODEC_RATE_MASK_32000  ((uint16_t)(1U << 4U))
#define AUDIO_CODEC_RATE_MASK_44100  ((uint16_t)(1U << 5U))
#define AUDIO_CODEC_RATE_MASK_48000  ((uint16_t)(1U << 6U))
#define AUDIO_CODEC_RATE_MASK_96000  ((uint16_t)(1U << 7U))
#define AUDIO_CODEC_RATE_MASK_5512   ((uint16_t)(1U << 8U))
#define AUDIO_CODEC_RATE_MASK_11025  ((uint16_t)(1U << 9U))
#define AUDIO_CODEC_RATE_MASK_22050  ((uint16_t)(1U << 10U))
#define AUDIO_CODEC_RATE_MASK_64000  ((uint16_t)(1U << 11U))
#define AUDIO_CODEC_RATE_MASK_88200  ((uint16_t)(1U << 12U))
#define AUDIO_CODEC_RATE_MASK_176400 ((uint16_t)(1U << 13U))
#define AUDIO_CODEC_RATE_MASK_192000 ((uint16_t)(1U << 14U))
/** @} */

/** @name Sample-width capability bits. */
/** @{ */
#define AUDIO_CODEC_WIDTH_MASK_8  ((uint8_t)(1U << 0U))
#define AUDIO_CODEC_WIDTH_MASK_16 ((uint8_t)(1U << 1U))
#define AUDIO_CODEC_WIDTH_MASK_18 ((uint8_t)(1U << 2U))
#define AUDIO_CODEC_WIDTH_MASK_20 ((uint8_t)(1U << 3U))
#define AUDIO_CODEC_WIDTH_MASK_24 ((uint8_t)(1U << 4U))
#define AUDIO_CODEC_WIDTH_MASK_32 ((uint8_t)(1U << 5U))
/** @} */

/** @name Channel-count capability bits. */
/** @{ */
#define AUDIO_CODEC_CHANNELS_MASK_MONO   ((uint8_t)(1U << 0U))
#define AUDIO_CODEC_CHANNELS_MASK_STEREO ((uint8_t)(1U << 1U))
/** @} */

/** @name Clock-role capability bits. */
/** @{ */
#define AUDIO_CODEC_CLOCK_MASK_SLAVE    ((uint8_t)(1U << (uint32_t)AUDIO_CODEC_CLOCK_SLAVE))
#define AUDIO_CODEC_CLOCK_MASK_MASTER   ((uint8_t)(1U << (uint32_t)AUDIO_CODEC_CLOCK_MASTER))
/** @} */

/** @name Clock-polarity capability bits. */
/** @{ */
#define AUDIO_CODEC_CLOCK_POLARITY_MASK_NORMAL   ((uint8_t)(1U << (uint32_t)AUDIO_CODEC_CLOCK_POLARITY_NORMAL))
#define AUDIO_CODEC_CLOCK_POLARITY_MASK_INVERTED ((uint8_t)(1U << (uint32_t)AUDIO_CODEC_CLOCK_POLARITY_INVERTED))
/** @} */

/** @name Channel-order capability bits. */
/** @{ */
#define AUDIO_CODEC_ORDER_MASK_LEFT_FIRST    ((uint8_t)(1U << (uint32_t)AUDIO_CODEC_CHANNEL_LEFT_FIRST))
#define AUDIO_CODEC_ORDER_MASK_RIGHT_FIRST   ((uint8_t)(1U << (uint32_t)AUDIO_CODEC_CHANNEL_RIGHT_FIRST))
/** @} */

/** @brief Capabilities for one codec stream direction. */
typedef struct {
    uint8_t format_mask;
    uint16_t sample_rate_mask;
    uint8_t sample_width_mask;
    uint8_t channels_mask;
    uint8_t bit_clock_role_mask;
    uint8_t frame_clock_role_mask;
    uint8_t bit_clock_polarity_mask;
    uint8_t frame_clock_polarity_mask;
    uint8_t channel_order_mask;
    bool mute_supported;
    im_audio_gain_capability_t analog_gain;
    im_audio_gain_capability_t digital_gain;
} audio_codec_stream_capability_t;

/** @brief Capabilities of one physical codec device. */
typedef struct {
    uint32_t stream_mask;
    audio_codec_stream_capability_t playback;
    audio_codec_stream_capability_t capture;
} audio_codec_capabilities_t;

/** @brief Common codec device lifecycle state. */
typedef enum {
    AUDIO_CODEC_STATE_RESET = 0U,
    AUDIO_CODEC_STATE_READY,
    AUDIO_CODEC_STATE_ERROR,
} audio_codec_state_t;

typedef struct audio_codec_device audio_codec_device_t;

/** @brief Hardware operations implemented by a concrete codec device. */
typedef struct {
    error_code_t (*init)(audio_codec_device_t *codec);
    error_code_t (*deinit)(audio_codec_device_t *codec);
    error_code_t (*configure_dai)(audio_codec_device_t *codec,
                                  audio_codec_stream_t stream,
                                  const audio_codec_dai_config_t *config);
    error_code_t (*enable)(audio_codec_device_t *codec,
                           audio_codec_stream_t stream);
    error_code_t (*disable)(audio_codec_device_t *codec,
                            audio_codec_stream_t stream);
    error_code_t (*set_mute)(audio_codec_device_t *codec,
                             audio_codec_stream_t stream,
                             bool mute);
    error_code_t (*set_gain)(audio_codec_device_t *codec,
                             audio_codec_stream_t stream,
                             im_audio_gain_domain_t domain,
                             im_audio_gain_unit_t unit,
                             int32_t gain_value);
} audio_codec_ops_t;

/** @brief Caller-owned runtime object for one physical codec. */
struct audio_codec_device {
    const char *name;
    const audio_codec_ops_t *ops;
    const audio_codec_capabilities_t *capabilities;
    void *driver_data;
    audio_codec_state_t state;
    uint32_t active_stream_mask;
};

/**
 * Initialize the codec hardware and enter READY state.
 * @note A concrete device performs reset and static base configuration here.
 *       It must leave every externally visible audio path quiet; directional
 *       analog paths and gains belong to audio_codec_enable().
 */
error_code_t audio_codec_init(audio_codec_device_t *codec);

/**
 * Deinitialize an idle codec and return it to RESET state.
 * A hardware deinitialization failure moves the device to ERROR; deinit may be
 * called again from ERROR to retry cleanup.
 */
error_code_t audio_codec_deinit(audio_codec_device_t *codec);

/**
 * Configure one inactive codec stream's serial audio interface.
 * @note This selects DAI format and clocks only. It must not begin sample
 *       transfer or make an analog path audible.
 */
error_code_t audio_codec_configure_dai(audio_codec_device_t *codec,
                                       audio_codec_stream_t stream,
                                       const audio_codec_dai_config_t *config);

/**
 * Prepare and enable one codec playback or capture path.
 * @note A device may perform bounded analog settling here. The audio link
 *       calls capture enable before starting its controller, and playback
 *       enable after the controller has a primed data path.
 */
error_code_t audio_codec_enable(audio_codec_device_t *codec,
                                audio_codec_stream_t stream);

/**
 * Disable one codec playback or capture path and return it to a quiet,
 * re-enableable state. Final device power-down belongs to deinit().
 */
error_code_t audio_codec_disable(audio_codec_device_t *codec,
                                 audio_codec_stream_t stream);

/** Set one codec stream's mute state when supported. */
error_code_t audio_codec_set_mute(audio_codec_device_t *codec,
                                  audio_codec_stream_t stream,
                                  bool mute);

/** Query one stream direction's analog or digital gain capability. */
error_code_t audio_codec_gain_capability_get(const audio_codec_device_t *codec,
                                             audio_codec_stream_t stream,
                                             im_audio_gain_domain_t domain,
                                             im_audio_gain_capability_t *capability_out);

/**
 * Set one stream direction's gain in a supported unit.
 * @note RAW values are device register codes. CENTI_DB is valid only when
 *       the device reports @c db_supported for this stream and domain.
 * @note An active stream applies the change immediately when the device
 *       permits it; an inactive stream stores it for the next enable.
 */
error_code_t audio_codec_set_gain(audio_codec_device_t *codec,
                                  audio_codec_stream_t stream,
                                  im_audio_gain_domain_t domain,
                                  im_audio_gain_unit_t unit,
                                  int32_t gain_value);

#ifdef __cplusplus
}
#endif

#endif /* AUDIO_CODEC_H */
