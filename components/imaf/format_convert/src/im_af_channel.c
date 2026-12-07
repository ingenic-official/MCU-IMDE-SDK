#include <string.h>
#include "im_af_format_convert.h"

int im_af_channel_convert_s16(const int16_t *input,
                                     uint16_t input_channels,
                                     int16_t *output,
                                     uint16_t output_channels,
                                     uint32_t frames)
{
    uint32_t frame;

    if (input == NULL || output == NULL || input_channels == 0u ||
        output_channels == 0u || input_channels > 8u ||
        output_channels > 8u) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    if (input_channels == output_channels) {
        memcpy(output, input, (size_t)frames * input_channels *
               sizeof(int16_t));
        return IM_AF_OK;
    }
    if (input_channels == 1u) {
        for (frame = 0u; frame < frames; ++frame) {
            uint16_t channel;
            for (channel = 0u; channel < output_channels; ++channel) {
                output[frame * output_channels + channel] = input[frame];
            }
        }
        return IM_AF_OK;
    }
    if (output_channels == 1u) {
        for (frame = 0u; frame < frames; ++frame) {
            int64_t sum = 0;
            uint16_t channel;

            for (channel = 0u; channel < input_channels; ++channel) {
                sum += input[frame * input_channels + channel];
            }
            output[frame] = (int16_t)(sum / input_channels);
        }
        return IM_AF_OK;
    }
    return IM_AF_ERR_UNSUPPORTED;
}
