#include "im_vf_lvgl.h"

int im_vf_lvgl_adapter_init(im_vf_lvgl_adapter_t *a, im_vf_graph_t *g, uint8_t id)
{
    (void)a;
    (void)g;
    (void)id;
    return IM_VF_ERR_NOT_SUPPORTED;
}

int im_vf_lvgl_adapter_set_route(im_vf_lvgl_adapter_t *a, im_vf_lvgl_route_t r, uint32_t ms)
{
    (void)a;
    (void)r;
    (void)ms;
    return IM_VF_ERR_NOT_SUPPORTED;
}

int im_vf_lvgl_adapter_get_status(const im_vf_lvgl_adapter_t *a, im_vf_lvgl_status_t *s)
{
    (void)a;
    (void)s;
    return IM_VF_ERR_NOT_SUPPORTED;
}

int im_vf_lvgl_adapter_deinit(im_vf_lvgl_adapter_t *a)
{
    return !a ? IM_VF_ERR_INVALID_ARG
              : a->private_data ? IM_VF_ERR_NOT_SUPPORTED
                                : IM_VF_OK;
}

size_t im_vf_lvgl_draw_buffer_bytes(void)
{
    return 0;
}
