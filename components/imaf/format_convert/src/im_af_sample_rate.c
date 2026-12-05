#include <stdlib.h>
#include <string.h>
#include "im_af_format_convert.h"
#include "im_log.h"

#ifdef CONFIG_THIRD_PARTY_AF_RESAMPLE
#include <af_resample.h>
#endif

/* Sample-rate conversion is kept as a separate stage because af_resample
 * consumes S16 samples after the composite converter has normalized them. */
struct im_af_sample_rate_convert {
    im_af_pcm_format_t input_format;
    im_af_pcm_format_t output_format;
    bool passthrough;
#ifdef CONFIG_THIRD_PARTY_AF_RESAMPLE
    af_resample_t *af;
#endif
};

static bool im_af_sample_rate_convert_format_supported(const im_af_pcm_format_t *format)
{
    return format != NULL && im_af_pcm_format_valid(format) &&
           format->sample_format == IM_AF_SAMPLE_S16LE &&
           format->bits_per_sample == 16u;
}

static int im_af_sample_rate_convert_init(
    const im_af_pcm_format_t *input_format,
    const im_af_pcm_format_t *output_format, void **context_out)
{
    im_af_sample_rate_convert_t *converter;

    if (context_out == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    *context_out = NULL;
    if (!im_af_sample_rate_convert_format_supported(input_format) ||
        !im_af_sample_rate_convert_format_supported(output_format) ||
        input_format->channels != output_format->channels) {
        IM_LOGE("im_af resample: unsupported formats or channel mismatch");
        return IM_AF_ERR_FORMAT;
    }
    converter = (im_af_sample_rate_convert_t *)calloc(1u, sizeof(*converter));
    if (converter == NULL) {
        IM_LOGE("im_af resample: out of memory");
        return IM_AF_ERR_NO_RESOURCE;
    }
    converter->input_format = *input_format;
    converter->output_format = *output_format;
    converter->passthrough = im_af_pcm_format_equal(input_format, output_format);
    if (!converter->passthrough) {
#ifdef CONFIG_THIRD_PARTY_AF_RESAMPLE
        converter->af = af_resample_init(AF_S16LE,
                                         (int)input_format->channels,
                                         (int)input_format->sample_rate_hz,
                                         (int)output_format->sample_rate_hz,
                                         64);
        if (converter->af == NULL) {
            IM_LOGE("im_af resample: af_resample_init failed, %lu -> %lu Hz",
                    (unsigned long)input_format->sample_rate_hz,
                    (unsigned long)output_format->sample_rate_hz);
            free(converter);
            return IM_AF_ERR_NO_RESOURCE;
        }
#else
        IM_LOGE("im_af resample: CONFIG_THIRD_PARTY_AF_RESAMPLE is not enabled");
        free(converter);
        return IM_AF_ERR_UNSUPPORTED;
#endif
    }
    *context_out = converter;
    return IM_AF_OK;
}

static int im_af_sample_rate_convert_process(void *context, const void *input, uint32_t input_bytes,
                                          uint32_t *consumed_bytes, void *output,
                                          uint32_t output_capacity, uint32_t *output_bytes)
{
    im_af_sample_rate_convert_t *converter = (im_af_sample_rate_convert_t *)context;
    uint32_t input_frame_bytes;
#ifdef CONFIG_THIRD_PARTY_AF_RESAMPLE
    int converted;
#endif

    if (converter == NULL || consumed_bytes == NULL || output == NULL ||
        output_bytes == NULL || (input == NULL && input_bytes != 0u)) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    input_frame_bytes = im_af_frame_bytes(&converter->input_format);
    if (input_frame_bytes == 0u || input_bytes % input_frame_bytes != 0u) {
        return IM_AF_ERR_FORMAT;
    }
    *consumed_bytes = 0u;
    *output_bytes = 0u;
    if (input_bytes == 0u) {
        return IM_AF_OK;
    }
    if (converter->passthrough) {
        if (output_capacity < input_bytes) {
            return IM_AF_ERR_OVERFLOW;
        }
        if (input_bytes != 0u) {
            memcpy(output, input, input_bytes);
        }
        *consumed_bytes = input_bytes;
        *output_bytes = input_bytes;
        return IM_AF_OK;
    }
#ifdef CONFIG_THIRD_PARTY_AF_RESAMPLE
    if (converter->af == NULL || output_capacity == 0u) {
        return IM_AF_ERR_BAD_STATE;
    }
    converted = af_resample(converter->af, (void *)input,
                            (int)input_bytes, output,
                            (int)output_capacity);
    if (converted < 0) {
        return IM_AF_ERR_OVERFLOW;
    }
    *consumed_bytes = input_bytes;
    *output_bytes = (uint32_t)converted;
    return IM_AF_OK;
#else
    (void)output_capacity;
    return IM_AF_ERR_UNSUPPORTED;
#endif
}

static uint32_t im_af_sample_rate_convert_get_input_capacity(const void *context, uint32_t output_bytes)
{
    const im_af_sample_rate_convert_t *converter = (const im_af_sample_rate_convert_t *)context;
    uint64_t input_frames;
    uint32_t input_frame_bytes;

    if (converter == NULL) {
        return 0u;
    }
    input_frame_bytes = im_af_frame_bytes(&converter->input_format);
    if (input_frame_bytes == 0u ||
        im_af_frame_bytes(&converter->output_format) == 0u) {
        return 0u;
    }
    if (converter->passthrough) {
        return output_bytes;
    }
    output_bytes -= output_bytes % im_af_frame_bytes(&converter->output_format);
    input_frames = (uint64_t)(output_bytes /
                              im_af_frame_bytes(&converter->output_format)) *
                   converter->input_format.sample_rate_hz;
    input_frames = (input_frames + converter->output_format.sample_rate_hz - 1u) /
                   converter->output_format.sample_rate_hz;
    if (input_frames > UINT32_MAX / input_frame_bytes) {
        return 0u;
    }
    return (uint32_t)input_frames * input_frame_bytes;
}

static void im_af_sample_rate_convert_deinit(void *context)
{
    im_af_sample_rate_convert_t *converter = (im_af_sample_rate_convert_t *)context;

    if (converter == NULL) {
        return;
    }
#ifdef CONFIG_THIRD_PARTY_AF_RESAMPLE
    if (converter->af != NULL) {
        af_resample_uninit(converter->af);
    }
#endif
    free(converter);
}

static const im_af_format_convert_ops_t g_rate_conv_ops = {
    .init = im_af_sample_rate_convert_init,
    .process = im_af_sample_rate_convert_process,
    .get_input_capacity = im_af_sample_rate_convert_get_input_capacity,
    .deinit = im_af_sample_rate_convert_deinit,
};

int im_af_sample_rate_convert_get_ops(const im_af_format_convert_ops_t **ops_out)
{
    if (ops_out == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    *ops_out = &g_rate_conv_ops;
    return IM_AF_OK;
}
