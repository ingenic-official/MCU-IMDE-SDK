#include "im_vf_internal.h"

int im_vf_i2d_init(void)
{
    return IM_VF_ERR_NOT_SUPPORTED;
}

int im_vf_i2d_deinit(void)
{
    return IM_VF_OK;
}

int im_vf_i2d_process(const im_vf_image_t *src, im_vf_image_t *dst,
                      const im_vf_i2d_process_params_t *params)
{
    (void)src;
    (void)dst;
    (void)params;
    return IM_VF_ERR_NOT_SUPPORTED;
}
