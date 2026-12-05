#include <stdlib.h>
#include "im_af_encoder.h"
#include "im_log.h"
#include "opus.h"

typedef struct {
    OpusEncoder *opus;
    im_af_opus_encoder_config_t config;
} im_af_opus_encoder_t;

static bool im_af_opus_rate_supported(uint32_t sample_rate_hz)
{
    return sample_rate_hz == 8000u || sample_rate_hz == 12000u ||
           sample_rate_hz == 16000u || sample_rate_hz == 24000u ||
           sample_rate_hz == 48000u;
}

static int im_af_opus_encoder_init(const void *config, void **context_out)
{
    const im_af_opus_encoder_config_t *encoder_config = config;
    im_af_opus_encoder_t *encoder;
    int error;

    if (encoder_config == NULL || context_out == NULL ||
        !im_af_pcm_format_valid(&encoder_config->input_format) ||
        encoder_config->input_format.sample_format != IM_AF_SAMPLE_S16LE ||
        encoder_config->input_format.bits_per_sample != 16u ||
        !im_af_opus_rate_supported(encoder_config->input_format.sample_rate_hz) ||
        encoder_config->input_format.channels > 2u ||
        encoder_config->frame_samples == 0u ||
        encoder_config->complexity > 10u) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    *context_out = NULL;
    encoder = (im_af_opus_encoder_t *)calloc(1u, sizeof(*encoder));
    if (encoder == NULL) {
        IM_LOGE("im_af opus encoder: out of memory");
        return IM_AF_ERR_NO_RESOURCE;
    }
    encoder->config = *encoder_config;
    encoder->opus = opus_encoder_create(
        (opus_int32)encoder->config.input_format.sample_rate_hz,
        (int)encoder->config.input_format.channels,
        encoder->config.application != 0 ? encoder->config.application :
                                            OPUS_APPLICATION_AUDIO,
        &error);
    if (encoder->opus == NULL || error != OPUS_OK) {
        IM_LOGE("im_af opus encoder: create failed, rate=%lu channels=%u "
                "error=%d",
                (unsigned long)encoder->config.input_format.sample_rate_hz,
                encoder->config.input_format.channels, error);
        free(encoder);
        return IM_AF_ERR_NO_RESOURCE;
    }
    if (encoder->config.complexity > 0u &&
        opus_encoder_ctl(encoder->opus,
                         OPUS_SET_COMPLEXITY(encoder->config.complexity)) !=
            OPUS_OK) {
        opus_encoder_destroy(encoder->opus);
        free(encoder);
        return IM_AF_ERR_INVALID_PARAM;
    }
    if (encoder->config.bitrate > 0 &&
        opus_encoder_ctl(encoder->opus, OPUS_SET_BITRATE(encoder->config.bitrate)) !=
            OPUS_OK) {
        opus_encoder_destroy(encoder->opus);
        free(encoder);
        return IM_AF_ERR_INVALID_PARAM;
    }
    *context_out = encoder;
    return IM_AF_OK;
}

static int im_af_opus_encoder_process(void *context, const void *pcm,
                                      uint32_t pcm_bytes, void *packet,
                                      uint32_t packet_capacity,
                                      uint32_t *consumed_bytes,
                                      uint32_t *packet_bytes)
{
    im_af_opus_encoder_t *encoder = context;
    uint32_t frame_bytes;
    int encoded_bytes;

    if (encoder == NULL || encoder->opus == NULL || pcm == NULL ||
        packet == NULL || consumed_bytes == NULL || packet_bytes == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    *consumed_bytes = 0u;
    *packet_bytes = 0u;
    frame_bytes = im_af_frame_bytes(&encoder->config.input_format);
    if (frame_bytes == 0u || encoder->config.frame_samples > UINT32_MAX / frame_bytes ||
        pcm_bytes != encoder->config.frame_samples * frame_bytes ||
        packet_capacity == 0u) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    encoded_bytes = opus_encode(encoder->opus, (const opus_int16 *)pcm,
                                (int)encoder->config.frame_samples,
                                (unsigned char *)packet,
                                (opus_int32)packet_capacity);
    if (encoded_bytes < 0) {
        IM_LOGE("im_af opus encoder: encode failed, samples=%lu ret=%d",
                (unsigned long)encoder->config.frame_samples, encoded_bytes);
        return IM_AF_ERR_FORMAT;
    }
    *consumed_bytes = pcm_bytes;
    *packet_bytes = (uint32_t)encoded_bytes;
    return IM_AF_OK;
}

static void im_af_opus_encoder_deinit(void *context)
{
    im_af_opus_encoder_t *encoder = context;

    if (encoder == NULL) {
        return;
    }
    if (encoder->opus != NULL) {
        opus_encoder_destroy(encoder->opus);
    }
    free(encoder);
}

static const im_af_encoder_ops_t g_im_af_opus_encoder_ops = {
    .name = "libopus",
    .codec = IM_AF_ENCODER_CODEC_OPUS,
    .init = im_af_opus_encoder_init,
    .process = im_af_opus_encoder_process,
    .deinit = im_af_opus_encoder_deinit,
};

int im_af_opus_encoder_get_ops(const im_af_encoder_ops_t **ops_out)
{
    if (ops_out == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    *ops_out = &g_im_af_opus_encoder_ops;
    return IM_AF_OK;
}
