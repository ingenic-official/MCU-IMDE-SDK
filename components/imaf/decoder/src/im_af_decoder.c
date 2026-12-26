#include <stdlib.h>
#include "im_af_decoder.h"
#include "im_log.h"

struct im_af_decoder {
    const im_af_decoder_ops_t *ops;
    void *context;
};

static const im_af_decoder_ops_t *im_af_decoder_find_ops(
    im_af_decoder_type_t decoder_type)
{
    const im_af_decoder_ops_t *ops = NULL;

    if (decoder_type == IM_AF_DECODER_TYPE_MP3) {
        (void)im_af_mp3_decoder_get_ops(&ops);
    } else if (decoder_type == IM_AF_DECODER_TYPE_OPUS) {
        (void)im_af_opus_decoder_get_ops(&ops);
    } else if (decoder_type == IM_AF_DECODER_TYPE_APE) {
        (void)im_af_ape_decoder_get_ops(&ops);
    }
    if (ops != NULL && decoder_type == ops->decoder_type) {
        return ops;
    }
    return NULL;
}

int im_af_decoder_init(im_af_decoder_type_t decoder_type,
                       const im_af_decoder_config_t *config,
                       im_af_decoder_t **decoder_out)
{
    const im_af_decoder_ops_t *ops;
    im_af_decoder_t *decoder;
    int ret;

    if (config == NULL || decoder_out == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    *decoder_out = NULL;
    ops = im_af_decoder_find_ops(decoder_type);
    if (ops == NULL || ops->init == NULL || ops->process == NULL ||
        ops->get_output_format == NULL ||
        ops->deinit == NULL) {
        IM_LOGE("im_af decoder: type=%d not supported", (int)decoder_type);
        return IM_AF_ERR_UNSUPPORTED;
    }
    decoder = (im_af_decoder_t *)calloc(1u, sizeof(*decoder));
    if (decoder == NULL) {
        IM_LOGE("im_af decoder: out of memory");
        return IM_AF_ERR_NO_RESOURCE;
    }
    ret = ops->init(config, &decoder->context);
    if (ret != IM_AF_OK) {
        IM_LOGE("im_af decoder: init failed, type=%d ret=%d",
                (int)decoder_type, ret);
        if (decoder->context != NULL) {
            ops->deinit(decoder->context);
        }
        free(decoder);
        return ret;
    }
    decoder->ops = ops;
    *decoder_out = decoder;
    return IM_AF_OK;
}

int im_af_decoder_process(im_af_decoder_t *decoder, const uint8_t *input,
                          uint32_t input_bytes, bool input_eos,
                          void *pcm_output, uint32_t output_capacity,
                          uint32_t *consumed_bytes, uint32_t *output_bytes)
{
    if (decoder == NULL || decoder->ops == NULL ||
        decoder->ops->process == NULL || consumed_bytes == NULL ||
        output_bytes == NULL || pcm_output == NULL || output_capacity == 0u ||
        (input == NULL && input_bytes != 0u)) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    return decoder->ops->process(decoder->context, input, input_bytes,
                                 input_eos, pcm_output, output_capacity,
                                 consumed_bytes, output_bytes);
}

int im_af_decoder_get_output_format(const im_af_decoder_t *decoder,
                                     im_af_pcm_format_t *format_out)
{
    if (decoder == NULL || decoder->ops == NULL ||
        decoder->ops->get_output_format == NULL || format_out == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    return decoder->ops->get_output_format(decoder->context, format_out);
}

void im_af_decoder_deinit(im_af_decoder_t *decoder)
{
    if (decoder == NULL) {
        return;
    }
    if (decoder->ops != NULL && decoder->ops->deinit != NULL) {
        decoder->ops->deinit(decoder->context);
    }
    free(decoder);
}
