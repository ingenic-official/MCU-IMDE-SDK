#include "im_vf_internal.h"

int im_vf_camera_set_fps(void *camera_handle, uint32_t fps)
{
    (void)camera_handle;
    (void)fps;
    return IM_VF_ERR_NOT_SUPPORTED;
}

int im_vf_camera_get_fps(void *camera_handle, uint32_t *fps_out)
{
    (void)camera_handle;
    (void)fps_out;
    return IM_VF_ERR_NOT_SUPPORTED;
}

int im_vf_camera_set_gain(void *camera_handle, uint32_t gain)
{
    (void)camera_handle;
    (void)gain;
    return IM_VF_ERR_NOT_SUPPORTED;
}

int im_vf_camera_get_gain(void *camera_handle, uint32_t *gain_out)
{
    (void)camera_handle;
    (void)gain_out;
    return IM_VF_ERR_NOT_SUPPORTED;
}

int im_vf_camera_set_exposure(void *camera_handle, uint32_t exposure)
{
    (void)camera_handle;
    (void)exposure;
    return IM_VF_ERR_NOT_SUPPORTED;
}

int im_vf_camera_get_exposure(void *camera_handle, uint32_t *exposure_out)
{
    (void)camera_handle;
    (void)exposure_out;
    return IM_VF_ERR_NOT_SUPPORTED;
}

int im_vf_camera_open(im_vf_graph_t *graph, const im_vf_camera_cfg_t *cfg)
{
    (void)graph;
    (void)cfg;
    return IM_VF_ERR_NOT_SUPPORTED;
}

int im_vf_camera_start_all(im_vf_graph_t *graph)
{
    uint8_t i;

    for (i = 0; i < graph->cfg.stream_count; i++) {
        if (graph->cfg.streams[i].camera.enable) {
            return IM_VF_ERR_NOT_SUPPORTED;
        }
    }
    return IM_VF_OK;
}

int im_vf_camera_stop_all(im_vf_graph_t *graph)
{
    (void)graph;
    return IM_VF_OK;
}

int im_vf_camera_close_all(im_vf_graph_t *graph)
{
    (void)graph;
    return IM_VF_OK;
}

int im_vf_camera_query_info(im_vf_graph_t *graph, uint8_t camera_id,
                            im_vf_camera_info_t *info_out)
{
    (void)graph;
    (void)camera_id;
    (void)info_out;
    return IM_VF_ERR_NOT_SUPPORTED;
}

void *im_vf_camera_get_handle(im_vf_graph_t *graph, uint8_t camera_id)
{
    (void)graph;
    (void)camera_id;
    return NULL;
}

const void *im_vf_camera_get_info(im_vf_graph_t *graph, uint8_t camera_id)
{
    (void)graph;
    (void)camera_id;
    return NULL;
}

int im_vf_camera_backend_stop_all(im_vf_graph_t *g)
{
    (void)g;
    return IM_VF_OK;
}
