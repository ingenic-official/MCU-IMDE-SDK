#include "im_vf_display_internal.h"

int im_vf_display_ipu_init(void)
{
    return IM_VF_OK;
}

int im_vf_display_ipu_quiesce(void)
{
    return IM_VF_OK;
}

int im_vf_display_ipu_deinit(void)
{
    return IM_VF_OK;
}
uint32_t im_vf_display_ipu_required_stride(const im_vf_display_cfg_t *cfg,
    im_vf_pixel_format_t fmt, uint16_t width)
{
    (void)cfg;
    return im_vf_img_default_stride(fmt, width);
}
int im_vf_display_ipu_prepare_layers(const im_vf_frame_t *metadata,
    const im_vf_display_cfg_t *cfg, const im_vf_image_t *images[], im_vf_display_ipu_plan_t *plan)
{
    (void)metadata;
    (void)cfg;
    (void)images;
    (void)plan;
    return IM_VF_ERR_NOT_SUPPORTED;
}
int im_vf_display_ipu_compose_to(const im_vf_display_ipu_plan_t *plan,
    im_vf_image_t *target, im_vf_display_present_result_t *result)
{
    (void)plan;
    (void)target;
    (void)result;
    return IM_VF_ERR_NOT_SUPPORTED;
}

void im_vf_display_ipu_memory(im_vf_memory_info_t *info)
{
    (void)info;
}
