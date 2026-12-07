/**
 * @file im_audio_dai_types.h
 * @brief Common audio DAI types shared by middleware adapters and links.
 */
#ifndef IM_AUDIO_DAI_TYPES_H
#define IM_AUDIO_DAI_TYPES_H

#include "im_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Middleware audio stream selection.
 * @note Values are bit flags and may be combined in capability or active masks.
 *       LOOP is a controller-local playback reference and has no codec stream.
 */
typedef enum {
    IM_AUDIO_STREAM_PLAYBACK = (1UL << 0U),
    IM_AUDIO_STREAM_CAPTURE = (1UL << 1U),
    IM_AUDIO_STREAM_LOOP = (1UL << 2U),
} im_audio_stream_t;

/** @brief Serial audio data format used by one middleware DAI link. */
typedef enum {
    IM_AUDIO_DAI_FORMAT_I2S = 0U,
    IM_AUDIO_DAI_FORMAT_LEFT_JUSTIFIED,
    IM_AUDIO_DAI_FORMAT_RIGHT_JUSTIFIED,
    IM_AUDIO_DAI_FORMAT_PCM_A,
    IM_AUDIO_DAI_FORMAT_PCM_B,
} im_audio_dai_format_t;

/**
 * @brief Codec-side role for one DAI clock signal.
 * @note CODEC_SLAVE receives the selected BCLK or frame clock signal;
 *       CODEC_MASTER drives it. This role does not describe the MCLK source.
 */
typedef enum {
    IM_AUDIO_DAI_CLOCK_CODEC_SLAVE = 0U,
    IM_AUDIO_DAI_CLOCK_CODEC_MASTER,
} im_audio_dai_clock_role_t;

/**
 * @brief Normal or inverted polarity for one DAI clock signal.
 * @note This applies only to BCLK or frame clock, not internal codec clocks.
 */
typedef enum {
    IM_AUDIO_DAI_CLOCK_POLARITY_NORMAL = 0U,
    IM_AUDIO_DAI_CLOCK_POLARITY_INVERTED,
} im_audio_dai_clock_polarity_t;

/** @brief Logical channel mapped to the first active DAI frame slot. */
typedef enum {
    IM_AUDIO_DAI_CHANNEL_ORDER_LEFT_FIRST = 0U,
    IM_AUDIO_DAI_CHANNEL_ORDER_RIGHT_FIRST,
} im_audio_dai_channel_order_t;

/** @brief Standard audio sample rate expressed by its actual frequency in Hz. */
typedef enum {
    IM_AUDIO_SAMPLE_RATE_5512_HZ = 5512U,
    IM_AUDIO_SAMPLE_RATE_8000_HZ = 8000U,
    IM_AUDIO_SAMPLE_RATE_11025_HZ = 11025U,
    IM_AUDIO_SAMPLE_RATE_12000_HZ = 12000U,
    IM_AUDIO_SAMPLE_RATE_16000_HZ = 16000U,
    IM_AUDIO_SAMPLE_RATE_22050_HZ = 22050U,
    IM_AUDIO_SAMPLE_RATE_24000_HZ = 24000U,
    IM_AUDIO_SAMPLE_RATE_32000_HZ = 32000U,
    IM_AUDIO_SAMPLE_RATE_44100_HZ = 44100U,
    IM_AUDIO_SAMPLE_RATE_48000_HZ = 48000U,
    IM_AUDIO_SAMPLE_RATE_64000_HZ = 64000U,
    IM_AUDIO_SAMPLE_RATE_88200_HZ = 88200U,
    IM_AUDIO_SAMPLE_RATE_96000_HZ = 96000U,
    IM_AUDIO_SAMPLE_RATE_176400_HZ = 176400U,
    IM_AUDIO_SAMPLE_RATE_192000_HZ = 192000U,
} im_audio_sample_rate_t;

/** @brief Valid bits in one audio sample. */
typedef enum {
    IM_AUDIO_SAMPLE_WIDTH_8_BITS = 8U,
    IM_AUDIO_SAMPLE_WIDTH_16_BITS = 16U,
    IM_AUDIO_SAMPLE_WIDTH_18_BITS = 18U,
    IM_AUDIO_SAMPLE_WIDTH_20_BITS = 20U,
    IM_AUDIO_SAMPLE_WIDTH_24_BITS = 24U,
    IM_AUDIO_SAMPLE_WIDTH_32_BITS = 32U,
} im_audio_sample_width_t;

/** @brief Audio stream format shared by serial DAI and PWMA controllers. */
typedef struct {
    /** Actual sample rate. */
    im_audio_sample_rate_t sample_rate;
    /** Number of valid bits in each sample. */
    im_audio_sample_width_t sample_width;
    /** Number of logical audio channels. */
    uint8_t channels;
} im_audio_stream_format_t;

/** @brief Physical serial-bus configuration shared by a linked DAI pair. */
typedef struct {
    /** Serial frame format. */
    im_audio_dai_format_t format;
    /** Codec-side BCLK role. */
    im_audio_dai_clock_role_t bit_clock_role;
    /** Codec-side frame-clock role. */
    im_audio_dai_clock_role_t frame_clock_role;
    /** BCLK polarity relative to the selected frame format. */
    im_audio_dai_clock_polarity_t bit_clock_polarity;
    /** Frame-clock polarity relative to the selected frame format. */
    im_audio_dai_clock_polarity_t frame_clock_polarity;
    /** Logical channel mapped to the first active frame slot. */
    im_audio_dai_channel_order_t channel_order;
    /** Set when the codec's register and clock domain comes from the SoC audio clock. */
    bool codec_clock_from_soc;
} im_audio_dai_bus_config_t;

/** @brief Complete runtime configuration of one serial audio DAI link. */
typedef struct {
    /** Sample rate, width, and channel count. */
    im_audio_stream_format_t stream_format;
    /** Physical serial-bus configuration of the linked endpoints. */
    im_audio_dai_bus_config_t bus;
} im_audio_dai_config_t;

#ifdef __cplusplus
}
#endif

#endif /* IM_AUDIO_DAI_TYPES_H */
