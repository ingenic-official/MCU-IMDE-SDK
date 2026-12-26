#include "codec_es8311.h"

#include "im_check.h"
#include "im_log.h"
#include "im_time.h"
#include "im_utils.h"

#include "es8311_regs.h"

#define CODEC_ES8311_INIT_DELAY_MS          (10U)
#define CODEC_ES8311_SHUTDOWN_DELAY_MS      (10U)
#define CODEC_ES8311_I2C_TIMEOUT_MS         (20U)
#define CODEC_ES8311_CAPTURE_SETTLE_DELAY_MS (10U)

typedef struct {
    uint8_t reg;
    uint8_t value;
} codec_es8311_reg_value_t;

/* Static configuration is applied after each digital shutdown. Gain and mute
 * state deliberately remain outside this sequence and belong to stream control. */
static const codec_es8311_reg_value_t s_codec_es8311_static_config_sequence[] = {
    {ES8311_REG_GP_45, 0x00U},
    {ES8311_REG_CLK_MANAGER_01, 0x30U},
    {ES8311_REG_CLK_MANAGER_02, 0x10U},
    {ES8311_REG_CLK_MANAGER_02, 0x00U},
    {ES8311_REG_CLK_MANAGER_03, 0x10U},
    {ES8311_REG_ADC_16, 0x24U},
    {ES8311_REG_CLK_MANAGER_04, 0x10U},
    {ES8311_REG_CLK_MANAGER_05, 0x00U},
    {ES8311_REG_SYSTEM_0B, 0x00U},
    {ES8311_REG_SYSTEM_0C, 0x00U},
    {ES8311_REG_SYSTEM_10, 0x1FU},
    {ES8311_REG_SYSTEM_11, 0x7FU},
    {ES8311_REG_RESET, 0x80U},
    {ES8311_REG_SYSTEM_0D, 0x01U},
    {ES8311_REG_CLK_MANAGER_01, 0x3FU},
    {ES8311_REG_SYSTEM_14, 0x10U},
    {ES8311_REG_SYSTEM_12, 0x00U},
    {ES8311_REG_SYSTEM_13, 0x00U},
    {ES8311_REG_SDP_INPUT, ES8311_SDP_WORD_LENGTH_16},
    {ES8311_REG_SDP_OUTPUT, ES8311_SDP_WORD_LENGTH_16},
    {ES8311_REG_SYSTEM_0E, 0x02U},
    {ES8311_REG_SYSTEM_0F, 0x44U},
    {ES8311_REG_ADC_15, 0x00U},
    {ES8311_REG_ADC_1B, 0x0AU},
    {ES8311_REG_ADC_1C, 0x6AU},
    {ES8311_REG_DAC_37, 0x08U},
    {ES8311_REG_GPIO_44, 0x00U},
};

static const codec_es8311_reg_value_t
    s_codec_es8311_shutdown_begin_sequence[] = {
    {ES8311_REG_SYSTEM_0E, 0xFFU},
    {ES8311_REG_SYSTEM_12, 0x02U},
    {ES8311_REG_SYSTEM_14, 0x00U},
    {ES8311_REG_SYSTEM_0D, 0xFCU},
    {ES8311_REG_ADC_15, 0x00U},
    {ES8311_REG_DAC_37, 0x08U},
    {ES8311_REG_CLK_MANAGER_02, 0x10U},
    {ES8311_REG_RESET, 0x00U},
};

static const codec_es8311_reg_value_t
    s_codec_es8311_shutdown_finish_sequence[] = {
    {ES8311_REG_RESET, 0x1FU},
    {ES8311_REG_CLK_MANAGER_01, 0x30U},
    {ES8311_REG_CLK_MANAGER_01, 0x00U},
    {ES8311_REG_GP_45, 0x00U},
    {ES8311_REG_SYSTEM_0D, 0xFCU},
    {ES8311_REG_CLK_MANAGER_02, 0x00U},
};

/*
 * The current device implementation operates with ES8311 as the DAI clock
 * slave. The link and BSP must supply synchronous MCLK, BCLK, and frame clock.
 * Master-mode support can be added without changing audio_codec types.
 */
static const audio_codec_capabilities_t s_codec_es8311_capabilities = {
    .stream_mask = AUDIO_CODEC_STREAM_PLAYBACK |
                   AUDIO_CODEC_STREAM_CAPTURE,
    .playback = {
        .format_mask = AUDIO_CODEC_FORMAT_MASK_I2S |
                       AUDIO_CODEC_FORMAT_MASK_LEFT_JUSTIFIED |
                       AUDIO_CODEC_FORMAT_MASK_PCM_A |
                       AUDIO_CODEC_FORMAT_MASK_PCM_B,
        .sample_rate_mask = AUDIO_CODEC_RATE_MASK_8000 |
                            AUDIO_CODEC_RATE_MASK_12000 |
                            AUDIO_CODEC_RATE_MASK_16000 |
                            AUDIO_CODEC_RATE_MASK_24000 |
                            AUDIO_CODEC_RATE_MASK_32000 |
                            AUDIO_CODEC_RATE_MASK_44100 |
                            AUDIO_CODEC_RATE_MASK_48000 |
                            AUDIO_CODEC_RATE_MASK_96000 |
                            AUDIO_CODEC_RATE_MASK_192000,
        .sample_width_mask = AUDIO_CODEC_WIDTH_MASK_16 |
                             AUDIO_CODEC_WIDTH_MASK_20 |
                             AUDIO_CODEC_WIDTH_MASK_24 |
                             AUDIO_CODEC_WIDTH_MASK_32,
        .channels_mask = AUDIO_CODEC_CHANNELS_MASK_MONO,
        .bit_clock_role_mask = AUDIO_CODEC_CLOCK_MASK_SLAVE, /* Master not implemented. */
        .frame_clock_role_mask = AUDIO_CODEC_CLOCK_MASK_SLAVE, /* Master not implemented. */
        .bit_clock_polarity_mask =
            AUDIO_CODEC_CLOCK_POLARITY_MASK_NORMAL,
        .frame_clock_polarity_mask =
            AUDIO_CODEC_CLOCK_POLARITY_MASK_NORMAL,
        .channel_order_mask = AUDIO_CODEC_ORDER_MASK_LEFT_FIRST |
                              AUDIO_CODEC_ORDER_MASK_RIGHT_FIRST,
        .mute_supported = true,
        .digital_gain = {
            .raw_supported = true,
            .raw_min_code = 0U,
            .raw_max_code = UINT8_MAX,
            .raw_step_code = 1U,
        },
    },
    .capture = {
        .format_mask = AUDIO_CODEC_FORMAT_MASK_I2S |
                       AUDIO_CODEC_FORMAT_MASK_LEFT_JUSTIFIED |
                       AUDIO_CODEC_FORMAT_MASK_PCM_A |
                       AUDIO_CODEC_FORMAT_MASK_PCM_B,
        .sample_rate_mask = AUDIO_CODEC_RATE_MASK_8000 |
                            AUDIO_CODEC_RATE_MASK_12000 |
                            AUDIO_CODEC_RATE_MASK_16000 |
                            AUDIO_CODEC_RATE_MASK_24000 |
                            AUDIO_CODEC_RATE_MASK_32000 |
                            AUDIO_CODEC_RATE_MASK_44100 |
                            AUDIO_CODEC_RATE_MASK_48000 |
                            AUDIO_CODEC_RATE_MASK_96000 |
                            AUDIO_CODEC_RATE_MASK_192000,
        .sample_width_mask = AUDIO_CODEC_WIDTH_MASK_16 |
                             AUDIO_CODEC_WIDTH_MASK_20 |
                             AUDIO_CODEC_WIDTH_MASK_24 |
                             AUDIO_CODEC_WIDTH_MASK_32,
        .channels_mask = AUDIO_CODEC_CHANNELS_MASK_MONO,
        .bit_clock_role_mask = AUDIO_CODEC_CLOCK_MASK_SLAVE, /* Master not implemented. */
        .frame_clock_role_mask = AUDIO_CODEC_CLOCK_MASK_SLAVE, /* Master not implemented. */
        .bit_clock_polarity_mask =
            AUDIO_CODEC_CLOCK_POLARITY_MASK_NORMAL,
        .frame_clock_polarity_mask =
            AUDIO_CODEC_CLOCK_POLARITY_MASK_NORMAL,
        .channel_order_mask = AUDIO_CODEC_ORDER_MASK_LEFT_FIRST |
                              AUDIO_CODEC_ORDER_MASK_RIGHT_FIRST,
        .mute_supported = false,
        .analog_gain = {
            .raw_supported = true,
            .raw_min_code = 0U,
            .raw_max_code = UINT8_MAX,
            .raw_step_code = 1U,
        },
    },
};

static codec_es8311_device_t *codec_es8311_context_get(audio_codec_device_t *codec)
{
    return (codec_es8311_device_t *)codec->driver_data;
}

static error_code_t codec_es8311_reg_write(codec_es8311_device_t *es8311,
                                           uint8_t reg,
                                           uint8_t value)
{
    const codec_es8311_platform_t *platform = &es8311->config->platform;
    const uint8_t data[] = {reg, value};
    const im_i2c_msg_t msg = {
        .direction = IM_I2C_DIRECTION_WRITE,
        .write_data = data,
        .read_data = NULL,
        .data_len = sizeof(data),
    };
    error_code_t ret;

    ret = im_i2c_device_transfer(platform->i2c_device,
                                 &msg,
                                 1U,
                                 CODEC_ES8311_I2C_TIMEOUT_MS);
    if (ret != IM_OK) {
        IM_LOGE("ES8311: register write failed reg=0x%02x ret=%d",
                (unsigned int)reg,
                (int)ret);
    }
    return ret;
}

static error_code_t codec_es8311_reg_read(codec_es8311_device_t *es8311,
                                          uint8_t reg,
                                          uint8_t *value_out)
{
    const codec_es8311_platform_t *platform = &es8311->config->platform;
    const im_i2c_msg_t messages[] = {
        {
            .direction = IM_I2C_DIRECTION_WRITE,
            .write_data = &reg,
            .read_data = NULL,
            .data_len = 1U,
        },
        {
            .direction = IM_I2C_DIRECTION_READ,
            .write_data = NULL,
            .read_data = value_out,
            .data_len = 1U,
        },
    };

    return im_i2c_device_transfer(platform->i2c_device,
                                  messages,
                                  2U,
                                  CODEC_ES8311_I2C_TIMEOUT_MS);
}

static error_code_t codec_es8311_reg_update_bits(codec_es8311_device_t *es8311,
                                                 uint8_t reg,
                                                 uint8_t mask,
                                                 uint8_t value)
{
    error_code_t ret;
    uint8_t current;
    uint8_t updated;

    ret = codec_es8311_reg_read(es8311, reg, &current);
    if (ret != IM_OK) {
        return ret;
    }

    updated = (uint8_t)((current & (uint8_t)~mask) | (value & mask));
    if (updated == current) {
        return IM_OK;
    }
    return codec_es8311_reg_write(es8311, reg, updated);
}

static error_code_t codec_es8311_write_sequence(codec_es8311_device_t *es8311,
                                                const codec_es8311_reg_value_t *sequence,
                                                size_t count)
{
    error_code_t ret;
    size_t index;

    for (index = 0U; index < count; ++index) {
        ret = codec_es8311_reg_write(es8311,
                                     sequence[index].reg,
                                     sequence[index].value);
        if (ret != IM_OK) {
            return ret;
        }
    }

    return IM_OK;
}

static error_code_t codec_es8311_speaker_enable_set(codec_es8311_device_t *es8311,
                                                    bool enabled)
{
    const codec_es8311_platform_t *platform = &es8311->config->platform;

    if (platform->speaker_enable_set == NULL) {
        return IM_OK;
    }

    return platform->speaker_enable_set(platform->user_data, enabled);
}

static error_code_t codec_es8311_playback_mute_apply(codec_es8311_device_t *es8311,
                                                     bool mute)
{
    return codec_es8311_reg_update_bits(es8311,
                                        ES8311_REG_DAC_31,
                                        ES8311_DAC_MUTE_MASK,
                                        mute ? ES8311_DAC_MUTE_MASK : 0U);
}

static error_code_t codec_es8311_adc_gain_set(codec_es8311_device_t *es8311,
                                              uint8_t gain_code)
{
    return codec_es8311_reg_write(es8311, ES8311_REG_ADC_GAIN, gain_code);
}

static error_code_t codec_es8311_dac_gain_set(codec_es8311_device_t *es8311,
                                              uint8_t gain_code)
{
    return codec_es8311_reg_write(es8311, ES8311_REG_DAC_GAIN, gain_code);
}

static uint32_t codec_es8311_capture_settle_delay_get(const codec_es8311_device_t *es8311)
{
    return (es8311->config->capture_settle_delay_ms != 0U) ?
            es8311->config->capture_settle_delay_ms :
            CODEC_ES8311_CAPTURE_SETTLE_DELAY_MS;
}

static error_code_t codec_es8311_quiet_state_apply(codec_es8311_device_t *es8311)
{
    error_code_t ret;

    ret = codec_es8311_playback_mute_apply(es8311, true);
    if (ret != IM_OK) {
        return ret;
    }
    ret = codec_es8311_dac_gain_set(es8311, 0U);
    if (ret != IM_OK) {
        return ret;
    }
    return codec_es8311_adc_gain_set(es8311, 0U);
}

static void codec_es8311_init_rollback(codec_es8311_device_t *es8311)
{
    (void)codec_es8311_quiet_state_apply(es8311);
    (void)codec_es8311_speaker_enable_set(es8311, false);
}

static error_code_t codec_es8311_init(audio_codec_device_t *codec)
{
    codec_es8311_device_t *es8311 = codec_es8311_context_get(codec);
    error_code_t ret;

    ret = codec_es8311_speaker_enable_set(es8311, false);
    if (ret != IM_OK) {
        return ret;
    }

    ret = codec_es8311_write_sequence(es8311,
                                      s_codec_es8311_static_config_sequence,
                                      IM_ARRAY_SIZE(s_codec_es8311_static_config_sequence));
    if (ret != IM_OK) {
        goto rollback;
    }

    /* Base configuration is intentionally quiet. Each stream enable owns
     * gain restoration after its directional path has been prepared. */
    es8311->playback_muted = false;
    ret = codec_es8311_quiet_state_apply(es8311);
    if (ret != IM_OK) {
        goto rollback;
    }

    es8311->playback_dai_configured = false;
    es8311->capture_dai_configured = false;
    sys_time_delay_ms(CODEC_ES8311_INIT_DELAY_MS);
    return IM_OK;

rollback:
    codec_es8311_init_rollback(es8311);
    return ret;
}

static error_code_t codec_es8311_deinit(audio_codec_device_t *codec)
{
    codec_es8311_device_t *es8311 = codec_es8311_context_get(codec);
    error_code_t ret;

    ret = codec_es8311_speaker_enable_set(es8311, false);
    if (ret != IM_OK) {
        return ret;
    }

    ret = codec_es8311_quiet_state_apply(es8311);
    if (ret != IM_OK) {
        return ret;
    }

    ret = codec_es8311_write_sequence(es8311,
                                      s_codec_es8311_shutdown_begin_sequence,
                                      IM_ARRAY_SIZE(s_codec_es8311_shutdown_begin_sequence));
    if (ret != IM_OK) {
        return ret;
    }

    sys_time_delay_ms(CODEC_ES8311_SHUTDOWN_DELAY_MS);

    ret = codec_es8311_write_sequence(es8311,
                                      s_codec_es8311_shutdown_finish_sequence,
                                      IM_ARRAY_SIZE(s_codec_es8311_shutdown_finish_sequence));
    if (ret != IM_OK) {
        return ret;
    }

    es8311->playback_dai_configured = false;
    es8311->capture_dai_configured = false;
    return IM_OK;
}

static error_code_t codec_es8311_dai_value_get(const audio_codec_dai_config_t *config,
                                               uint8_t *value_out)
{
    uint8_t format;
    uint8_t word_length;
    uint8_t lrp = 0U;

    if ((config->channels != 1U) ||
        (config->bit_clock_role != AUDIO_CODEC_CLOCK_SLAVE) ||
        (config->frame_clock_role != AUDIO_CODEC_CLOCK_SLAVE) ||
        (config->bit_clock_polarity != AUDIO_CODEC_CLOCK_POLARITY_NORMAL) ||
        (config->frame_clock_polarity != AUDIO_CODEC_CLOCK_POLARITY_NORMAL)) {
        return IM_ERR_UNSUPPORTED;
    }

    /* LRP selects PCM framing or LRCK channel order, depending on format. */
    switch (config->format) {
    case AUDIO_CODEC_DAI_FORMAT_I2S:
        format = ES8311_SDP_FORMAT_I2S;
        break;
    case AUDIO_CODEC_DAI_FORMAT_LEFT_JUSTIFIED:
        format = ES8311_SDP_FORMAT_LEFT_JUSTIFIED;
        break;
    case AUDIO_CODEC_DAI_FORMAT_PCM_A:
        if (config->channel_order != AUDIO_CODEC_CHANNEL_LEFT_FIRST) {
            return IM_ERR_UNSUPPORTED;
        }
        format = ES8311_SDP_FORMAT_PCM;
        break;
    case AUDIO_CODEC_DAI_FORMAT_PCM_B:
        if (config->channel_order != AUDIO_CODEC_CHANNEL_LEFT_FIRST) {
            return IM_ERR_UNSUPPORTED;
        }
        format = ES8311_SDP_FORMAT_PCM;
        lrp = ES8311_SDP_LRP_MASK;
        break;
    default:
        return IM_ERR_UNSUPPORTED;
    }

    switch (config->sample_width_bits) {
    case 16U:
        word_length = ES8311_SDP_WORD_LENGTH_16;
        break;
    case 20U:
        word_length = ES8311_SDP_WORD_LENGTH_20;
        break;
    case 24U:
        word_length = ES8311_SDP_WORD_LENGTH_24;
        break;
    case 32U:
        word_length = ES8311_SDP_WORD_LENGTH_32;
        break;
    default:
        return IM_ERR_UNSUPPORTED;
    }

    if ((config->format != AUDIO_CODEC_DAI_FORMAT_PCM_A) &&
        (config->format != AUDIO_CODEC_DAI_FORMAT_PCM_B) &&
        (config->channel_order == AUDIO_CODEC_CHANNEL_RIGHT_FIRST)) {
        lrp = ES8311_SDP_LRP_MASK;
    }

    *value_out = (uint8_t)(format | word_length | lrp);
    return IM_OK;
}

static error_code_t codec_es8311_configure_dai(audio_codec_device_t *codec,
                                               audio_codec_stream_t stream,
                                               const audio_codec_dai_config_t *config)
{
    codec_es8311_device_t *es8311 = codec_es8311_context_get(codec);
    error_code_t ret;
    uint8_t reg;
    uint8_t value;

    ret = codec_es8311_dai_value_get(config, &value);
    if (ret != IM_OK) {
        return ret;
    }

    if (stream == AUDIO_CODEC_STREAM_PLAYBACK) {
        reg = ES8311_REG_SDP_INPUT;
    } else if (stream == AUDIO_CODEC_STREAM_CAPTURE) {
        reg = ES8311_REG_SDP_OUTPUT;
    } else {
        return IM_ERR_UNSUPPORTED;
    }

    ret = codec_es8311_reg_update_bits(es8311,
                                       reg,
                                       ES8311_SDP_CONFIG_MASK,
                                       value);
    if (ret != IM_OK) {
        return ret;
    }
    if (stream == AUDIO_CODEC_STREAM_PLAYBACK) {
        es8311->playback_dai_configured = true;
        return IM_OK;
    }

    ret = codec_es8311_reg_update_bits(es8311,
                                       ES8311_REG_CLK_MANAGER_03,
                                       ES8311_ADC_DOUBLE_SPEED_MASK,
                                       (config->sample_rate_hz > 48000U) ? ES8311_ADC_DOUBLE_SPEED_MASK : 0U);
    if (ret != IM_OK) {
        return ret;
    }
    es8311->capture_dai_configured = true;
    return IM_OK;
}

static error_code_t codec_es8311_enable(audio_codec_device_t *codec,
                                        audio_codec_stream_t stream)
{
    codec_es8311_device_t *es8311 = codec_es8311_context_get(codec);
    error_code_t ret;

    if (stream == AUDIO_CODEC_STREAM_CAPTURE) {
        if (!es8311->capture_dai_configured) {
            return IM_ERR_NOT_READY;
        }
        ret = codec_es8311_adc_gain_set(es8311, es8311->adc_gain_code);
        if (ret != IM_OK) {
            return ret;
        }
        sys_time_delay_ms(codec_es8311_capture_settle_delay_get(es8311));
        return IM_OK;
    }
    if (stream != AUDIO_CODEC_STREAM_PLAYBACK) {
        return IM_ERR_UNSUPPORTED;
    }
    if (!es8311->playback_dai_configured) {
        return IM_ERR_NOT_READY;
    }

    ret = codec_es8311_dac_gain_set(es8311, es8311->dac_gain_code);
    if (ret != IM_OK) {
        return ret;
    }

    ret = codec_es8311_playback_mute_apply(es8311,
                                           es8311->playback_muted);
    if (ret != IM_OK) {
        return ret;
    }

    return codec_es8311_speaker_enable_set(es8311, true);
}

static error_code_t codec_es8311_disable(audio_codec_device_t *codec,
                                         audio_codec_stream_t stream)
{
    codec_es8311_device_t *es8311 = codec_es8311_context_get(codec);
    error_code_t ret;

    if (stream == AUDIO_CODEC_STREAM_CAPTURE) {
        return codec_es8311_adc_gain_set(es8311, 0U);
    }
    if (stream != AUDIO_CODEC_STREAM_PLAYBACK) {
        return IM_ERR_UNSUPPORTED;
    }

    ret = codec_es8311_playback_mute_apply(es8311, true);
    if (ret != IM_OK) {
        return ret;
    }
    ret = codec_es8311_speaker_enable_set(es8311, false);
    if (ret != IM_OK) {
        return ret;
    }
    return codec_es8311_dac_gain_set(es8311, 0U);
}

static error_code_t codec_es8311_set_mute(audio_codec_device_t *codec,
                                          audio_codec_stream_t stream,
                                          bool mute)
{
    codec_es8311_device_t *es8311 = codec_es8311_context_get(codec);
    error_code_t ret;

    if (stream != AUDIO_CODEC_STREAM_PLAYBACK) {
        return IM_ERR_UNSUPPORTED;
    }

    if ((codec->active_stream_mask & AUDIO_CODEC_STREAM_PLAYBACK) == 0U) {
        es8311->playback_muted = mute;
        return IM_OK;
    }

    ret = codec_es8311_playback_mute_apply(es8311, mute);
    if (ret == IM_OK) {
        es8311->playback_muted = mute;
    }

    return ret;
}

static error_code_t codec_es8311_set_gain(audio_codec_device_t *codec,
                                          audio_codec_stream_t stream,
                                          im_audio_gain_domain_t domain,
                                          im_audio_gain_unit_t unit,
                                          int32_t gain_value)
{
    codec_es8311_device_t *es8311 = codec_es8311_context_get(codec);
    uint8_t gain_code = (uint8_t)gain_value;
    error_code_t ret;

    if (unit != IM_AUDIO_GAIN_UNIT_RAW) {
        return IM_ERR_UNSUPPORTED;
    }

    if ((stream == AUDIO_CODEC_STREAM_CAPTURE) &&
        (domain == IM_AUDIO_GAIN_ANALOG)) {
        if ((codec->active_stream_mask & AUDIO_CODEC_STREAM_CAPTURE) == 0U) {
            es8311->adc_gain_code = gain_code;
            return IM_OK;
        }
        ret = codec_es8311_adc_gain_set(es8311, gain_code);
        if (ret != IM_OK) {
            return ret;
        }
        es8311->adc_gain_code = gain_code;
        return IM_OK;
    }
    if ((stream == AUDIO_CODEC_STREAM_PLAYBACK) &&
        (domain == IM_AUDIO_GAIN_DIGITAL)) {
        if ((codec->active_stream_mask & AUDIO_CODEC_STREAM_PLAYBACK) == 0U) {
            es8311->dac_gain_code = gain_code;
            return IM_OK;
        }
        ret = codec_es8311_dac_gain_set(es8311, gain_code);
        if (ret != IM_OK) {
            return ret;
        }
        es8311->dac_gain_code = gain_code;
        return IM_OK;
    }

    return IM_ERR_UNSUPPORTED;
}

static const audio_codec_ops_t s_codec_es8311_ops = {
    .init = codec_es8311_init,
    .deinit = codec_es8311_deinit,
    .configure_dai = codec_es8311_configure_dai,
    .enable = codec_es8311_enable,
    .disable = codec_es8311_disable,
    .set_mute = codec_es8311_set_mute,
    .set_gain = codec_es8311_set_gain,
};

error_code_t codec_es8311_device_register(codec_es8311_device_t *es8311,
                                          const codec_es8311_config_t *config)
{
    codec_es8311_device_t default_device = {0};

    IM_PARAM_CHECK(es8311 != NULL);
    IM_PARAM_CHECK(config != NULL);
    IM_PARAM_CHECK(config->platform.i2c_device != NULL);

    *es8311 = default_device;
    es8311->device.name = "es8311";
    es8311->device.ops = &s_codec_es8311_ops;
    es8311->device.capabilities = &s_codec_es8311_capabilities;
    es8311->device.driver_data = es8311;
    es8311->device.state = AUDIO_CODEC_STATE_RESET;
    es8311->config = config;
    es8311->adc_gain_code = config->initial_adc_gain_code;
    es8311->dac_gain_code = config->initial_dac_gain_code;
    return IM_OK;
}
