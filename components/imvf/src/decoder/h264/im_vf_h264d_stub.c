#include "im_vf_h264d.h"

int im_vf_h264d_create(const im_vf_h264d_config_t *config,
                      im_vf_h264d_t **decoder_out)
{
    (void)config;
    (void)decoder_out;
    return IM_VF_ERR_NOT_SUPPORTED;
}

int im_vf_h264d_decode(im_vf_h264d_t *decoder, im_vf_h264_frame_t *frame,
                      im_vf_image_t *image_out)
{
    (void)decoder;
    (void)frame;
    (void)image_out;
    return IM_VF_ERR_NOT_SUPPORTED;
}

int im_vf_h264d_reset(im_vf_h264d_t *decoder)
{
    (void)decoder;
    return IM_VF_ERR_NOT_SUPPORTED;
}

void im_vf_h264d_destroy(im_vf_h264d_t *decoder)
{
    (void)decoder;
}
