#include <limits.h>
#include <string.h>
#include "im_af_format_convert.h"

static int32_t im_af_sample_sign_extend(uint32_t raw, uint32_t bits)
{
    uint32_t mask;

    if (bits >= 32u) {
        return (int32_t)raw;
    }
    mask = (1u << bits) - 1u;
    raw &= mask;
    if ((raw & (1u << (bits - 1u))) != 0u) {
        raw |= ~mask;
    }
    return (int32_t)raw;
}

static int32_t im_af_sample_read(const uint8_t *data, const im_af_pcm_format_t *pcm_format)
{
    uint32_t raw;

    switch (pcm_format->sample_format) {
    case IM_AF_SAMPLE_S8LE:
        return im_af_sample_sign_extend(data[0], pcm_format->bits_per_sample);
    case IM_AF_SAMPLE_S16LE:
        raw = (uint32_t)data[0] | ((uint32_t)data[1] << 8);
        return im_af_sample_sign_extend(raw, pcm_format->bits_per_sample);
    case IM_AF_SAMPLE_S24LE:
        raw = (uint32_t)data[0] |
              ((uint32_t)data[1] << 8) |
              ((uint32_t)data[2] << 16);
        return im_af_sample_sign_extend(raw, pcm_format->bits_per_sample);
    case IM_AF_SAMPLE_S32LE:
        raw = (uint32_t)data[0] | ((uint32_t)data[1] << 8) |
              ((uint32_t)data[2] << 16) | ((uint32_t)data[3] << 24);
        return im_af_sample_sign_extend(raw, pcm_format->bits_per_sample);
    default:
        return 0;
    }
}

static int32_t im_af_sample_clamp(int64_t value, uint32_t bits)
{
    int64_t minimum;
    int64_t maximum;

    if (bits == 32u) {
        minimum = INT32_MIN;
        maximum = INT32_MAX;
    } else {
        minimum = -(1LL << (bits - 1u));
        maximum = (1LL << (bits - 1u)) - 1LL;
    }
    if (value < minimum) {
        value = minimum;
    } else if (value > maximum) {
        value = maximum;
    }
    return (int32_t)value;
}

static void im_af_sample_write(uint8_t *data,
                                      const im_af_pcm_format_t *pcm_format,
                                      int32_t value)
{
    uint32_t raw;

    switch (pcm_format->sample_format) {
    case IM_AF_SAMPLE_S8LE:
        data[0] = (uint8_t)(int8_t)value;
        break;
    case IM_AF_SAMPLE_S16LE:
        data[0] = (uint8_t)value;
        data[1] = (uint8_t)((uint32_t)value >> 8);
        break;
    case IM_AF_SAMPLE_S24LE:
        raw = (uint32_t)value & 0x00ffffffu;
        data[0] = (uint8_t)raw;
        data[1] = (uint8_t)(raw >> 8);
        data[2] = (uint8_t)(raw >> 16);
        break;
    case IM_AF_SAMPLE_S32LE:
        if (pcm_format->bits_per_sample < 32u) {
            raw = (uint32_t)im_af_sample_sign_extend(
                (uint32_t)value, pcm_format->bits_per_sample);
        } else {
            raw = (uint32_t)value;
        }
        data[0] = (uint8_t)raw;
        data[1] = (uint8_t)(raw >> 8);
        data[2] = (uint8_t)(raw >> 16);
        data[3] = (uint8_t)(raw >> 24);
        break;
    default:
        break;
    }
}

int im_af_sample_format_convert(const im_af_pcm_format_t *input_format,
                                 const void *input,
                                 const im_af_pcm_format_t *output_format,
                                 void *output, uint32_t frames)
{
    uint32_t input_bits;
    uint32_t output_bits;
    uint32_t input_bytes;
    uint32_t output_bytes;
    uint64_t samples;
    uint64_t i;
    const uint8_t *source = (const uint8_t *)input;
    uint8_t *destination = (uint8_t *)output;

    if (input_format == NULL || output_format == NULL || input == NULL ||
        output == NULL || !im_af_pcm_format_valid(input_format) ||
        !im_af_pcm_format_valid(output_format) ||
        input_format->channels != output_format->channels) {
        return IM_AF_ERR_FORMAT;
    }
    input_bits = input_format->bits_per_sample;
    output_bits = output_format->bits_per_sample;
    input_bytes = im_af_sample_bytes(input_format->sample_format);
    output_bytes = im_af_sample_bytes(output_format->sample_format);
    samples = (uint64_t)frames * input_format->channels;
    if (samples > UINT32_MAX / input_bytes ||
        samples > UINT32_MAX / output_bytes) {
        return IM_AF_ERR_OVERFLOW;
    }
    if (input_bits == output_bits && input_bytes == output_bytes) {
        memcpy(destination, source, (size_t)samples * input_bytes);
        return IM_AF_OK;
    }

    for (i = 0u; i < samples; ++i) {
        int64_t value = im_af_sample_read(
            source + i * input_bytes, input_format);
        if (input_bits > output_bits) {
            value >>= input_bits - output_bits;
        } else if (input_bits < output_bits) {
            value *= 1LL << (output_bits - input_bits);
        }
        value = im_af_sample_clamp(value, output_bits);
        im_af_sample_write(destination + i * output_bytes,
                                 output_format,
                                 (int32_t)value);
    }
    return IM_AF_OK;
}
