#include "im_aic_adapter.h"

#include "hal_aic.h"
#include "hal_dma.h"
#include "im_check.h"

static const im_audio_controller_capabilities_t s_im_aic_capabilities = {
    .stream_mask = IM_AUDIO_STREAM_PLAYBACK |
                   IM_AUDIO_STREAM_CAPTURE |
                   IM_AUDIO_STREAM_LOOP,
    .dai_stream_mask = IM_AUDIO_STREAM_PLAYBACK |
                       IM_AUDIO_STREAM_CAPTURE,
    .transfer_mode_mask = IM_AUDIO_TRANSFER_POLLING |
                          IM_AUDIO_TRANSFER_INTERRUPT |
                          IM_AUDIO_TRANSFER_DMA,
};

static im_aic_adapter_t *im_aic_context_get(im_audio_controller_t *controller)
{
    return (im_aic_adapter_t *)controller->driver_data;
}

static hal_aic_handle_t *im_aic_hal(const im_aic_adapter_t *adapter)
{
    return (hal_aic_handle_t *)adapter->hal;
}

static hal_aic_wire_mode_t im_aic_wire_mode_to_hal(im_aic_wire_mode_t mode)
{
    return (mode == IM_AIC_WIRE_MODE_6) ? HAL_AIC_WIRE_MODE_6 :
                                          HAL_AIC_WIRE_MODE_4;
}

static hal_aic_codec_source_t im_aic_codec_to_hal(im_aic_codec_t codec)
{
    return (codec == IM_AIC_CODEC_INTERNAL) ? HAL_AIC_CODEC_INTERNAL :
                                              HAL_AIC_CODEC_EXTERNAL;
}

static hal_aic_clock_role_t im_aic_clock_role_to_hal(im_aic_clock_role_t role)
{
    return (role == IM_AIC_CLOCK_MASTER) ? HAL_AIC_CLOCK_MASTER :
                                           HAL_AIC_CLOCK_SLAVE;
}

static hal_aic_sample_signedness_t im_aic_signedness_to_hal(
    im_aic_sample_signedness_t signedness)
{
    return (signedness == IM_AIC_SAMPLE_UNSIGNED) ? HAL_AIC_SAMPLE_UNSIGNED :
                                                    HAL_AIC_SAMPLE_SIGNED;
}

static hal_aic_underrun_output_t im_aic_underrun_to_hal(
    im_aic_underrun_output_t output)
{
    return (output == IM_AIC_UNDERRUN_OUTPUT_LAST_SAMPLE) ?
           HAL_AIC_UNDERRUN_OUTPUT_LAST_SAMPLE :
           HAL_AIC_UNDERRUN_OUTPUT_ZERO;
}

static hal_aic_capture_channel_t im_aic_capture_channel_to_hal(
    im_aic_capture_channel_t channel)
{
    switch (channel) {
    case IM_AIC_CAPTURE_RIGHT:
        return HAL_AIC_CAPTURE_RIGHT;
    case IM_AIC_CAPTURE_LEFT:
        return HAL_AIC_CAPTURE_LEFT;
    default:
        return HAL_AIC_CAPTURE_STEREO;
    }
}

static hal_aic_endian_t im_aic_endian_to_hal(im_aic_endian_t endian)
{
    return (endian == IM_AIC_ENDIAN_BIG) ? HAL_AIC_ENDIAN_BIG :
                                           HAL_AIC_ENDIAN_LITTLE;
}

static bool im_aic_connection_is_valid(const im_aic_connection_config_t *conn)
{
    if ((conn->playback_codec == IM_AIC_CODEC_INTERNAL) &&
        (conn->playback_clock_role != IM_AIC_CLOCK_SLAVE)) {
        return false;
    }
    if ((conn->capture_codec == IM_AIC_CODEC_INTERNAL) &&
        (conn->capture_clock_role != IM_AIC_CLOCK_SLAVE)) {
        return false;
    }
    if ((conn->playback_codec == IM_AIC_CODEC_INTERNAL) &&
        (conn->capture_codec == IM_AIC_CODEC_INTERNAL) &&
        (conn->wire_mode != IM_AIC_WIRE_MODE_4)) {
        return false;
    }
    return true;
}

static error_code_t im_aic_stream_convert(im_audio_stream_t stream,
                                          hal_aic_stream_t *stream_out)
{
    switch (stream) {
    case IM_AUDIO_STREAM_PLAYBACK:
        *stream_out = HAL_AIC_STREAM_PLAYBACK;
        return IM_OK;
    case IM_AUDIO_STREAM_CAPTURE:
        *stream_out = HAL_AIC_STREAM_CAPTURE;
        return IM_OK;
    case IM_AUDIO_STREAM_LOOP:
        *stream_out = HAL_AIC_STREAM_LOOP;
        return IM_OK;
    default:
        return IM_ERR_UNSUPPORTED;
    }
}

static error_code_t im_aic_transfer_mode_convert(im_audio_transfer_mode_t mode,
                                                 hal_aic_transfer_mode_t *mode_out)
{
    switch (mode) {
    case IM_AUDIO_TRANSFER_POLLING:
        *mode_out = HAL_AIC_TRANSFER_POLLING;
        return IM_OK;
    case IM_AUDIO_TRANSFER_INTERRUPT:
        *mode_out = HAL_AIC_TRANSFER_INTERRUPT;
        return IM_OK;
    case IM_AUDIO_TRANSFER_DMA:
        *mode_out = HAL_AIC_TRANSFER_DMA;
        return IM_OK;
    default:
        return IM_ERR_UNSUPPORTED;
    }
}

static bool im_aic_dma_threshold_is_valid(im_audio_stream_t stream,
                                          uint32_t threshold)
{
    if ((threshold == 0U) || ((threshold & 1U) != 0U)) {
        return false;
    }

    if (stream == IM_AUDIO_STREAM_PLAYBACK) {
        return threshold <= 62U;
    }
    if (stream == IM_AUDIO_STREAM_CAPTURE) {
        return threshold <= 64U;
    }
    if (stream == IM_AUDIO_STREAM_LOOP) {
        return threshold <= 32U;
    }
    return false;
}

static error_code_t im_aic_dma_endpoint_get(im_audio_controller_t *controller,
                                            im_audio_stream_t stream,
                                            const im_audio_stream_format_t *format,
                                            uint32_t fifo_threshold,
                                            im_audio_dma_endpoint_t *endpoint_out)
{
    im_aic_adapter_t *adapter = im_aic_context_get(controller);
    hal_aic_stream_t hal_stream;
    uintptr_t address;
    uint32_t bus_width_bytes;
    error_code_t ret;

    if (!im_aic_dma_threshold_is_valid(stream, fifo_threshold)) {
        return IM_ERR_INVALID_PARAM;
    }

    ret = im_aic_stream_convert(stream, &hal_stream);
    if (ret != IM_OK) {
        return ret;
    }
    ret = hal_aic_fifo_data_address_get(im_aic_hal(adapter),
                                        hal_stream,
                                        &address);
    if (ret != IM_OK) {
        return ret;
    }

    switch (format->sample_width) {
    case IM_AUDIO_SAMPLE_WIDTH_8_BITS:
        bus_width_bytes = 1U;
        break;
    case IM_AUDIO_SAMPLE_WIDTH_16_BITS:
        bus_width_bytes = 2U;
        if ((stream == IM_AUDIO_STREAM_PLAYBACK) &&
            adapter->config->playback_packed_16bit) {
            bus_width_bytes = 4U;
        }
        break;
    case IM_AUDIO_SAMPLE_WIDTH_18_BITS:
    case IM_AUDIO_SAMPLE_WIDTH_20_BITS:
    case IM_AUDIO_SAMPLE_WIDTH_24_BITS:
        bus_width_bytes = 4U;
        break;
    default:
        return IM_ERR_UNSUPPORTED;
    }

    endpoint_out->data_address = address;
    endpoint_out->request_id = (stream == IM_AUDIO_STREAM_PLAYBACK) ?
                               (uint32_t)HAL_DMA_REQUEST_AIC_TX :
                               ((stream == IM_AUDIO_STREAM_LOOP) ?
                                (uint32_t)HAL_DMA_REQUEST_AIC_RX_LOOPBACK :
                                (uint32_t)HAL_DMA_REQUEST_AIC_RX);
    endpoint_out->bus_width_bytes = bus_width_bytes;
    endpoint_out->request_unit_bytes = bus_width_bytes * fifo_threshold;
    return IM_OK;
}

static error_code_t im_aic_fifo_threshold_configure(
    im_audio_controller_t *controller,
    im_audio_stream_t stream,
    uint32_t fifo_threshold)
{
    im_aic_adapter_t *adapter = im_aic_context_get(controller);
    hal_aic_stream_t hal_stream;
    error_code_t ret;

    if (fifo_threshold > UINT8_MAX) {
        return IM_ERR_INVALID_PARAM;
    }
    ret = im_aic_stream_convert(stream, &hal_stream);
    if (ret != IM_OK) {
        return ret;
    }
    return hal_aic_fifo_threshold_configure(im_aic_hal(adapter),
                                            hal_stream,
                                            (uint8_t)fifo_threshold);
}

static error_code_t im_aic_sample_width_convert(im_audio_sample_width_t width,
                                                hal_aic_sample_width_t *width_out)
{
    switch (width) {
    case IM_AUDIO_SAMPLE_WIDTH_8_BITS:
        *width_out = HAL_AIC_SAMPLE_WIDTH_8;
        return IM_OK;
    case IM_AUDIO_SAMPLE_WIDTH_16_BITS:
        *width_out = HAL_AIC_SAMPLE_WIDTH_16;
        return IM_OK;
    case IM_AUDIO_SAMPLE_WIDTH_18_BITS:
        *width_out = HAL_AIC_SAMPLE_WIDTH_18;
        return IM_OK;
    case IM_AUDIO_SAMPLE_WIDTH_20_BITS:
        *width_out = HAL_AIC_SAMPLE_WIDTH_20;
        return IM_OK;
    case IM_AUDIO_SAMPLE_WIDTH_24_BITS:
        *width_out = HAL_AIC_SAMPLE_WIDTH_24;
        return IM_OK;
    default:
        return IM_ERR_UNSUPPORTED;
    }
}

static error_code_t im_aic_dai_format_convert(im_audio_dai_format_t format,
                                              hal_aic_format_t *format_out)
{
    switch (format) {
    case IM_AUDIO_DAI_FORMAT_I2S:
        *format_out = HAL_AIC_FORMAT_I2S;
        return IM_OK;
    case IM_AUDIO_DAI_FORMAT_LEFT_JUSTIFIED:
        *format_out = HAL_AIC_FORMAT_MSB_JUSTIFIED;
        return IM_OK;
    default:
        return IM_ERR_UNSUPPORTED;
    }
}

static hal_aic_channel_order_t im_aic_channel_order_convert(im_audio_dai_channel_order_t order)
{
    return (order == IM_AUDIO_DAI_CHANNEL_ORDER_RIGHT_FIRST) ?
           HAL_AIC_CHANNEL_ORDER_RIGHT_FIRST :
           HAL_AIC_CHANNEL_ORDER_LEFT_FIRST;
}

static error_code_t im_aic_playback_config_build(const im_aic_adapter_t *adapter,
                                                 const im_audio_stream_format_t *format,
                                                 im_audio_dai_channel_order_t channel_order,
                                                 hal_aic_playback_config_t *config_out)
{
    error_code_t ret;

    if ((format->channels != 1U) && (format->channels != 2U)) {
        return IM_ERR_UNSUPPORTED;
    }
    if ((adapter->config->playback_packed_16bit &&
         (format->sample_width != IM_AUDIO_SAMPLE_WIDTH_16_BITS)) ||
        (adapter->config->playback_packed_lr_swap &&
         (!adapter->config->playback_packed_16bit ||
          (format->channels != 2U))) ||
        (adapter->config->playback_mono_to_stereo &&
         (format->channels != 1U)) ||
        (adapter->config->playback_endian_swap &&
         (format->sample_width != IM_AUDIO_SAMPLE_WIDTH_16_BITS))) {
        return IM_ERR_UNSUPPORTED;
    }

    ret = im_aic_sample_width_convert(format->sample_width,
                                      &config_out->sample_width);
    if (ret != IM_OK) {
        return ret;
    }

    config_out->channel_order = im_aic_channel_order_convert(channel_order);
    config_out->underrun_output =
        im_aic_underrun_to_hal(adapter->config->playback_underrun_output);
    config_out->channels = format->channels;
    config_out->packed_16bit = adapter->config->playback_packed_16bit;
    config_out->packed_lr_swap = adapter->config->playback_packed_lr_swap;
    config_out->mono_to_stereo = adapter->config->playback_mono_to_stereo;
    config_out->endian_swap = adapter->config->playback_endian_swap;

    return IM_OK;
}

static error_code_t im_aic_capture_config_build(const im_aic_adapter_t *adapter,
                                                const im_audio_stream_format_t *format,
                                                hal_aic_capture_config_t *config_out)
{
    error_code_t ret;

    if ((format->channels != 1U) && (format->channels != 2U)) {
        return IM_ERR_UNSUPPORTED;
    }

    ret = im_aic_sample_width_convert(format->sample_width,
                                      &config_out->sample_width);
    if (ret != IM_OK) {
        return ret;
    }

    config_out->channel = (format->channels == 2U) ?
                          HAL_AIC_CAPTURE_STEREO :
                          im_aic_capture_channel_to_hal(
                              adapter->config->mono_capture_channel);
    config_out->endian = im_aic_endian_to_hal(adapter->config->capture_endian);
    config_out->echo_cancellation = adapter->config->capture_echo_cancellation;

    return IM_OK;
}

static error_code_t im_aic_stream_configure_apply(im_aic_adapter_t *adapter,
                                                  im_audio_stream_t stream,
                                                  const im_audio_stream_format_t *format,
                                                  im_audio_dai_channel_order_t channel_order)
{
    hal_aic_playback_config_t playback_config = {0};
    hal_aic_capture_config_t capture_config = {0};
    error_code_t ret;

    if (stream == IM_AUDIO_STREAM_PLAYBACK) {
        ret = im_aic_playback_config_build(adapter,
                                           format,
                                           channel_order,
                                           &playback_config);
        if (ret != IM_OK) {
            return ret;
        }
        return hal_aic_configure_playback(im_aic_hal(adapter), &playback_config);
    }
    if (stream == IM_AUDIO_STREAM_CAPTURE) {
        ret = im_aic_capture_config_build(adapter,
                                          format,
                                          &capture_config);
        if (ret != IM_OK) {
            return ret;
        }
        return hal_aic_configure_capture(im_aic_hal(adapter), &capture_config);
    }

    return IM_ERR_UNSUPPORTED;
}

static error_code_t im_aic_init(im_audio_controller_t *controller)
{
    im_aic_adapter_t *adapter = im_aic_context_get(controller);
    error_code_t ret;

    ret = hal_aic_init(im_aic_hal(adapter));
    if (ret != IM_OK) {
        return ret;
    }

    {
        const hal_aic_connection_config_t connection = {
            .wire_mode = im_aic_wire_mode_to_hal(
                adapter->config->connection.wire_mode),
            .playback_codec = im_aic_codec_to_hal(
                adapter->config->connection.playback_codec),
            .capture_codec = im_aic_codec_to_hal(
                adapter->config->connection.capture_codec),
            .playback_clock_role = im_aic_clock_role_to_hal(
                adapter->config->connection.playback_clock_role),
            .capture_clock_role = im_aic_clock_role_to_hal(
                adapter->config->connection.capture_clock_role),
        };

        ret = hal_aic_configure_connection(im_aic_hal(adapter), &connection);
    }
    if (ret != IM_OK) {
        goto rollback;
    }

    ret = hal_aic_clock_enable(im_aic_hal(adapter));
    if (ret != IM_OK) {
        goto rollback;
    }

    adapter->configured_dai_stream_mask = 0U;
    return IM_OK;

rollback:
    (void)hal_aic_deinit(im_aic_hal(adapter));
    return ret;
}

static error_code_t im_aic_deinit(im_audio_controller_t *controller)
{
    im_aic_adapter_t *adapter = im_aic_context_get(controller);
    error_code_t ret;

    ret = hal_aic_deinit(im_aic_hal(adapter));
    adapter->configured_dai_stream_mask = 0U;

    return ret;
}

static error_code_t im_aic_configure_stream(im_audio_controller_t *controller,
                                            im_audio_stream_t stream,
                                            const im_audio_stream_format_t *format)
{
    im_aic_adapter_t *adapter = im_aic_context_get(controller);

    return im_aic_stream_configure_apply(adapter,
                                         stream,
                                         format,
                                         IM_AUDIO_DAI_CHANNEL_ORDER_LEFT_FIRST);
}

static error_code_t im_aic_clock_role_validate(const im_aic_adapter_t *adapter,
                                               im_audio_stream_t stream,
                                               const im_audio_dai_config_t *config)
{
    hal_aic_clock_role_t expected_role;
    hal_aic_clock_role_t configured_role;

    if (config->bus.bit_clock_role != config->bus.frame_clock_role) {
        return IM_ERR_UNSUPPORTED;
    }

    expected_role = (config->bus.bit_clock_role == IM_AUDIO_DAI_CLOCK_CODEC_SLAVE) ?
                     HAL_AIC_CLOCK_MASTER : HAL_AIC_CLOCK_SLAVE;
    configured_role = (stream == IM_AUDIO_STREAM_PLAYBACK) ?
                      im_aic_clock_role_to_hal(
                          adapter->config->connection.playback_clock_role) :
                      im_aic_clock_role_to_hal(
                          adapter->config->connection.capture_clock_role);

    return (expected_role == configured_role) ? IM_OK : IM_ERR_UNSUPPORTED;
}

static error_code_t im_aic_configure_dai(im_audio_controller_t *controller,
                                         im_audio_stream_t stream,
                                         const im_audio_dai_config_t *config)
{
    im_aic_adapter_t *adapter = im_aic_context_get(controller);
    hal_aic_format_t hal_format;
    hal_aic_stream_t hal_stream;
    uint32_t other_stream_mask;
    error_code_t ret;

    ret = im_aic_dai_format_convert(config->bus.format, &hal_format);
    if (ret != IM_OK) {
        return ret;
    }
    ret = im_aic_stream_convert(stream, &hal_stream);
    if (ret != IM_OK) {
        return ret;
    }
    ret = im_aic_clock_role_validate(adapter, stream, config);
    if (ret != IM_OK) {
        return ret;
    }

    other_stream_mask = adapter->configured_dai_stream_mask &
                        ~(uint32_t)stream;
    if ((other_stream_mask != 0U) &&
        (adapter->dai_format != config->bus.format)) {
        return IM_ERR_UNSUPPORTED;
    }
    if ((other_stream_mask != 0U) &&
        (adapter->config->connection.wire_mode == IM_AIC_WIRE_MODE_4) &&
        (adapter->shared_sample_rate != config->stream_format.sample_rate)) {
        return IM_ERR_UNSUPPORTED;
    }

    ret = hal_aic_clock_set_sample_rate(im_aic_hal(adapter),
                                        hal_stream,
                                        (uint32_t)config->stream_format.sample_rate);
    if (ret != IM_OK) {
        return ret;
    }

    /* Set Fs*256 before the first AIC reset; a second DAI direction shares the
     * already configured AIC instance. */
    if (adapter->configured_dai_stream_mask == 0U) {
        ret = hal_aic_reset(im_aic_hal(adapter),
                            hal_stream,
                            adapter->config->reset_timeout_us);
        if (ret != IM_OK) {
            return ret;
        }

        ret = hal_aic_sample_signedness_configure(
            im_aic_hal(adapter),
            im_aic_signedness_to_hal(adapter->config->sample_signedness));
        if (ret != IM_OK) {
            return ret;
        }
    }

    ret = im_aic_stream_configure_apply(adapter,
                                        stream,
                                        &config->stream_format,
                                        config->bus.channel_order);
    if (ret != IM_OK) {
        return ret;
    }
    ret = hal_aic_configure_format(im_aic_hal(adapter), hal_format);
    if (ret != IM_OK) {
        return ret;
    }

    adapter->dai_format = config->bus.format;
    adapter->shared_sample_rate = config->stream_format.sample_rate;
    adapter->configured_dai_stream_mask |= (uint32_t)stream;

    return IM_OK;
}

static error_code_t im_aic_unconfigure_stream(im_audio_controller_t *controller,
                                              im_audio_stream_t stream)
{
    im_aic_adapter_t *adapter = im_aic_context_get(controller);

    adapter->configured_dai_stream_mask &= ~(uint32_t)stream;
    if (adapter->configured_dai_stream_mask == 0U) {
        adapter->dai_format = IM_AUDIO_DAI_FORMAT_I2S;
        adapter->shared_sample_rate = (im_audio_sample_rate_t)0U;
    }
    return IM_OK;
}

static error_code_t im_aic_start(im_audio_controller_t *controller,
                                 im_audio_stream_t stream,
                                 im_audio_transfer_mode_t mode)
{
    im_aic_adapter_t *adapter = im_aic_context_get(controller);
    hal_aic_transfer_mode_t hal_mode;
    hal_aic_stream_t hal_stream;
    error_code_t ret;

    ret = im_aic_stream_convert(stream, &hal_stream);
    if (ret != IM_OK) {
        return ret;
    }
    ret = im_aic_transfer_mode_convert(mode, &hal_mode);
    if (ret != IM_OK) {
        return ret;
    }

    return hal_aic_stream_start(im_aic_hal(adapter), hal_stream, hal_mode);
}

static error_code_t im_aic_stop(im_audio_controller_t *controller,
                                im_audio_stream_t stream)
{
    im_aic_adapter_t *adapter = im_aic_context_get(controller);
    hal_aic_stream_t hal_stream;
    error_code_t ret;

    ret = im_aic_stream_convert(stream, &hal_stream);
    if (ret != IM_OK) {
        return ret;
    }

    return hal_aic_stream_stop(im_aic_hal(adapter), hal_stream);
}

static const im_audio_controller_ops_t s_im_aic_ops = {
    .init = im_aic_init,
    .deinit = im_aic_deinit,
    .configure_stream = im_aic_configure_stream,
    .configure_dai = im_aic_configure_dai,
    .unconfigure_stream = im_aic_unconfigure_stream,
    .get_dma_endpoint = im_aic_dma_endpoint_get,
    .configure_fifo_threshold = im_aic_fifo_threshold_configure,
    .start = im_aic_start,
    .stop = im_aic_stop,
};

static hal_aic_handle_t s_hal_aic;

error_code_t im_aic_adapter_register(im_aic_adapter_t *adapter,
                                     im_aic_instance_t instance,
                                     const im_aic_adapter_config_t *config)
{
    im_aic_adapter_t default_adapter = {0};
    error_code_t ret;

    IM_PARAM_CHECK(adapter != NULL);
    IM_PARAM_CHECK(config != NULL);
    IM_PARAM_CHECK(instance == IM_AIC_INSTANCE_0);
    IM_PARAM_CHECK((config->mono_capture_channel == IM_AIC_CAPTURE_LEFT) ||
                   (config->mono_capture_channel == IM_AIC_CAPTURE_RIGHT));
    IM_PARAM_CHECK(im_aic_connection_is_valid(&config->connection));
    IM_PARAM_CHECK(!config->capture_echo_cancellation ||
                   (config->mono_capture_channel == IM_AIC_CAPTURE_LEFT));

    ret = hal_aic_handle_init(&s_hal_aic, AIC);
    if (ret != IM_OK) {
        return ret;
    }

    *adapter = default_adapter;
    adapter->controller.name = "aic";
    adapter->controller.ops = &s_im_aic_ops;
    adapter->controller.capabilities = &s_im_aic_capabilities;
    adapter->controller.driver_data = adapter;
    adapter->controller.state = IM_AUDIO_CONTROLLER_STATE_RESET;
    adapter->hal = &s_hal_aic;
    adapter->config = config;

    return IM_OK;
}

error_code_t im_aic_adapter_state_get(const im_aic_adapter_t *adapter,
                                      im_aic_state_t *state_out)
{
    IM_PARAM_CHECK(adapter != NULL);
    IM_PARAM_CHECK(state_out != NULL);
    if (adapter->hal == NULL) {
        return IM_ERR_NOT_READY;
    }

    switch (im_aic_hal(adapter)->state) {
    case HAL_AIC_STATE_RESET:
        *state_out = IM_AIC_STATE_RESET;
        break;
    case HAL_AIC_STATE_READY:
        *state_out = IM_AIC_STATE_READY;
        break;
    case HAL_AIC_STATE_ACTIVE:
        *state_out = IM_AIC_STATE_ACTIVE;
        break;
    case HAL_AIC_STATE_ERROR:
        *state_out = IM_AIC_STATE_ERROR;
        break;
    default:
        return IM_ERR_NOT_READY;
    }
    return IM_OK;
}

error_code_t im_aic_adapter_icodec_reset_assert(void *context)
{
    const im_aic_adapter_t *adapter = (const im_aic_adapter_t *)context;

    IM_PARAM_CHECK(adapter != NULL);
    if (adapter->hal == NULL) {
        return IM_ERR_NOT_READY;
    }
    return hal_aic_internal_codec_reset_assert(im_aic_hal(adapter));
}

error_code_t im_aic_adapter_icodec_reset_deassert(void *context)
{
    const im_aic_adapter_t *adapter = (const im_aic_adapter_t *)context;

    IM_PARAM_CHECK(adapter != NULL);
    if (adapter->hal == NULL) {
        return IM_ERR_NOT_READY;
    }
    return hal_aic_internal_codec_reset_deassert(im_aic_hal(adapter));
}
