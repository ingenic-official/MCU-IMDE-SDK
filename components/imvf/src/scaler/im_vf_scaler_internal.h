#ifndef IM_VF_SCALER_INTERNAL_H
#define IM_VF_SCALER_INTERNAL_H

#include "im_vf_internal.h"
#include "core/im_vf_frame_spec.h"

int im_vf_scaler_calc_output_spec(const im_vf_image_t *src,
                                  const im_vf_scaler_cfg_t *cfg,
                                  im_vf_frame_spec_t *out_spec);
int im_vf_scaler_check_process_params(const im_vf_image_t *src,
                                      const im_vf_image_t *dst);
uint32_t im_vf_scaler_required_stride(im_vf_pixel_format_t format,
                                      uint16_t width);

#endif /* IM_VF_SCALER_INTERNAL_H */
