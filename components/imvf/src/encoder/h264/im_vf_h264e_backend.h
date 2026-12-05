#ifndef IM_VF_H264E_BACKEND_H
#define IM_VF_H264E_BACKEND_H

#include "im_vf_h264e.h"

/* Private x264 handle. Input is validated; the caller serializes each session. */
int im_vf_h264e_backend_open(const im_vf_h264e_cfg_t *cfg, void **encoder,
                            im_vf_image_t *image, bool low_memory);
int im_vf_h264e_backend_encode(void *encoder, const im_vf_image_t *image,
                               int64_t pts, im_vf_h264_frame_t *h264_frame);
void im_vf_h264e_backend_close(void *encoder);

#endif /* IM_VF_H264E_BACKEND_H */
