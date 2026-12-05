#include "codec_icodec.h"

#include "hal_icodec.h"
#include "im_check.h"
#include "im_time.h"

#define CODEC_ICODEC_RESET_PULSE_MS         (1U)
#define CODEC_ICODEC_PGA_GAIN_MAX_CODE      (31U)
#define CODEC_ICODEC_PGA_GAIN_MIN_CDB       (-1800)
#define CODEC_ICODEC_PGA_GAIN_MAX_CDB       (2850)
#define CODEC_ICODEC_PGA_GAIN_STEP_CDB      (150)
#define CODEC_ICODEC_DIGITAL_GAIN_MIN_CDB   (-9700)
#define CODEC_ICODEC_DIGITAL_GAIN_MAX_CDB   (3000)
#define CODEC_ICODEC_DIGITAL_GAIN_STEP_CDB  (50)

static const audio_codec_capabilities_t s_codec_icodec_capabilities = {
    .stream_mask = AUDIO_CODEC_STREAM_CAPTURE,
    .capture = {
        .format_mask = AUDIO_CODEC_FORMAT_MASK_I2S |
                       AUDIO_CODEC_FORMAT_MASK_LEFT_JUSTIFIED,
        .sample_rate_mask = AUDIO_CODEC_RATE_MASK_8000 |
                            AUDIO_CODEC_RATE_MASK_12000 |
                            AUDIO_CODEC_RATE_MASK_16000 |
                            AUDIO_CODEC_RATE_MASK_24000 |
                            AUDIO_CODEC_RATE_MASK_32000 |
                            AUDIO_CODEC_RATE_MASK_44100 |
                            AUDIO_CODEC_RATE_MASK_48000 |
                            AUDIO_CODEC_RATE_MASK_96000,
        .sample_width_mask = AUDIO_CODEC_WIDTH_MASK_16 |
                             AUDIO_CODEC_WIDTH_MASK_20 |
                             AUDIO_CODEC_WIDTH_MASK_24 |
                             AUDIO_CODEC_WIDTH_MASK_32,
        .channels_mask = AUDIO_CODEC_CHANNELS_MASK_MONO,
        .bit_clock_role_mask = AUDIO_CODEC_CLOCK_MASK_SLAVE |
                               AUDIO_CODEC_CLOCK_MASK_MASTER,
        .frame_clock_role_mask = AUDIO_CODEC_CLOCK_MASK_SLAVE |
                                 AUDIO_CODEC_CLOCK_MASK_MASTER,
        .bit_clock_polarity_mask = AUDIO_CODEC_CLOCK_POLARITY_MASK_NORMAL |
                                   AUDIO_CODEC_CLOCK_POLARITY_MASK_INVERTED,
        .frame_clock_polarity_mask = AUDIO_CODEC_CLOCK_POLARITY_MASK_NORMAL |
                                     AUDIO_CODEC_CLOCK_POLARITY_MASK_INVERTED,
        .channel_order_mask = AUDIO_CODEC_ORDER_MASK_LEFT_FIRST,
        .mute_supported = true,
        .analog_gain = {
            .raw_supported = true,
            .raw_min_code = 0U,
            .raw_max_code = CODEC_ICODEC_PGA_GAIN_MAX_CODE,
            .raw_step_code = 1U,
            .db_supported = true,
            .min_cdb = CODEC_ICODEC_PGA_GAIN_MIN_CDB,
            .max_cdb = CODEC_ICODEC_PGA_GAIN_MAX_CDB,
            .step_cdb = CODEC_ICODEC_PGA_GAIN_STEP_CDB,
        },
        .digital_gain = {
            .raw_supported = true,
            .raw_min_code = 0U,
            .raw_max_code = UINT8_MAX,
            .raw_step_code = 1U,
            .db_supported = true,
            .min_cdb = CODEC_ICODEC_DIGITAL_GAIN_MIN_CDB,
            .max_cdb = CODEC_ICODEC_DIGITAL_GAIN_MAX_CDB,
            .step_cdb = CODEC_ICODEC_DIGITAL_GAIN_STEP_CDB,
        },
    },
};

static codec_icodec_device_t *codec_icodec_context_get(audio_codec_device_t *codec)
{
    return (codec_icodec_device_t *)codec->driver_data;
}

static error_code_t codec_icodec_hardware_reset(codec_icodec_device_t *icodec)
{
    error_code_t ret;

    ret = icodec->reset_ops.reset_assert(icodec->reset_ops.reset_context);
    if (ret != IM_OK) {
        return ret;
    }

    sys_time_delay_ms(CODEC_ICODEC_RESET_PULSE_MS);

    return icodec->reset_ops.reset_deassert(icodec->reset_ops.reset_context);
}

static error_code_t codec_icodec_init(audio_codec_device_t *codec)
{
    codec_icodec_device_t *icodec = codec_icodec_context_get(codec);
    hal_icodec_adc_input_config_t input_config = {
        .input = (icodec->config->input.input == IM_ICODEC_ADC_INPUT_MIC_DIFFERENTIAL) ?
                 HAL_ICODEC_ADC_INPUT_MIC_DIFFERENTIAL :
                 HAL_ICODEC_ADC_INPUT_MIC_SINGLE_ENDED,
        .mic_gain = (hal_icodec_mic_gain_t)icodec->config->input.mic_gain,
        .micbias_level = icodec->config->input.micbias_level,
        .adc_bias_trim = icodec->config->input.adc_bias_trim,
        .pga_gain = icodec->config->input.pga_gain,
    };
    error_code_t ret;

    ret = codec_icodec_hardware_reset(icodec);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_icodec_soft_reset();
    if (ret != IM_OK) {
        goto reset_assert;
    }

    input_config.pga_gain = icodec->pga_gain_code;
    ret = hal_icodec_configure_adc_input(&input_config);
    if (ret != IM_OK) {
        goto reset_assert;
    }

    {
        const hal_icodec_adc_digital_config_t digital = {
            .hpf_mode = (hal_icodec_hpf_mode_t)icodec->config->digital.hpf_mode,
            .output_polarity = (hal_icodec_polarity_t)
                icodec->config->digital.output_polarity,
        };
        ret = hal_icodec_configure_adc_digital(&digital);
    }
    if (ret != IM_OK) {
        goto reset_assert;
    }

    ret = hal_icodec_set_adc_digital_gain(icodec->digital_gain_code);
    if (ret != IM_OK) {
        goto reset_assert;
    }

    icodec->muted = false;
    return IM_OK;

reset_assert:
    (void)icodec->reset_ops.reset_assert(icodec->reset_ops.reset_context);
    return ret;
}

static error_code_t codec_icodec_deinit(audio_codec_device_t *codec)
{
    codec_icodec_device_t *icodec = codec_icodec_context_get(codec);

    return icodec->reset_ops.reset_assert(icodec->reset_ops.reset_context);
}

static error_code_t codec_icodec_format_convert(audio_codec_dai_format_t format,
                                                hal_icodec_i2s_format_t *format_out)
{
    switch (format) {
    case AUDIO_CODEC_DAI_FORMAT_I2S:
        *format_out = HAL_ICODEC_I2S_FORMAT_I2S;
        return IM_OK;
    case AUDIO_CODEC_DAI_FORMAT_LEFT_JUSTIFIED:
        *format_out = HAL_ICODEC_I2S_FORMAT_LEFT_JUSTIFIED;
        return IM_OK;
    default:
        return IM_ERR_UNSUPPORTED;
    }
}

static error_code_t codec_icodec_word_length_convert(uint8_t sample_width_bits,
                                                     hal_icodec_word_length_t *word_length_out)
{
    switch (sample_width_bits) {
    case 16U:
        *word_length_out = HAL_ICODEC_WORD_LENGTH_16;
        return IM_OK;
    case 20U:
        *word_length_out = HAL_ICODEC_WORD_LENGTH_20;
        return IM_OK;
    case 24U:
        *word_length_out = HAL_ICODEC_WORD_LENGTH_24;
        return IM_OK;
    case 32U:
        *word_length_out = HAL_ICODEC_WORD_LENGTH_32;
        return IM_OK;
    default:
        return IM_ERR_UNSUPPORTED;
    }
}

static hal_icodec_clock_role_t codec_icodec_clock_role_convert(audio_codec_clock_role_t role)
{
    return (role == AUDIO_CODEC_CLOCK_MASTER) ?
           HAL_ICODEC_CLOCK_MASTER : HAL_ICODEC_CLOCK_SLAVE;
}

static hal_icodec_polarity_t codec_icodec_polarity_convert(audio_codec_clock_polarity_t polarity)
{
    return (polarity == AUDIO_CODEC_CLOCK_POLARITY_INVERTED) ?
           HAL_ICODEC_POLARITY_INVERTED : HAL_ICODEC_POLARITY_NORMAL;
}

static error_code_t codec_icodec_configure_dai(audio_codec_device_t *codec,
                                               audio_codec_stream_t stream,
                                               const audio_codec_dai_config_t *config)
{
    codec_icodec_device_t *icodec = codec_icodec_context_get(codec);
    hal_icodec_adc_i2s_config_t hal_config = {0};
    error_code_t ret;

    if ((stream != AUDIO_CODEC_STREAM_CAPTURE) ||
        (config->channels != 1U) ||
        (config->channel_order != AUDIO_CODEC_CHANNEL_LEFT_FIRST) ||
        (config->bit_clock_role != config->frame_clock_role)) {
        return IM_ERR_UNSUPPORTED;
    }

    ret = codec_icodec_format_convert(config->format, &hal_config.format);
    if (ret != IM_OK) {
        return ret;
    }

    ret = codec_icodec_word_length_convert(config->sample_width_bits,
                                           &hal_config.word_length);
    if (ret != IM_OK) {
        return ret;
    }

    hal_config.function_clock_role = codec_icodec_clock_role_convert(config->bit_clock_role);
    hal_config.pin_clock_role = hal_config.function_clock_role;
    hal_config.lr_clock_polarity = codec_icodec_polarity_convert(config->frame_clock_polarity);
    hal_config.bit_clock_polarity = codec_icodec_polarity_convert(config->bit_clock_polarity);
    hal_config.adc_clock_polarity =
        (hal_icodec_polarity_t)icodec->config->adc_clock_polarity;
    hal_config.data_route = HAL_ICODEC_ADC_DATA_LEFT;

    return hal_icodec_configure_adc_i2s(&hal_config);
}

static error_code_t codec_icodec_enable(audio_codec_device_t *codec,
                                        audio_codec_stream_t stream)
{
    codec_icodec_device_t *icodec = codec_icodec_context_get(codec);
    error_code_t ret;

    if (stream != AUDIO_CODEC_STREAM_CAPTURE) {
        return IM_ERR_UNSUPPORTED;
    }

    {
        const hal_icodec_power_config_t power = {
            .operating_vref_select = icodec->config->power.operating_vref_select,
            .micbias_enabled = icodec->config->power.micbias_enabled,
        };
        ret = hal_icodec_power_on(&power);
    }
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_icodec_set_pga_gain(icodec->pga_gain_code);
    if (ret != IM_OK) {
        (void)hal_icodec_power_off();
        return ret;
    }

    ret = hal_icodec_set_adc_digital_gain(icodec->digital_gain_code);
    if (ret != IM_OK) {
        (void)hal_icodec_power_off();
        return ret;
    }

    ret = hal_icodec_adc_enable();
    if (ret != IM_OK) {
        (void)hal_icodec_power_off();
        return ret;
    }

    if (icodec->muted) {
        ret = hal_icodec_adc_mute();
        if (ret != IM_OK) {
            (void)hal_icodec_adc_disable();
            (void)hal_icodec_power_off();
            return ret;
        }
    }

    return IM_OK;
}

static error_code_t codec_icodec_disable(audio_codec_device_t *codec,
                                         audio_codec_stream_t stream)
{
    error_code_t ret;

    (void)codec;

    if (stream != AUDIO_CODEC_STREAM_CAPTURE) {
        return IM_ERR_UNSUPPORTED;
    }

    ret = hal_icodec_adc_disable();
    if (ret != IM_OK) {
        return ret;
    }

    return hal_icodec_power_off();
}

static error_code_t codec_icodec_set_mute(audio_codec_device_t *codec,
                                          audio_codec_stream_t stream,
                                          bool mute)
{
    codec_icodec_device_t *icodec = codec_icodec_context_get(codec);
    error_code_t ret;

    if (stream != AUDIO_CODEC_STREAM_CAPTURE) {
        return IM_ERR_UNSUPPORTED;
    }

    if ((codec->active_stream_mask & AUDIO_CODEC_STREAM_CAPTURE) == 0U) {
        icodec->muted = mute;
        return IM_OK;
    }

    ret = mute ? hal_icodec_adc_mute() : hal_icodec_adc_unmute();
    if (ret == IM_OK) {
        icodec->muted = mute;
    }

    return ret;
}

static error_code_t codec_icodec_set_gain(audio_codec_device_t *codec,
                                          audio_codec_stream_t stream,
                                          im_audio_gain_domain_t domain,
                                          im_audio_gain_unit_t unit,
                                          int32_t gain_value)
{
    codec_icodec_device_t *icodec = codec_icodec_context_get(codec);
    uint8_t gain_code;
    error_code_t ret;

    if (stream != AUDIO_CODEC_STREAM_CAPTURE) {
        return IM_ERR_UNSUPPORTED;
    }
    if ((unit != IM_AUDIO_GAIN_UNIT_RAW) &&
        (unit != IM_AUDIO_GAIN_UNIT_CENTI_DB)) {
        return IM_ERR_INVALID_PARAM;
    }

    if (domain == IM_AUDIO_GAIN_ANALOG) {
        bool restore_unmute;

        gain_code = (unit == IM_AUDIO_GAIN_UNIT_RAW) ?
                    (uint8_t)gain_value :
                    (uint8_t)((gain_value - CODEC_ICODEC_PGA_GAIN_MIN_CDB) /
                              CODEC_ICODEC_PGA_GAIN_STEP_CDB);
        if ((codec->active_stream_mask & AUDIO_CODEC_STREAM_CAPTURE) == 0U) {
            icodec->pga_gain_code = gain_code;
            return IM_OK;
        }

        /* The hardware requires the analog path to be muted or disabled
         * while PGA gain changes. Preserve an application-requested mute. */
        restore_unmute = !icodec->muted;
        if (restore_unmute) {
            ret = hal_icodec_adc_mute();
            if (ret != IM_OK) {
                return ret;
            }
        }

        ret = hal_icodec_set_pga_gain(gain_code);
        if (ret == IM_OK) {
            icodec->pga_gain_code = gain_code;
        }
        if (restore_unmute) {
            error_code_t unmute_ret = hal_icodec_adc_unmute();

            if (ret == IM_OK) {
                ret = unmute_ret;
            }
        }
        return ret;
    }
    if (domain == IM_AUDIO_GAIN_DIGITAL) {
        gain_code = (unit == IM_AUDIO_GAIN_UNIT_RAW) ?
                    (uint8_t)gain_value :
                    (uint8_t)(((gain_value - CODEC_ICODEC_DIGITAL_GAIN_MIN_CDB) /
                               CODEC_ICODEC_DIGITAL_GAIN_STEP_CDB) + 1);
        if ((codec->active_stream_mask & AUDIO_CODEC_STREAM_CAPTURE) == 0U) {
            icodec->digital_gain_code = gain_code;
            return IM_OK;
        }
        ret = hal_icodec_set_adc_digital_gain(gain_code);
        if (ret == IM_OK) {
            icodec->digital_gain_code = gain_code;
        }
        return ret;
    }

    return IM_ERR_UNSUPPORTED;
}

static const audio_codec_ops_t s_codec_icodec_ops = {
    .init = codec_icodec_init,
    .deinit = codec_icodec_deinit,
    .configure_dai = codec_icodec_configure_dai,
    .enable = codec_icodec_enable,
    .disable = codec_icodec_disable,
    .set_mute = codec_icodec_set_mute,
    .set_gain = codec_icodec_set_gain,
};

error_code_t codec_icodec_device_register(codec_icodec_device_t *icodec,
                                          const codec_icodec_reset_ops_t *reset_ops,
                                          const codec_icodec_config_t *config)
{
    codec_icodec_device_t default_device = {0};

    IM_PARAM_CHECK(icodec != NULL);
    IM_PARAM_CHECK(reset_ops != NULL);
    IM_PARAM_CHECK(reset_ops->reset_assert != NULL);
    IM_PARAM_CHECK(reset_ops->reset_deassert != NULL);
    IM_PARAM_CHECK(config != NULL);

    *icodec = default_device;
    icodec->device.name = "icodec";
    icodec->device.ops = &s_codec_icodec_ops;
    icodec->device.capabilities = &s_codec_icodec_capabilities;
    icodec->device.driver_data = icodec;
    icodec->device.state = AUDIO_CODEC_STATE_RESET;
    icodec->reset_ops = *reset_ops;
    icodec->config = config;
    icodec->pga_gain_code = config->input.pga_gain;
    icodec->digital_gain_code = config->digital_gain;

    return IM_OK;
}
