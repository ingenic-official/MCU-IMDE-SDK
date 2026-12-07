#ifndef IM_VF_I2D_INTERNAL_H
#define IM_VF_I2D_INTERNAL_H

#include "im_vf_internal.h"
#include "core/im_vf_frame_spec.h"

int im_vf_i2d_check_process_params(const im_vf_image_t *src,
                                   const im_vf_image_t *dst,
                                   const im_vf_i2d_process_params_t *params);
int im_vf_i2d_calc_output_spec(const im_vf_image_t *src,
                               const im_vf_i2d_process_params_t *params,
                               im_vf_frame_spec_t *out_spec);

#endif /* IM_VF_I2D_INTERNAL_H */
