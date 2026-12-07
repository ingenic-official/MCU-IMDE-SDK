#include <stdlib.h>
#include <string.h>
#include "im_af_format_convert.h"
#include "im_log.h"

typedef struct {
    im_af_pcm_format_t input_format;
    im_af_pcm_format_t output_format;
    im_af_pcm_format_t sample_format;
    im_af_pcm_format_t working_format;
    const im_af_format_convert_ops_t *rate_conv_ops;
    im_af_sample_rate_convert_t *rate_conv;
    uint8_t *sample_buffer;
    uint32_t sample_capacity;
    uint8_t *channel_buffer;
    uint32_t channel_capacity;
    uint8_t *sample_rate_buffer;
    uint32_t sample_rate_capacity;
    bool sample_conversion;
    bool channel_conversion;
    bool rate_conversion;
} im_af_format_convert_context_t;

struct im_af_format_convert {
    const im_af_format_convert_ops_t *ops;
    void *context;
};

static int im_af_format_convert_ensure_buffer(uint8_t **buffer, uint32_t *capacity,
                                               uint32_t required)
{
    uint32_t new_capacity;
    uint8_t *new_buffer;

    if (required <= *capacity) {
        return IM_AF_OK;
    }
    new_capacity = *capacity == 0u ? 1024u : *capacity;
    while (new_capacity < required) {
        if (new_capacity > UINT32_MAX / 2u) {
            new_capacity = required;
            break;
        }
        new_capacity *= 2u;
    }
    new_buffer = (uint8_t *)realloc(*buffer, new_capacity);
    if (new_buffer == NULL) {
        IM_LOGE("im_af format convert: cannot grow buffer to %lu bytes",
                (unsigned long)new_capacity);
        return IM_AF_ERR_NO_RESOURCE;
    }
    *buffer = new_buffer;
    *capacity = new_capacity;
    return IM_AF_OK;
}

static im_af_pcm_format_t im_af_format_convert_s16_format(const im_af_pcm_format_t *format)
{
    im_af_pcm_format_t result = *format;

    result.bits_per_sample = 16u;
    result.sample_format = IM_AF_SAMPLE_S16LE;
    return result;
}

static int im_af_format_convert_ops_init(const im_af_pcm_format_t *input_format,
                                          const im_af_pcm_format_t *output_format,
                                          void **context_out)
{
    im_af_format_convert_context_t *adapter;
    im_af_pcm_format_t sample_rate_output_format;
    int ret;

    if (context_out == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    *context_out = NULL;
    if (!im_af_pcm_format_valid(input_format) ||
        !im_af_pcm_format_valid(output_format)) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    if (input_format->channels != output_format->channels &&
        input_format->channels != 1u && output_format->channels != 1u) {
        IM_LOGE("im_af format convert: unsupported channel conversion "
                "%u -> %u", input_format->channels, output_format->channels);
        return IM_AF_ERR_UNSUPPORTED;
    }
    adapter = (im_af_format_convert_context_t *)calloc(1u, sizeof(*adapter));
    if (adapter == NULL) {
        IM_LOGE("im_af format convert: out of memory");
        return IM_AF_ERR_NO_RESOURCE;
    }
    adapter->input_format = *input_format;
    adapter->output_format = *output_format;
    adapter->sample_format = im_af_format_convert_s16_format(input_format);
    adapter->working_format = im_af_format_convert_s16_format(output_format);
    adapter->working_format.sample_rate_hz = input_format->sample_rate_hz;
    if (input_format->sample_format != IM_AF_SAMPLE_S16LE ||
        input_format->bits_per_sample != 16u) {
        adapter->sample_conversion = true;
    } else {
        adapter->sample_conversion = false;
    }
    adapter->channel_conversion = input_format->channels != output_format->channels;
    adapter->rate_conversion = input_format->sample_rate_hz != output_format->sample_rate_hz;
    if (adapter->rate_conversion) {
        void *sample_rate_context = NULL;

        sample_rate_output_format = im_af_format_convert_s16_format(output_format);
        ret = im_af_sample_rate_convert_get_ops(&adapter->rate_conv_ops);
        if (ret != IM_AF_OK || adapter->rate_conv_ops == NULL ||
            adapter->rate_conv_ops->init == NULL ||
            adapter->rate_conv_ops->process == NULL ||
            adapter->rate_conv_ops->deinit == NULL) {
            IM_LOGE("im_af format convert: sample rate converter unavailable, "
                    "ret=%d", ret);
            free(adapter);
            return ret != IM_AF_OK ? ret : IM_AF_ERR_UNSUPPORTED;
        }
        ret = adapter->rate_conv_ops->init(&adapter->working_format,
                                           &sample_rate_output_format,
                                           &sample_rate_context);
        if (ret != IM_AF_OK) {
            IM_LOGE("im_af format convert: sample rate init failed, "
                    "%lu -> %lu Hz ret=%d",
                    (unsigned long)adapter->working_format.sample_rate_hz,
                    (unsigned long)sample_rate_output_format.sample_rate_hz,
                    ret);
            if (sample_rate_context != NULL) {
                adapter->rate_conv_ops->deinit(sample_rate_context);
            }
            free(adapter);
            return ret;
        }
        if (sample_rate_context == NULL) {
            IM_LOGE("im_af format convert: sample rate converter returned "
                    "no context");
            free(adapter);
            return IM_AF_ERR_BAD_STATE;
        }
        adapter->rate_conv = (im_af_sample_rate_convert_t *)sample_rate_context;
    }
    *context_out = adapter;
    return IM_AF_OK;
}

static int im_af_format_convert_ops_process(void *context, const void *input,
                                             uint32_t input_bytes,
                                             uint32_t *consumed_bytes,
                                             void *output,
                                             uint32_t output_capacity,
                                             uint32_t *output_bytes)
{
    im_af_format_convert_context_t *adapter =
        (im_af_format_convert_context_t *)context;
    uint32_t input_frame_bytes;
    uint32_t input_frames;
    uint32_t sample_bytes;
    uint32_t working_bytes;
    uint32_t converted_bytes;
    const void *working_input;
    const void *converted_input;
    int ret;

    if (adapter == NULL || consumed_bytes == NULL || output == NULL ||
        output_bytes == NULL || output_capacity == 0u ||
        (input == NULL && input_bytes != 0u)) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    *consumed_bytes = 0u;
    *output_bytes = 0u;
    input_frame_bytes = im_af_frame_bytes(&adapter->input_format);
    if (input_frame_bytes == 0u || input_bytes % input_frame_bytes != 0u) {
        return IM_AF_ERR_FORMAT;
    }
    if (input_bytes == 0u) {
        return IM_AF_OK;
    }
    input_frames = input_bytes / input_frame_bytes;
    sample_bytes = im_af_frame_bytes(&adapter->sample_format);
    if (input_frames > UINT32_MAX / sample_bytes) {
        return IM_AF_ERR_OVERFLOW;
    }

    if (adapter->sample_conversion) {
        ret = im_af_format_convert_ensure_buffer(&adapter->sample_buffer,
                                                        &adapter->sample_capacity,
                                                        input_frames * sample_bytes);
        if (ret != IM_AF_OK) {
            return ret;
        }
        ret = im_af_sample_format_convert(&adapter->input_format, input,
                                                 &adapter->sample_format,
                                                 adapter->sample_buffer,
                                                 input_frames);
        if (ret != IM_AF_OK) {
            return ret;
        }
        working_input = adapter->sample_buffer;
    } else {
        working_input = input;
    }

    if (adapter->channel_conversion) {
        uint32_t channel_bytes = im_af_frame_bytes(&adapter->working_format);

        if (input_frames > UINT32_MAX / channel_bytes) {
            return IM_AF_ERR_OVERFLOW;
        }
        ret = im_af_format_convert_ensure_buffer(&adapter->channel_buffer,
                                                  &adapter->channel_capacity,
                                                  input_frames * channel_bytes);
        if (ret != IM_AF_OK) {
            return ret;
        }
        ret = im_af_channel_convert_s16((const int16_t *)working_input,
                                               adapter->input_format.channels,
                                               (int16_t *)adapter->channel_buffer,
                                               adapter->output_format.channels, input_frames);
        if (ret != IM_AF_OK) {
            return ret;
        }
        working_input = adapter->channel_buffer;
    }
    working_bytes = input_frames * im_af_frame_bytes(&adapter->working_format);

    converted_input = working_input;
    converted_bytes = working_bytes;
    if (adapter->rate_conversion) {
        im_af_pcm_format_t working_output_format =
            im_af_format_convert_s16_format(&adapter->output_format);
        void *rate_output;
        uint32_t rate_capacity;
        uint32_t consumed = 0u;

        if (adapter->output_format.sample_format == IM_AF_SAMPLE_S16LE &&
            adapter->output_format.bits_per_sample == 16u) {
            rate_output = output;
            rate_capacity = output_capacity;
        } else {
            uint32_t output_frame_bytes = im_af_frame_bytes(
                &adapter->output_format);
            uint32_t working_frame_bytes = im_af_frame_bytes(
                &working_output_format);
            uint32_t output_frames = output_frame_bytes == 0u ? 0u :
                                      output_capacity / output_frame_bytes;

            if (output_frames == 0u ||
                output_frames > UINT32_MAX / working_frame_bytes) {
                return IM_AF_ERR_OVERFLOW;
            }
            rate_capacity = output_frames * working_frame_bytes;
            ret = im_af_format_convert_ensure_buffer(
                &adapter->sample_rate_buffer, &adapter->sample_rate_capacity,
                rate_capacity);
            if (ret != IM_AF_OK) {
                return ret;
            }
            rate_output = adapter->sample_rate_buffer;
        }

        converted_bytes = 0u;
        ret = adapter->rate_conv_ops->process(adapter->rate_conv, working_input, working_bytes,
                                              &consumed, rate_output, rate_capacity,
                                              &converted_bytes);
        if (ret != IM_AF_OK) {
            return ret;
        }
        if (consumed != working_bytes || converted_bytes > rate_capacity) {
            return IM_AF_ERR_FORMAT;
        }
        if (converted_bytes == 0u) {
            *consumed_bytes = input_bytes;
            return IM_AF_OK;
        }
        converted_input = rate_output;
    }

    if (adapter->output_format.sample_format == IM_AF_SAMPLE_S16LE &&
        adapter->output_format.bits_per_sample == 16u) {
        if (output_capacity < converted_bytes) {
            return IM_AF_ERR_OVERFLOW;
        }
        if (converted_input != output) {
            memcpy(output, converted_input, converted_bytes);
        }
        *output_bytes = converted_bytes;
    } else {
        im_af_pcm_format_t converted_format =
            im_af_format_convert_s16_format(&adapter->output_format);
        uint32_t output_frame_bytes = im_af_frame_bytes(&adapter->output_format);
        uint32_t converted_frame_bytes = im_af_frame_bytes(&converted_format);
        uint32_t output_frames = converted_frame_bytes == 0u ? 0u :
                                 converted_bytes / converted_frame_bytes;

        if (converted_frame_bytes == 0u ||
            converted_bytes % converted_frame_bytes != 0u ||
            output_frames > UINT32_MAX / output_frame_bytes) {
            return IM_AF_ERR_FORMAT;
        }
        if (output_frames > output_capacity / output_frame_bytes) {
            return IM_AF_ERR_OVERFLOW;
        }
        /* Expanding samples in place would overwrite the next input sample. */
        if (converted_input == output && output_frame_bytes > converted_frame_bytes) {
            ret = im_af_format_convert_ensure_buffer(&adapter->sample_buffer,
                                                      &adapter->sample_capacity,
                                                      converted_bytes);
            if (ret != IM_AF_OK) {
                return ret;
            }
            memcpy(adapter->sample_buffer, converted_input, converted_bytes);
            converted_input = adapter->sample_buffer;
        }
        ret = im_af_sample_format_convert(
            &converted_format, converted_input, &adapter->output_format,
            output, output_frames);
        if (ret != IM_AF_OK) {
            return ret;
        }
        *output_bytes = output_frames * output_frame_bytes;
    }
    *consumed_bytes = input_bytes;
    return IM_AF_OK;
}

static uint32_t im_af_format_convert_ops_get_input_capacity(
    const void *context, uint32_t output_bytes)
{
    const im_af_format_convert_context_t *adapter =
        (const im_af_format_convert_context_t *)context;
    uint64_t input_frames;
    uint32_t input_frame_bytes;
    uint32_t output_frame_bytes;

    if (adapter == NULL || adapter->input_format.sample_rate_hz == 0u ||
        adapter->output_format.sample_rate_hz == 0u ||
        (input_frame_bytes = im_af_frame_bytes(&adapter->input_format)) == 0u ||
        (output_frame_bytes = im_af_frame_bytes(&adapter->output_format)) == 0u ||
        output_bytes % output_frame_bytes != 0u) {
        return 0u;
    }
    input_frames = output_bytes / output_frame_bytes;
    if (adapter->rate_conversion) {
        if (input_frames > UINT64_MAX /
            adapter->input_format.sample_rate_hz) {
            return 0u;
        }
        input_frames *= adapter->input_format.sample_rate_hz;
        if (input_frames > UINT64_MAX -
            (adapter->output_format.sample_rate_hz - 1u)) {
            return 0u;
        }
        input_frames = (input_frames +
                        adapter->output_format.sample_rate_hz - 1u) /
                        adapter->output_format.sample_rate_hz;
    }
    if (input_frames > UINT32_MAX / input_frame_bytes) {
        return 0u;
    }
    return (uint32_t)input_frames * input_frame_bytes;
}

static void im_af_format_convert_ops_deinit(void *context)
{
    im_af_format_convert_context_t *adapter =
        (im_af_format_convert_context_t *)context;

    if (adapter == NULL) {
        return;
    }
    if (adapter->rate_conv_ops != NULL &&
        adapter->rate_conv != NULL &&
        adapter->rate_conv_ops->deinit != NULL) {
        adapter->rate_conv_ops->deinit(adapter->rate_conv);
    }
    free(adapter->sample_buffer);
    free(adapter->channel_buffer);
    free(adapter->sample_rate_buffer);
    free(adapter);
}

static const im_af_format_convert_ops_t g_fmt_conv_ops = {
    .init = im_af_format_convert_ops_init,
    .process = im_af_format_convert_ops_process,
    .get_input_capacity = im_af_format_convert_ops_get_input_capacity,
    .deinit = im_af_format_convert_ops_deinit,
};

int im_af_format_convert_get_ops(const im_af_format_convert_ops_t **ops_out)
{
    if (ops_out == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    *ops_out = &g_fmt_conv_ops;
    return IM_AF_OK;
}

int im_af_format_convert_init(const im_af_pcm_format_t *input_format,
                              const im_af_pcm_format_t *output_format,
                              im_af_format_convert_t **converter_out)
{
    im_af_format_convert_t *converter;
    const im_af_format_convert_ops_t *ops = NULL;
    int ret;

    if (input_format == NULL || output_format == NULL ||
        converter_out == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    *converter_out = NULL;
    ret = im_af_format_convert_get_ops(&ops);
    if (ret != IM_AF_OK || ops == NULL || ops->init == NULL ||
        ops->process == NULL || ops->get_input_capacity == NULL ||
        ops->deinit == NULL) {
        return ret != IM_AF_OK ? ret : IM_AF_ERR_UNSUPPORTED;
    }
    converter = (im_af_format_convert_t *)calloc(1u, sizeof(*converter));
    if (converter == NULL) {
        IM_LOGE("im_af format convert: out of memory");
        return IM_AF_ERR_NO_RESOURCE;
    }
    ret = ops->init(input_format, output_format, &converter->context);
    if (ret != IM_AF_OK) {
        IM_LOGE("im_af format convert: init failed, ret=%d", ret);
        free(converter);
        return ret;
    }
    converter->ops = ops;
    *converter_out = converter;
    return IM_AF_OK;
}

int im_af_format_convert_process(im_af_format_convert_t *converter,
                                 const void *input, uint32_t input_bytes,
                                 uint32_t *consumed_bytes, void *output,
                                 uint32_t output_capacity,
                                 uint32_t *output_bytes)
{
    if (converter == NULL || converter->ops == NULL ||
        converter->ops->process == NULL) {
        return IM_AF_ERR_BAD_STATE;
    }
    return converter->ops->process(converter->context, input, input_bytes,
                                   consumed_bytes, output, output_capacity,
                                   output_bytes);
}

uint32_t im_af_format_convert_get_input_capacity(
    const im_af_format_convert_t *converter, uint32_t output_bytes)
{
    if (converter == NULL || converter->ops == NULL ||
        converter->ops->get_input_capacity == NULL) {
        return 0u;
    }
    return converter->ops->get_input_capacity(converter->context, output_bytes);
}

void im_af_format_convert_deinit(im_af_format_convert_t *converter)
{
    if (converter == NULL) {
        return;
    }
    if (converter->ops != NULL && converter->ops->deinit != NULL) {
        converter->ops->deinit(converter->context);
    }
    free(converter);
}
