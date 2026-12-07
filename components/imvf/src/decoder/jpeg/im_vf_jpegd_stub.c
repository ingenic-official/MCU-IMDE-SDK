#include "im_vf_jpegd.h"

int im_vf_jpegd_init(void)
{
    return IM_VF_ERR_NOT_SUPPORTED;
}

int im_vf_jpegd_get_info(const void *jpeg, size_t size,
                        im_vf_pixel_format_t format, im_vf_jpegd_info_t *info)
{
    (void)jpeg;
    (void)size;
    (void)format;
    (void)info;
    return IM_VF_ERR_NOT_SUPPORTED;
}

int im_vf_jpegd_decode(const void *jpeg, size_t size,
                      im_vf_image_t *image, size_t capacity)
{
    (void)jpeg;
    (void)size;
    (void)image;
    (void)capacity;
    return IM_VF_ERR_NOT_SUPPORTED;
}

int im_vf_jpegd_deinit(void)
{
    return IM_VF_ERR_NOT_SUPPORTED;
}
