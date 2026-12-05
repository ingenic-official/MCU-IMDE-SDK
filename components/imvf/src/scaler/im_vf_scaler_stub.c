#include "im_vf_internal.h"

uint32_t im_vf_scaler_required_stride(im_vf_pixel_format_t format,
                                      uint16_t width)
{
    switch (format) {
    case IM_VF_FMT_GREY:
    case IM_VF_FMT_NV12:
        return IM_VF_ALIGN_UP(width, 8U);
    case IM_VF_FMT_YUYV:
        return IM_VF_ALIGN_UP(width, 8U) * 2U;
    default:
        return 0U;
    }
}

int im_vf_scaler_init(void)
{
    return IM_VF_ERR_NOT_SUPPORTED;
}

int im_vf_scaler_process(const im_vf_image_t *src, im_vf_image_t *dst)
{
    (void)src;
    (void)dst;
    return IM_VF_ERR_NOT_SUPPORTED;
}

int im_vf_scaler_deinit(void)
{
    return IM_VF_OK;
}
