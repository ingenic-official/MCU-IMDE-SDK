#include "im_vf_scaler_internal.h"

int im_vf_scaler_calc_output_spec(const im_vf_image_t *src,
                                  const im_vf_scaler_cfg_t *cfg,
                                  im_vf_frame_spec_t *out_spec)
{
    if (src == NULL || cfg == NULL || out_spec == NULL ||
        cfg->dst_size.w == 0 || cfg->dst_size.h == 0) {
        return IM_VF_ERR_INVALID_ARG;
    }
    if (src->width < 8U || src->width > 1920U ||
        src->height < 8U || src->height > 1440U ||
        cfg->dst_size.w < 8U || cfg->dst_size.w > 1920U ||
        cfg->dst_size.h < 8U || cfg->dst_size.h > 1440U) {
        return IM_VF_ERR_INVALID_ARG;
    }
    if ((src->format == IM_VF_FMT_NV12 && cfg->dst_size.h < 32U) ||
        (src->format != IM_VF_FMT_NV12 && cfg->dst_size.h < 16U)) {
        return IM_VF_ERR_INVALID_ARG;
    }

    memset(out_spec, 0, sizeof(*out_spec));
    out_spec->width = cfg->dst_size.w;
    out_spec->height = cfg->dst_size.h;
    out_spec->format = src->format;
    out_spec->stride0 = im_vf_scaler_required_stride(out_spec->format,
                                                     out_spec->width);
    out_spec->data_size = im_vf_img_calc_size(out_spec->format,
                                                out_spec->width,
                                                out_spec->height,
                                                out_spec->stride0);
    out_spec->frame_type = IM_VF_FRAME_SCALED;

    return out_spec->data_size != 0 ? IM_VF_OK : IM_VF_ERR_NOT_SUPPORTED;
}
