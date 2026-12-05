#include "audio_codec.h"

#include "im_check.h"

static bool audio_codec_stream_is_valid(audio_codec_stream_t stream)
{
    return (stream == AUDIO_CODEC_STREAM_PLAYBACK) ||
           (stream == AUDIO_CODEC_STREAM_CAPTURE);
}

static bool audio_codec_gain_domain_is_valid(im_audio_gain_domain_t domain)
{
    return (domain == IM_AUDIO_GAIN_ANALOG) ||
           (domain == IM_AUDIO_GAIN_DIGITAL);
}

static bool audio_codec_gain_unit_is_valid(im_audio_gain_unit_t unit)
{
    return (unit == IM_AUDIO_GAIN_UNIT_RAW) ||
           (unit == IM_AUDIO_GAIN_UNIT_CENTI_DB);
}

static bool audio_codec_state_is_valid(audio_codec_state_t state)
{
    return (uint32_t)state <= (uint32_t)AUDIO_CODEC_STATE_ERROR;
}

static bool audio_codec_device_is_valid(const audio_codec_device_t *codec)
{
    return (codec != NULL) && (codec->name != NULL) &&
           (codec->ops != NULL) && (codec->capabilities != NULL) &&
           (codec->ops->init != NULL) && (codec->ops->deinit != NULL) &&
           (codec->ops->configure_dai != NULL) &&
           (codec->ops->enable != NULL) && (codec->ops->disable != NULL) &&
           audio_codec_state_is_valid(codec->state);
}

static const audio_codec_stream_capability_t *audio_codec_stream_capability_get(const audio_codec_device_t *codec,
                                                                                audio_codec_stream_t stream)
{
    if (stream == AUDIO_CODEC_STREAM_PLAYBACK) {
        return &codec->capabilities->playback;
    }

    return &codec->capabilities->capture;
}

static const im_audio_gain_capability_t *audio_codec_stream_gain_capability_get(const audio_codec_stream_capability_t *capability,
                                                                                im_audio_gain_domain_t domain)
{
    return (domain == IM_AUDIO_GAIN_ANALOG) ?
           &capability->analog_gain : &capability->digital_gain;
}

static uint16_t audio_codec_sample_rate_mask_get(uint32_t sample_rate_hz)
{
    switch (sample_rate_hz) {
    case 5512U:
        return AUDIO_CODEC_RATE_MASK_5512;
    case 8000U:
        return AUDIO_CODEC_RATE_MASK_8000;
    case 11025U:
        return AUDIO_CODEC_RATE_MASK_11025;
    case 12000U:
        return AUDIO_CODEC_RATE_MASK_12000;
    case 16000U:
        return AUDIO_CODEC_RATE_MASK_16000;
    case 22050U:
        return AUDIO_CODEC_RATE_MASK_22050;
    case 24000U:
        return AUDIO_CODEC_RATE_MASK_24000;
    case 32000U:
        return AUDIO_CODEC_RATE_MASK_32000;
    case 44100U:
        return AUDIO_CODEC_RATE_MASK_44100;
    case 48000U:
        return AUDIO_CODEC_RATE_MASK_48000;
    case 64000U:
        return AUDIO_CODEC_RATE_MASK_64000;
    case 88200U:
        return AUDIO_CODEC_RATE_MASK_88200;
    case 96000U:
        return AUDIO_CODEC_RATE_MASK_96000;
    case 176400U:
        return AUDIO_CODEC_RATE_MASK_176400;
    case 192000U:
        return AUDIO_CODEC_RATE_MASK_192000;
    default:
        return 0U;
    }
}

static uint8_t audio_codec_sample_width_mask_get(uint8_t sample_width_bits)
{
    switch (sample_width_bits) {
    case 8U:
        return AUDIO_CODEC_WIDTH_MASK_8;
    case 16U:
        return AUDIO_CODEC_WIDTH_MASK_16;
    case 18U:
        return AUDIO_CODEC_WIDTH_MASK_18;
    case 20U:
        return AUDIO_CODEC_WIDTH_MASK_20;
    case 24U:
        return AUDIO_CODEC_WIDTH_MASK_24;
    case 32U:
        return AUDIO_CODEC_WIDTH_MASK_32;
    default:
        return 0U;
    }
}

static uint8_t audio_codec_channels_mask_get(uint8_t channels)
{
    switch (channels) {
    case 1U:
        return AUDIO_CODEC_CHANNELS_MASK_MONO;
    case 2U:
        return AUDIO_CODEC_CHANNELS_MASK_STEREO;
    default:
        return 0U;
    }
}

static bool audio_codec_dai_config_is_valid(const audio_codec_dai_config_t *config)
{
    return (config != NULL) &&
           ((uint32_t)config->format <=
            (uint32_t)AUDIO_CODEC_DAI_FORMAT_PCM_B) &&
           (audio_codec_sample_rate_mask_get(config->sample_rate_hz) != 0U) &&
           (audio_codec_sample_width_mask_get(config->sample_width_bits) != 0U) &&
           (audio_codec_channels_mask_get(config->channels) != 0U) &&
           ((uint32_t)config->bit_clock_role <=
            (uint32_t)AUDIO_CODEC_CLOCK_MASTER) &&
           ((uint32_t)config->frame_clock_role <=
            (uint32_t)AUDIO_CODEC_CLOCK_MASTER) &&
           ((uint32_t)config->bit_clock_polarity <=
            (uint32_t)AUDIO_CODEC_CLOCK_POLARITY_INVERTED) &&
           ((uint32_t)config->frame_clock_polarity <=
            (uint32_t)AUDIO_CODEC_CLOCK_POLARITY_INVERTED) &&
           ((uint32_t)config->channel_order <=
            (uint32_t)AUDIO_CODEC_CHANNEL_RIGHT_FIRST);
}

static bool audio_codec_dai_config_is_supported(const audio_codec_stream_capability_t *capability,
                                                const audio_codec_dai_config_t *config)
{
    uint8_t format_mask =
        (uint8_t)(1U << (uint32_t)config->format);
    uint16_t sample_rate_mask =
        audio_codec_sample_rate_mask_get(config->sample_rate_hz);
    uint8_t sample_width_mask =
        audio_codec_sample_width_mask_get(config->sample_width_bits);
    uint8_t channels_mask = audio_codec_channels_mask_get(config->channels);
    uint8_t bit_clock_role_mask =
        (uint8_t)(1U << (uint32_t)config->bit_clock_role);
    uint8_t frame_clock_role_mask =
        (uint8_t)(1U << (uint32_t)config->frame_clock_role);
    uint8_t bit_clock_polarity_mask =
        (uint8_t)(1U << (uint32_t)config->bit_clock_polarity);
    uint8_t frame_clock_polarity_mask =
        (uint8_t)(1U << (uint32_t)config->frame_clock_polarity);
    uint8_t channel_order_mask =
        (uint8_t)(1U << (uint32_t)config->channel_order);

    return ((capability->format_mask & format_mask) != 0U) &&
           ((capability->sample_rate_mask & sample_rate_mask) != 0U) &&
           ((capability->sample_width_mask & sample_width_mask) != 0U) &&
           ((capability->channels_mask & channels_mask) != 0U) &&
           ((capability->bit_clock_role_mask & bit_clock_role_mask) != 0U) &&
           ((capability->frame_clock_role_mask & frame_clock_role_mask) != 0U) &&
           ((capability->bit_clock_polarity_mask &
             bit_clock_polarity_mask) != 0U) &&
           ((capability->frame_clock_polarity_mask &
             frame_clock_polarity_mask) != 0U) &&
           ((capability->channel_order_mask & channel_order_mask) != 0U);
}

static bool audio_codec_stream_is_supported(const audio_codec_device_t *codec,
                                            audio_codec_stream_t stream)
{
    return (codec->capabilities->stream_mask & (uint32_t)stream) != 0U;
}

error_code_t audio_codec_init(audio_codec_device_t *codec)
{
    error_code_t ret;

    IM_PARAM_CHECK(audio_codec_device_is_valid(codec));

    if (codec->state != AUDIO_CODEC_STATE_RESET) {
        return IM_ERR_BUSY;
    }

    ret = codec->ops->init(codec);
    if (ret != IM_OK) {
        return ret;
    }

    codec->active_stream_mask = 0U;
    codec->state = AUDIO_CODEC_STATE_READY;

    return IM_OK;
}

error_code_t audio_codec_deinit(audio_codec_device_t *codec)
{
    error_code_t ret;

    IM_PARAM_CHECK(audio_codec_device_is_valid(codec));

    if (codec->state == AUDIO_CODEC_STATE_RESET) {
        return IM_OK;
    }
    if (codec->active_stream_mask != 0U) {
        return IM_ERR_BUSY;
    }

    ret = codec->ops->deinit(codec);
    if (ret != IM_OK) {
        codec->state = AUDIO_CODEC_STATE_ERROR;
        return ret;
    }

    codec->state = AUDIO_CODEC_STATE_RESET;

    return IM_OK;
}

error_code_t audio_codec_configure_dai(audio_codec_device_t *codec,
                                       audio_codec_stream_t stream,
                                       const audio_codec_dai_config_t *config)
{
    const audio_codec_stream_capability_t *capability;

    IM_PARAM_CHECK(audio_codec_device_is_valid(codec));
    IM_PARAM_CHECK(audio_codec_stream_is_valid(stream));
    IM_PARAM_CHECK(audio_codec_dai_config_is_valid(config));

    if (codec->state != AUDIO_CODEC_STATE_READY) {
        return IM_ERR_NOT_READY;
    }
    if (!audio_codec_stream_is_supported(codec, stream)) {
        return IM_ERR_UNSUPPORTED;
    }
    if ((codec->active_stream_mask & (uint32_t)stream) != 0U) {
        return IM_ERR_BUSY;
    }

    capability = audio_codec_stream_capability_get(codec, stream);
    if (!audio_codec_dai_config_is_supported(capability, config)) {
        return IM_ERR_UNSUPPORTED;
    }

    return codec->ops->configure_dai(codec, stream, config);
}

error_code_t audio_codec_enable(audio_codec_device_t *codec,
                                audio_codec_stream_t stream)
{
    error_code_t ret;

    IM_PARAM_CHECK(audio_codec_device_is_valid(codec));
    IM_PARAM_CHECK(audio_codec_stream_is_valid(stream));

    if (codec->state != AUDIO_CODEC_STATE_READY) {
        return IM_ERR_NOT_READY;
    }
    if (!audio_codec_stream_is_supported(codec, stream)) {
        return IM_ERR_UNSUPPORTED;
    }
    if ((codec->active_stream_mask & (uint32_t)stream) != 0U) {
        return IM_ERR_BUSY;
    }

    ret = codec->ops->enable(codec, stream);
    if (ret != IM_OK) {
        return ret;
    }

    codec->active_stream_mask |= (uint32_t)stream;

    return IM_OK;
}

error_code_t audio_codec_disable(audio_codec_device_t *codec,
                                 audio_codec_stream_t stream)
{
    error_code_t ret;

    IM_PARAM_CHECK(audio_codec_device_is_valid(codec));
    IM_PARAM_CHECK(audio_codec_stream_is_valid(stream));

    if (codec->state != AUDIO_CODEC_STATE_READY) {
        return IM_ERR_NOT_READY;
    }
    if (!audio_codec_stream_is_supported(codec, stream)) {
        return IM_ERR_UNSUPPORTED;
    }
    if ((codec->active_stream_mask & (uint32_t)stream) == 0U) {
        return IM_OK;
    }

    ret = codec->ops->disable(codec, stream);
    if (ret != IM_OK) {
        return ret;
    }

    codec->active_stream_mask &= ~(uint32_t)stream;

    return IM_OK;
}

error_code_t audio_codec_set_mute(audio_codec_device_t *codec,
                                  audio_codec_stream_t stream,
                                  bool mute)
{
    const audio_codec_stream_capability_t *capability;

    IM_PARAM_CHECK(audio_codec_device_is_valid(codec));
    IM_PARAM_CHECK(audio_codec_stream_is_valid(stream));

    if (codec->state != AUDIO_CODEC_STATE_READY) {
        return IM_ERR_NOT_READY;
    }
    if (!audio_codec_stream_is_supported(codec, stream)) {
        return IM_ERR_UNSUPPORTED;
    }

    capability = audio_codec_stream_capability_get(codec, stream);
    if (!capability->mute_supported || (codec->ops->set_mute == NULL)) {
        return IM_ERR_UNSUPPORTED;
    }

    return codec->ops->set_mute(codec, stream, mute);
}

error_code_t audio_codec_gain_capability_get(const audio_codec_device_t *codec,
                                             audio_codec_stream_t stream,
                                             im_audio_gain_domain_t domain,
                                             im_audio_gain_capability_t *capability_out)
{
    const audio_codec_stream_capability_t *capability;

    IM_PARAM_CHECK(audio_codec_device_is_valid(codec));
    IM_PARAM_CHECK(audio_codec_stream_is_valid(stream));
    IM_PARAM_CHECK(audio_codec_gain_domain_is_valid(domain));
    IM_PARAM_CHECK(capability_out != NULL);

    if (codec->state != AUDIO_CODEC_STATE_READY) {
        return IM_ERR_NOT_READY;
    }
    if (!audio_codec_stream_is_supported(codec, stream)) {
        return IM_ERR_UNSUPPORTED;
    }

    capability = audio_codec_stream_capability_get(codec, stream);
    *capability_out = *audio_codec_stream_gain_capability_get(capability,
                                                               domain);
    return IM_OK;
}

error_code_t audio_codec_set_gain(audio_codec_device_t *codec,
                                  audio_codec_stream_t stream,
                                  im_audio_gain_domain_t domain,
                                  im_audio_gain_unit_t unit,
                                  int32_t gain_value)
{
    const audio_codec_stream_capability_t *stream_capability;
    const im_audio_gain_capability_t *gain_capability;

    IM_PARAM_CHECK(audio_codec_device_is_valid(codec));
    IM_PARAM_CHECK(audio_codec_stream_is_valid(stream));
    IM_PARAM_CHECK(audio_codec_gain_domain_is_valid(domain));
    IM_PARAM_CHECK(audio_codec_gain_unit_is_valid(unit));

    if (codec->state != AUDIO_CODEC_STATE_READY) {
        return IM_ERR_NOT_READY;
    }
    if (!audio_codec_stream_is_supported(codec, stream)) {
        return IM_ERR_UNSUPPORTED;
    }
    if (codec->ops->set_gain == NULL) {
        return IM_ERR_UNSUPPORTED;
    }

    stream_capability = audio_codec_stream_capability_get(codec, stream);
    gain_capability = audio_codec_stream_gain_capability_get(stream_capability,
                                                              domain);
    if (unit == IM_AUDIO_GAIN_UNIT_RAW) {
        if (!gain_capability->raw_supported) {
            return IM_ERR_UNSUPPORTED;
        }
        if ((gain_value < (int32_t)gain_capability->raw_min_code) ||
            (gain_value > (int32_t)gain_capability->raw_max_code) ||
            (gain_capability->raw_step_code == 0U) ||
            (((gain_value - (int32_t)gain_capability->raw_min_code) %
              (int32_t)gain_capability->raw_step_code) != 0)) {
            return IM_ERR_INVALID_PARAM;
        }
    } else {
        if (!gain_capability->db_supported) {
            return IM_ERR_UNSUPPORTED;
        }
        if ((gain_value < gain_capability->min_cdb) ||
            (gain_value > gain_capability->max_cdb) ||
            (gain_capability->step_cdb <= 0) ||
            (((gain_value - gain_capability->min_cdb) %
              gain_capability->step_cdb) != 0)) {
            return IM_ERR_INVALID_PARAM;
        }
    }

    return codec->ops->set_gain(codec, stream, domain, unit, gain_value);
}
