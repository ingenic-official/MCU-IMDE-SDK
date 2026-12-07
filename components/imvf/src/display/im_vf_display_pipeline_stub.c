#include "im_vf_internal.h"

int im_vf_graph_handle_display(im_vf_graph_t *graph, im_vf_frame_t *raw,
                               im_vf_frame_t *i2d, im_vf_frame_t *scaled)
{
    (void)graph;
    (void)raw;
    (void)i2d;
    (void)scaled;
    return IM_VF_OK;
}

int im_vf_display_refresh(im_vf_graph_t *g, uint8_t id)
{
    (void)g;
    (void)id;
    return IM_VF_ERR_NOT_SUPPORTED;
}

int im_vf_display_request_refresh(im_vf_graph_t *g, uint8_t id)
{
    (void)g;
    (void)id;
    return IM_VF_ERR_NOT_SUPPORTED;
}
int im_vf_display_suspend(im_vf_graph_t *g, uint8_t id, uint32_t ms)
{
    (void)g;
    (void)id;
    (void)ms;
    return IM_VF_ERR_NOT_SUPPORTED;
}
int im_vf_display_resume(im_vf_graph_t *g, uint8_t id)
{
    (void)g;
    (void)id;
    return IM_VF_ERR_NOT_SUPPORTED;
}
bool im_vf_display_output_is_managed(const im_vf_graph_t *g)
{
    (void)g;
    return false;
}

int im_vf_display_worker_start(im_vf_graph_t *g)
{
    (void)g;
    return IM_VF_OK;
}

int im_vf_display_worker_stop(im_vf_graph_t *g)
{
    (void)g;
    return IM_VF_OK;
}
int im_vf_graph_get_memory_info(im_vf_graph_t *g, im_vf_memory_info_t *info)
{
    if (!g || !info)
        return IM_VF_ERR_INVALID_ARG;
    memset(info, 0, sizeof(*info));
    info->graph_bytes = sizeof(*g);
    return IM_VF_OK;
}

void im_vf_display_wake(void) {
}

void im_vf_display_cancel_pending(im_vf_graph_t *g, uint8_t i)
{
    (void)g;
    (void)i;
}

void im_vf_display_cancel_all(im_vf_graph_t *g)
{
    (void)g;
}

int im_vf_display_service_claim(im_vf_graph_t *g)
{
    (void)g;
    return IM_VF_OK;
}

void im_vf_display_service_release(im_vf_graph_t *g)
{
    (void)g;
}

bool im_vf_display_service_matches(const im_vf_graph_t *g)
{
    (void)g;
    return false;
}
