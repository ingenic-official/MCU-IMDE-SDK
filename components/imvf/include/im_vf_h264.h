#ifndef IM_VF_H264_H
#define IM_VF_H264_H

#include "im_vf_types.h"

typedef struct {
    const void *data;           /* Borrowed Annex B data; ownership stays with the producer. */
    uint32_t size;              /* Data size in bytes. */
    uint32_t nal_count;
    int64_t pts;
    int64_t dts;
    bool keyframe;
} im_vf_h264_frame_t;

#endif /* IM_VF_H264_H */
