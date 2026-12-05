#include "im_audio_controller_adapter.h"

#include "im_check.h"
#include "im_audio_util.h"

static bool im_audio_controller_state_is_valid(im_audio_controller_state_t state)
{
    return (uint32_t)state <= (uint32_t)IM_AUDIO_CONTROLLER_STATE_ERROR;
}

static bool im_audio_sample_rate_is_valid(im_audio_sample_rate_t sample_rate)
{
    switch (sample_rate) {
    case IM_AUDIO_SAMPLE_RATE_5512_HZ:
    case IM_AUDIO_SAMPLE_RATE_8000_HZ:
    case IM_AUDIO_SAMPLE_RATE_11025_HZ:
    case IM_AUDIO_SAMPLE_RATE_12000_HZ:
    case IM_AUDIO_SAMPLE_RATE_16000_HZ:
    case IM_AUDIO_SAMPLE_RATE_22050_HZ:
    case IM_AUDIO_SAMPLE_RATE_24000_HZ:
    case IM_AUDIO_SAMPLE_RATE_32000_HZ:
    case IM_AUDIO_SAMPLE_RATE_44100_HZ:
    case IM_AUDIO_SAMPLE_RATE_48000_HZ:
    case IM_AUDIO_SAMPLE_RATE_64000_HZ:
    case IM_AUDIO_SAMPLE_RATE_88200_HZ:
    case IM_AUDIO_SAMPLE_RATE_96000_HZ:
    case IM_AUDIO_SAMPLE_RATE_176400_HZ:
    case IM_AUDIO_SAMPLE_RATE_192000_HZ:
        return true;
    default:
        return false;
    }
}

static bool im_audio_sample_width_is_valid(im_audio_sample_width_t sample_width)
{
    switch (sample_width) {
    case IM_AUDIO_SAMPLE_WIDTH_8_BITS:
    case IM_AUDIO_SAMPLE_WIDTH_16_BITS:
    case IM_AUDIO_SAMPLE_WIDTH_18_BITS:
    case IM_AUDIO_SAMPLE_WIDTH_20_BITS:
    case IM_AUDIO_SAMPLE_WIDTH_24_BITS:
    case IM_AUDIO_SAMPLE_WIDTH_32_BITS:
        return true;
    default:
        return false;
    }
}

static bool im_audio_stream_format_is_valid(const im_audio_stream_format_t *format)
{
    return (format != NULL) &&
           im_audio_sample_rate_is_valid(format->sample_rate) &&
           im_audio_sample_width_is_valid(format->sample_width) &&
           ((format->channels == 1U) || (format->channels == 2U));
}

static bool im_audio_dai_config_is_valid(const im_audio_dai_config_t *config)
{
    return (config != NULL) &&
           im_audio_stream_format_is_valid(&config->stream_format) &&
           ((uint32_t)config->bus.format <=
            (uint32_t)IM_AUDIO_DAI_FORMAT_PCM_B) &&
           ((uint32_t)config->bus.bit_clock_role <=
            (uint32_t)IM_AUDIO_DAI_CLOCK_CODEC_MASTER) &&
           ((uint32_t)config->bus.frame_clock_role <=
            (uint32_t)IM_AUDIO_DAI_CLOCK_CODEC_MASTER) &&
           ((uint32_t)config->bus.bit_clock_polarity <=
            (uint32_t)IM_AUDIO_DAI_CLOCK_POLARITY_INVERTED) &&
           ((uint32_t)config->bus.frame_clock_polarity <=
            (uint32_t)IM_AUDIO_DAI_CLOCK_POLARITY_INVERTED) &&
           ((uint32_t)config->bus.channel_order <=
            (uint32_t)IM_AUDIO_DAI_CHANNEL_ORDER_RIGHT_FIRST);
}

static bool im_audio_controller_is_valid(const im_audio_controller_t *controller)
{
    const im_audio_controller_capabilities_t *capabilities;
    const im_audio_controller_ops_t *ops;

    if ((controller == NULL) || (controller->name == NULL) ||
        (controller->ops == NULL) || (controller->capabilities == NULL) ||
        !im_audio_controller_state_is_valid(controller->state)) {
        return false;
    }

    capabilities = controller->capabilities;
    ops = controller->ops;

    return (ops->init != NULL) && (ops->deinit != NULL) &&
           (ops->configure_stream != NULL) &&
           (ops->unconfigure_stream != NULL) &&
           (ops->start != NULL) && (ops->stop != NULL) &&
           (((capabilities->transfer_mode_mask &
              (uint32_t)IM_AUDIO_TRANSFER_DMA) == 0U) ||
            (ops->get_dma_endpoint != NULL)) &&
           im_audio_stream_mask_is_valid(capabilities->stream_mask) &&
           ((capabilities->dai_stream_mask &
             ~capabilities->stream_mask) == 0U) &&
           im_audio_transfer_mode_mask_is_valid(capabilities->transfer_mode_mask) &&
           ((capabilities->dai_stream_mask == 0U) ||
            (ops->configure_dai != NULL));
}

static bool im_audio_controller_stream_is_supported(const im_audio_controller_t *controller,
                                                    im_audio_stream_t stream)
{
    return (controller->capabilities->stream_mask & (uint32_t)stream) != 0U;
}

error_code_t im_audio_controller_init(im_audio_controller_t *controller)
{
    error_code_t ret;

    IM_PARAM_CHECK(im_audio_controller_is_valid(controller));

    if (controller->state != IM_AUDIO_CONTROLLER_STATE_RESET) {
        return IM_ERR_BUSY;
    }

    ret = controller->ops->init(controller);
    if (ret != IM_OK) {
        return ret;
    }

    controller->active_stream_mask = 0U;
    controller->state = IM_AUDIO_CONTROLLER_STATE_READY;

    return IM_OK;
}

error_code_t im_audio_controller_deinit(im_audio_controller_t *controller)
{
    error_code_t ret;

    IM_PARAM_CHECK(im_audio_controller_is_valid(controller));

    if (controller->state == IM_AUDIO_CONTROLLER_STATE_RESET) {
        return IM_OK;
    }
    if (controller->active_stream_mask != 0U) {
        return IM_ERR_BUSY;
    }

    ret = controller->ops->deinit(controller);
    if (ret != IM_OK) {
        controller->state = IM_AUDIO_CONTROLLER_STATE_ERROR;
        return ret;
    }

    controller->state = IM_AUDIO_CONTROLLER_STATE_RESET;
    return IM_OK;
}

error_code_t im_audio_controller_stream_configure(im_audio_controller_t *controller,
                                                  im_audio_stream_t stream,
                                                  const im_audio_stream_format_t *format)
{
    IM_PARAM_CHECK(im_audio_controller_is_valid(controller));
    IM_PARAM_CHECK(im_audio_stream_is_single(stream));
    IM_PARAM_CHECK(im_audio_stream_format_is_valid(format));

    if (controller->state != IM_AUDIO_CONTROLLER_STATE_READY) {
        return IM_ERR_NOT_READY;
    }
    if (!im_audio_controller_stream_is_supported(controller, stream)) {
        return IM_ERR_UNSUPPORTED;
    }
    if ((controller->active_stream_mask & (uint32_t)stream) != 0U) {
        return IM_ERR_BUSY;
    }

    return controller->ops->configure_stream(controller, stream, format);
}

error_code_t im_audio_controller_dai_configure(im_audio_controller_t *controller,
                                               im_audio_stream_t stream,
                                               const im_audio_dai_config_t *config)
{
    IM_PARAM_CHECK(im_audio_controller_is_valid(controller));
    IM_PARAM_CHECK(im_audio_stream_is_single(stream));
    IM_PARAM_CHECK(im_audio_dai_config_is_valid(config));

    if (controller->state != IM_AUDIO_CONTROLLER_STATE_READY) {
        return IM_ERR_NOT_READY;
    }
    if ((controller->capabilities->dai_stream_mask &
         (uint32_t)stream) == 0U) {
        return IM_ERR_UNSUPPORTED;
    }
    if (controller->active_stream_mask != 0U) {
        return IM_ERR_BUSY;
    }

    return controller->ops->configure_dai(controller, stream, config);
}

error_code_t im_audio_controller_stream_unconfigure(im_audio_controller_t *controller,
                                                    im_audio_stream_t stream)
{
    IM_PARAM_CHECK(im_audio_controller_is_valid(controller));
    IM_PARAM_CHECK(im_audio_stream_is_single(stream));

    if (controller->state != IM_AUDIO_CONTROLLER_STATE_READY) {
        return IM_ERR_NOT_READY;
    }
    if (!im_audio_controller_stream_is_supported(controller, stream)) {
        return IM_ERR_UNSUPPORTED;
    }
    if ((controller->active_stream_mask & (uint32_t)stream) != 0U) {
        return IM_ERR_BUSY;
    }

    return controller->ops->unconfigure_stream(controller, stream);
}

error_code_t im_audio_controller_stream_start(im_audio_controller_t *controller,
                                              im_audio_stream_t stream,
                                              im_audio_transfer_mode_t mode)
{
    error_code_t ret;

    IM_PARAM_CHECK(im_audio_controller_is_valid(controller));
    IM_PARAM_CHECK(im_audio_stream_is_single(stream));
    IM_PARAM_CHECK(im_audio_transfer_mode_is_single(mode));

    if (controller->state != IM_AUDIO_CONTROLLER_STATE_READY) {
        return IM_ERR_NOT_READY;
    }
    if (!im_audio_controller_stream_is_supported(controller, stream) ||
        ((controller->capabilities->transfer_mode_mask &
          (uint32_t)mode) == 0U)) {
        return IM_ERR_UNSUPPORTED;
    }
    if ((controller->active_stream_mask & (uint32_t)stream) != 0U) {
        return IM_ERR_BUSY;
    }

    ret = controller->ops->start(controller, stream, mode);
    if (ret != IM_OK) {
        return ret;
    }

    controller->active_stream_mask |= (uint32_t)stream;
    return IM_OK;
}

error_code_t im_audio_controller_stream_stop(im_audio_controller_t *controller,
                                             im_audio_stream_t stream)
{
    error_code_t ret;

    IM_PARAM_CHECK(im_audio_controller_is_valid(controller));
    IM_PARAM_CHECK(im_audio_stream_is_single(stream));

    if (controller->state == IM_AUDIO_CONTROLLER_STATE_RESET) {
        return IM_ERR_NOT_READY;
    }
    if (!im_audio_controller_stream_is_supported(controller, stream)) {
        return IM_ERR_UNSUPPORTED;
    }
    if ((controller->active_stream_mask & (uint32_t)stream) == 0U) {
        return IM_OK;
    }

    ret = controller->ops->stop(controller, stream);
    if (ret != IM_OK) {
        return ret;
    }

    controller->active_stream_mask &= ~(uint32_t)stream;
    return IM_OK;
}

error_code_t im_audio_controller_stream_post_stop(im_audio_controller_t *controller,
                                                  im_audio_stream_t stream)
{
    IM_PARAM_CHECK(im_audio_controller_is_valid(controller));
    IM_PARAM_CHECK(im_audio_stream_is_single(stream));

    if (controller->state == IM_AUDIO_CONTROLLER_STATE_RESET) {
        return IM_ERR_NOT_READY;
    }
    if (!im_audio_controller_stream_is_supported(controller, stream)) {
        return IM_ERR_UNSUPPORTED;
    }
    if ((controller->active_stream_mask & (uint32_t)stream) != 0U) {
        return IM_ERR_BUSY;
    }
    if (controller->ops->post_stop == NULL) {
        return IM_OK;
    }

    return controller->ops->post_stop(controller, stream);
}

error_code_t im_audio_controller_dma_endpoint_get(im_audio_controller_t *controller,
                                                  im_audio_stream_t stream,
                                                  const im_audio_stream_format_t *format,
                                                  uint32_t fifo_threshold,
                                                  im_audio_dma_endpoint_t *endpoint_out)
{
    IM_PARAM_CHECK(im_audio_controller_is_valid(controller));
    IM_PARAM_CHECK(im_audio_stream_is_single(stream));
    IM_PARAM_CHECK(im_audio_stream_format_is_valid(format));
    IM_PARAM_CHECK(endpoint_out != NULL);

    if (controller->state != IM_AUDIO_CONTROLLER_STATE_READY) {
        return IM_ERR_NOT_READY;
    }
    if (!im_audio_controller_stream_is_supported(controller, stream)) {
        return IM_ERR_UNSUPPORTED;
    }
    if ((controller->active_stream_mask & (uint32_t)stream) != 0U) {
        return IM_ERR_BUSY;
    }
    if ((controller->capabilities->transfer_mode_mask &
         (uint32_t)IM_AUDIO_TRANSFER_DMA) == 0U) {
        return IM_ERR_UNSUPPORTED;
    }

    return controller->ops->get_dma_endpoint(controller,
                                             stream,
                                             format,
                                             fifo_threshold,
                                             endpoint_out);
}

error_code_t im_audio_controller_fifo_threshold_configure(im_audio_controller_t *controller,
                                                          im_audio_stream_t stream,
                                                          uint32_t fifo_threshold)
{
    IM_PARAM_CHECK(im_audio_controller_is_valid(controller));
    IM_PARAM_CHECK(im_audio_stream_is_single(stream));
    IM_PARAM_CHECK(fifo_threshold != 0U);

    if (controller->state != IM_AUDIO_CONTROLLER_STATE_READY) {
        return IM_ERR_NOT_READY;
    }
    if (!im_audio_controller_stream_is_supported(controller, stream)) {
        return IM_ERR_UNSUPPORTED;
    }
    if ((controller->active_stream_mask & (uint32_t)stream) != 0U) {
        return IM_ERR_BUSY;
    }
    if (controller->ops->configure_fifo_threshold == NULL) {
        return IM_ERR_UNSUPPORTED;
    }

    return controller->ops->configure_fifo_threshold(controller,
                                                     stream,
                                                     fifo_threshold);
}
