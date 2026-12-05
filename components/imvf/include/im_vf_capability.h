#ifndef IM_VF_CAPABILITY_H
#define IM_VF_CAPABILITY_H

#include "im_vf_types.h"
#include "im_vf.h"
#include "im_vf_h264e.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Static capability snapshot for the linked im_vf build. */
typedef struct {
    bool camera;
    bool i2d;
    bool scaler;
    bool display;
    bool ipu;
    bool osd;
    bool jpege;
    bool h264_sw;
    bool debug;
    uint8_t max_cameras;
    uint8_t max_streams;
    uint8_t max_displays;
    uint8_t max_subscribers;
    uint8_t max_layers;
    uint8_t max_frame_types;
    uint16_t pool_align;
    uint16_t ipu_dma_align;
    uint8_t default_i2d_pool_depth;
    uint8_t default_scaler_pool_depth;
    uint8_t default_display_pool_depth;
    uint8_t camera_desc_depth;
    uint8_t osd_max_update_boxes;
    uint32_t jpege_scratch_initial_size;
} im_vf_capability_t;

const im_vf_capability_t *im_vf_get_capability(void);

#ifdef __cplusplus
}
#endif

#endif /* IM_VF_CAPABILITY_H */
