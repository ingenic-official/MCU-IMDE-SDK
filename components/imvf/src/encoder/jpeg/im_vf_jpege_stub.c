#include "im_vf_jpege.h"

int im_vf_jpege_init(void)
{
    return IM_VF_ERR_NOT_SUPPORTED;
}

int im_vf_jpege_encode_frame(const im_vf_image_t *src,
                            const im_vf_jpege_encode_cfg_t *cfg,
                            im_vf_jpege_output_t *output)
{
    (void)src;
    (void)cfg;
    if (output != NULL) {
        output->size = 0U;
    }
    return IM_VF_ERR_NOT_SUPPORTED;
}

int im_vf_jpege_deinit(void)
{
    return IM_VF_OK;
}
