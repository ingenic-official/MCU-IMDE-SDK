#ifndef IM_VF_FRAME_SPEC_H
#define IM_VF_FRAME_SPEC_H

#include "im_vf_frame.h"

typedef struct {
    uint16_t width;
    uint16_t height;
    uint32_t stride0;
    uint32_t data_size;
    im_vf_pixel_format_t format;
    im_vf_frame_type_t frame_type;
} im_vf_frame_spec_t;

#endif /* IM_VF_FRAME_SPEC_H */
