#include <string.h>
#include "im_af_volume.h"

static int64_t im_af_volume_load_sample(const uint8_t *data, uint32_t sample_bytes,
                                       uint16_t valid_bits)
{
    uint32_t value = 0u;
    uint32_t sign_bit = 1u << (valid_bits - 1u);
    uint32_t i;

    for (i = 0u; i < sample_bytes; ++i) {
        value |= (uint32_t)data[i] << (i * 8u);
    }
    return (int64_t)(value & (sign_bit - 1u)) - (int64_t)(value & sign_bit);
}

static void im_af_volume_store_sample(uint8_t *data, uint32_t sample_bytes, int64_t value)
{
    uint32_t encoded = (uint32_t)value;
    uint32_t i;

    for (i = 0u; i < sample_bytes; ++i) {
        data[i] = (uint8_t)(encoded >> (i * 8u));
    }
}

int im_af_volume_apply(const im_af_pcm_format_t *format, void *data,
                       uint32_t bytes, uint32_t volume, bool muted)
{
    uint8_t *samples = (uint8_t *)data;
    uint32_t sample_bytes;
    uint32_t offset;
    int64_t maximum;
    int64_t minimum;

    if (format == NULL || data == NULL || bytes == 0u ||
        volume > IM_AF_VOLUME_MAX_PERCENT || !im_af_pcm_format_valid(format)) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    if (bytes % im_af_frame_bytes(format) != 0u) {
        return IM_AF_ERR_FORMAT;
    }
    if (muted || volume == 0u) {
        memset(data, 0, bytes);
        return IM_AF_OK;
    }
    if (volume == 100u) {
        return IM_AF_OK;
    }

    sample_bytes = im_af_sample_bytes(format->sample_format);
    minimum = -(1LL << (format->bits_per_sample - 1u));
    maximum = -minimum - 1LL;
    for (offset = 0u; offset < bytes; offset += sample_bytes) {
        int64_t value = im_af_volume_load_sample(samples + offset, sample_bytes,
                                                 format->bits_per_sample);
        value = (value * (int64_t)volume) / 100LL;
        if (value > maximum) {
            value = maximum;
        } else if (value < minimum) {
            value = minimum;
        }
        im_af_volume_store_sample(samples + offset, sample_bytes, value);
    }
    return IM_AF_OK;
}
