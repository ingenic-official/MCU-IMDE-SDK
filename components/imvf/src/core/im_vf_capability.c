#include "im_config.h"
#include "im_vf_config.h"
#include "im_vf_capability.h"

#ifdef CONFIG_IMVF_ENABLE_CAMERA
#define IM_VF_CAP_CAMERA true
#else
#define IM_VF_CAP_CAMERA false
#endif

#ifdef CONFIG_IMVF_ENABLE_I2D
#define IM_VF_CAP_I2D true
#else
#define IM_VF_CAP_I2D false
#endif

#ifdef CONFIG_IMVF_ENABLE_SCALER
#define IM_VF_CAP_SCALER true
#else
#define IM_VF_CAP_SCALER false
#endif

#ifdef CONFIG_IMVF_ENABLE_DISPLAY
#define IM_VF_CAP_DISPLAY true
#else
#define IM_VF_CAP_DISPLAY false
#endif

#ifdef CONFIG_IMVF_ENABLE_IPU
#define IM_VF_CAP_IPU true
#else
#define IM_VF_CAP_IPU false
#endif

#ifdef CONFIG_IMVF_ENABLE_OSD
#define IM_VF_CAP_OSD true
#else
#define IM_VF_CAP_OSD false
#endif

#ifdef CONFIG_IMVF_ENABLE_JPEGE
#define IM_VF_CAP_JPEGE true
#else
#define IM_VF_CAP_JPEGE false
#endif

#ifdef CONFIG_IMVF_ENABLE_H264_SW
#define IM_VF_CAP_H264_SW true
#else
#define IM_VF_CAP_H264_SW false
#endif

#ifdef CONFIG_IMVF_ENABLE_DEBUG
#define IM_VF_CAP_DEBUG true
#else
#define IM_VF_CAP_DEBUG false
#endif

static const im_vf_capability_t g_im_vf_capability = {
    .camera = IM_VF_CAP_CAMERA,
    .i2d = IM_VF_CAP_I2D,
    .scaler = IM_VF_CAP_SCALER,
    .display = IM_VF_CAP_DISPLAY,
    .ipu = IM_VF_CAP_IPU,
    .osd = IM_VF_CAP_OSD,
    .jpege = IM_VF_CAP_JPEGE,
    .h264_sw = IM_VF_CAP_H264_SW,
    .debug = IM_VF_CAP_DEBUG,
    .max_cameras = IM_VF_CFG_MAX_CAMERAS,
    .max_streams = IM_VF_CFG_MAX_STREAMS,
    .max_displays = IM_VF_CFG_MAX_DISPLAYS,
    .max_subscribers = IM_VF_CFG_MAX_SUBSCRIBERS,
    .max_layers = IM_VF_CFG_MAX_LAYERS,
    .max_frame_types = IM_VF_CFG_MAX_FRAME_TYPES,
    .pool_align = IM_VF_CFG_POOL_ALIGN,
    .ipu_dma_align = IM_VF_IPU_DMA_ALIGN,
    .default_i2d_pool_depth = IM_VF_CFG_I2D_POOL_DEPTH,
    .default_scaler_pool_depth = IM_VF_CFG_SCALER_POOL_DEPTH,
    .default_display_pool_depth = IM_VF_CFG_DISPLAY_POOL_DEPTH,
    .camera_desc_depth = IM_VF_CFG_CAMERA_DESC_DEPTH,
    .osd_max_update_boxes = IM_VF_CFG_OSD_MAX_UPDATE_BOXES,
    .jpege_scratch_initial_size = IM_VF_CFG_JPEGE_SCRATCH_INITIAL_SIZE,
};

const im_vf_capability_t *im_vf_get_capability(void)
{
    return &g_im_vf_capability;
}
