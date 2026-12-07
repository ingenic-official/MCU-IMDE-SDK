#include <stdlib.h>
#include "im_af_encoder.h"
#include "im_log.h"

struct im_af_encoder {
    const im_af_encoder_ops_t *ops;
    void *context;
};

int im_af_encoder_init(im_af_encoder_codec_t codec, const void *config,
                       im_af_encoder_t **encoder_out)
{
    const im_af_encoder_ops_t *ops = NULL;
    im_af_encoder_t *encoder;
    int ret;

    if (config == NULL || encoder_out == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    *encoder_out = NULL;
    if (codec == IM_AF_ENCODER_CODEC_OPUS) {
        (void)im_af_opus_encoder_get_ops(&ops);
    }
    if (ops == NULL || ops->init == NULL || ops->process == NULL ||
        ops->deinit == NULL) {
        IM_LOGE("im_af encoder: codec=%d not supported", (int)codec);
        return IM_AF_ERR_UNSUPPORTED;
    }
    encoder = (im_af_encoder_t *)calloc(1u, sizeof(*encoder));
    if (encoder == NULL) {
        IM_LOGE("im_af encoder: out of memory");
        return IM_AF_ERR_NO_RESOURCE;
    }
    ret = ops->init(config, &encoder->context);
    if (ret != IM_AF_OK) {
        IM_LOGE("im_af encoder: init failed, codec=%d ret=%d", (int)codec,
                ret);
        free(encoder);
        return ret;
    }
    encoder->ops = ops;
    *encoder_out = encoder;
    return IM_AF_OK;
}

int im_af_encoder_process(im_af_encoder_t *encoder, const void *pcm,
                          uint32_t pcm_bytes, void *packet,
                          uint32_t packet_capacity, uint32_t *consumed_bytes,
                          uint32_t *packet_bytes)
{
    if (encoder == NULL || encoder->ops == NULL ||
        encoder->ops->process == NULL) {
        return IM_AF_ERR_BAD_STATE;
    }
    if (consumed_bytes == NULL || packet_bytes == NULL || packet == NULL ||
        packet_capacity == 0u || (pcm == NULL && pcm_bytes != 0u)) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    return encoder->ops->process(encoder->context, pcm, pcm_bytes, packet,
                                 packet_capacity, consumed_bytes, packet_bytes);
}

void im_af_encoder_deinit(im_af_encoder_t *encoder)
{
    if (encoder == NULL) {
        return;
    }
    if (encoder->ops != NULL && encoder->ops->deinit != NULL) {
        encoder->ops->deinit(encoder->context);
    }
    free(encoder);
}
