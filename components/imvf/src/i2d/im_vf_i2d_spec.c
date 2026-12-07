#include "im_vf_i2d_internal.h"

int im_vf_i2d_calc_output_spec(const im_vf_image_t *src,
                               const im_vf_i2d_process_params_t *params,
                               im_vf_frame_spec_t *out_spec)
{
    bool swap;
    im_vf_pixel_format_t output_format;

    if (src == NULL || params == NULL || out_spec == NULL ||
        src->width == 0 || src->height == 0) {
        return IM_VF_ERR_INVALID_ARG;
    }

    output_format = params->dst_format == IM_VF_FMT_INVALID ?
                    src->format : params->dst_format;
    if (output_format != src->format) {
        return IM_VF_ERR_NOT_SUPPORTED;
    }
    if (params->rotation != IM_VF_ROT_0 &&
        params->rotation != IM_VF_ROT_90 &&
        params->rotation != IM_VF_ROT_180 &&
        params->rotation != IM_VF_ROT_270) {
        return IM_VF_ERR_INVALID_ARG;
    }

    memset(out_spec, 0, sizeof(*out_spec));
    out_spec->format = output_format;
    swap = params->rotation == IM_VF_ROT_90 || params->rotation == IM_VF_ROT_270;
    out_spec->width = swap ? src->height : src->width;
    out_spec->height = swap ? src->width : src->height;
    out_spec->stride0 = im_vf_img_default_stride(out_spec->format,
                                                   out_spec->width);
    out_spec->data_size = im_vf_img_calc_size(out_spec->format,
                                                out_spec->width,
                                                out_spec->height,
                                                out_spec->stride0);
    out_spec->frame_type = IM_VF_FRAME_I2D;

    return out_spec->data_size != 0 ? IM_VF_OK : IM_VF_ERR_INVALID_ARG;
}
