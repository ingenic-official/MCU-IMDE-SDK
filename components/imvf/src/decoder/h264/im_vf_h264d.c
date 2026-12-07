#include "im_vf_h264d.h"
#include "im_vf_h264d_backend.h"

#include <stdlib.h>
#include <string.h>

struct im_vf_h264d {
    const im_vf_h264d_backend_ops_t *backend_ops;
    void *handle;
    uint32_t frame_id;
};

int im_vf_h264d_create(const im_vf_h264d_config_t *config,
                      im_vf_h264d_t **decoder_out)
{
    const im_vf_h264d_config_t defaults = IM_VF_H264D_CONFIG_DEFAULT;
    const im_vf_h264d_backend_ops_t *ops;
    im_vf_h264d_t *decoder;
    int ret;

    if (!decoder_out)
        return IM_VF_ERR_INVALID_ARG;
    *decoder_out = NULL;
    ops = im_vf_h264d_backend_get_ops();
    if (!ops || !ops->create || !ops->decode || !ops->reset || !ops->destroy)
        return IM_VF_ERR_BAD_STATE;
    decoder = calloc(1, sizeof(*decoder));
    if (!decoder)
        return IM_VF_ERR_NO_MEMORY;
    ret = ops->create(config ? config : &defaults, &decoder->handle);
    if (ret == IM_VF_OK && !decoder->handle)
        ret = IM_VF_ERR_BAD_STATE;
    if (ret != IM_VF_OK) {
        ops->destroy(decoder->handle);
        free(decoder);
        return ret;
    }
    decoder->backend_ops = ops;
    *decoder_out = decoder;
    return IM_VF_OK;
}

int im_vf_h264d_decode(im_vf_h264d_t *decoder, im_vf_h264_frame_t *frame,
                      im_vf_image_t *image_out)
{
    void *output;
    size_t capacity = 0;
    size_t consumed = 0;
    int ret;

    if (image_out) {
        output = image_out->vaddr[0];
        capacity = image_out->data_size;
        memset(image_out, 0, sizeof(*image_out));
        image_out->vaddr[0] = output;
        image_out->format = IM_VF_FMT_I420;
    }
    if (!decoder || !frame || !image_out || !image_out->vaddr[0] || !capacity ||
        (!frame->data && frame->size))
        return IM_VF_ERR_INVALID_ARG;
    ret = decoder->backend_ops->decode(decoder->handle, frame->data, frame->size,
                                       image_out, capacity, &consumed);
    if (ret != IM_VF_OK)
        return ret;
    if (consumed > frame->size ||
        (frame->size && !consumed && !image_out->data_size))
        return IM_VF_ERR_BAD_STATE;
    if (consumed) {
        frame->data = (const uint8_t *)frame->data + consumed;
        frame->size -= (uint32_t)consumed;
    }
    if (image_out->data_size != 0U)
        image_out->frame_id = ++decoder->frame_id;
    return ret;
}

int im_vf_h264d_reset(im_vf_h264d_t *decoder)
{
    int ret;

    if (!decoder)
        return IM_VF_ERR_INVALID_ARG;
    ret = decoder->backend_ops->reset(decoder->handle);
    if (ret == IM_VF_OK)
        decoder->frame_id = 0;
    return ret;
}

void im_vf_h264d_destroy(im_vf_h264d_t *decoder)
{
    if (decoder) {
        decoder->backend_ops->destroy(decoder->handle);
        free(decoder);
    }
}
