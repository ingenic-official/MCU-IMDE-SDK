#include "im_vf_h264e.h"

int im_vf_h264e_open(const im_vf_h264e_cfg_t *cfg, im_vf_h264e_handle_t **encoder)
{
    (void)cfg;
    (void)encoder;
    return IM_VF_ERR_NOT_SUPPORTED;
}

int im_vf_h264e_open_low_memory(const im_vf_h264e_cfg_t *cfg,
                               im_vf_h264e_handle_t **encoder,
                               im_vf_image_t *image)
{
    (void)cfg;
    (void)encoder;
    (void)image;
    return IM_VF_ERR_NOT_SUPPORTED;
}

int im_vf_h264e_encode_frame(im_vf_h264e_handle_t *encoder,
                             const im_vf_image_t *image,
                             im_vf_h264_frame_t *h264_frame)
{
    (void)encoder;
    (void)image;
    (void)h264_frame;
    return IM_VF_ERR_NOT_SUPPORTED;
}

void im_vf_h264e_close(im_vf_h264e_handle_t *encoder)
{
    (void)encoder;
}
