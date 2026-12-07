#include "im_vf_internal.h"

uint32_t im_vf_display_required_stride(const im_vf_display_cfg_t *cfg,
                                       im_vf_pixel_format_t fmt,
                                       uint16_t width)
{
    (void)cfg;
    return im_vf_img_default_stride(fmt, width);
}

int im_vf_display_show_with_result(im_vf_graph_t *graph,
                                   const im_vf_image_t *video,
                                   const im_vf_display_cfg_t *cfg,
                                   im_vf_display_present_result_t *result)
{
    (void)graph;
    (void)video;
    (void)cfg;
    if (result != NULL) {
        result->source_state = IM_VF_DISPLAY_LAYER_UNKNOWN;
        result->fb_submitted = false;
        result->display_frame = NULL;
    }
    return IM_VF_ERR_NOT_SUPPORTED;
}

int im_vf_display_show(im_vf_graph_t *graph, const im_vf_image_t *video,
                       const im_vf_display_cfg_t *cfg)
{
    return im_vf_display_show_with_result(graph, video, cfg, NULL);
}

void im_vf_display_init(void)
{
}

int im_vf_display_deinit(void)
{
    return IM_VF_OK;
}

int im_vf_display_quiesce(void)
{
    return IM_VF_OK;
}

int im_vf_display_validate_config(const im_vf_display_cfg_t *cfg)
{
    (void)cfg;
    return IM_VF_ERR_NOT_SUPPORTED;
}

int im_vf_display_prepare(im_vf_graph_t *graph)
{
    uint8_t i;

    for (i = 0U; i < graph->cfg.display_count; i++) {
        if (graph->cfg.displays[i].enable) {
            return IM_VF_ERR_NOT_SUPPORTED;
        }
    }
    return IM_VF_OK;
}

bool im_vf_display_frame_due(uint8_t display_id, uint8_t target_fps,
                             uint64_t timestamp_us)
{
    (void)display_id;
    (void)target_fps;
    (void)timestamp_us;
    return true;
}

void im_vf_display_reset_frame_due(uint8_t display_id)
{
    (void)display_id;
}

int im_vf_display_fb_try_acquire(const im_vf_image_t *layout,
    const im_vf_frame_t *metadata, im_vf_frame_t **output)
{
    (void)layout;
    (void)metadata;
    if (output)
        *output = NULL;
    return IM_VF_ERR_NOT_SUPPORTED;
}

bool im_vf_display_fb_overlaps(const im_vf_image_t *image)
{
    (void)image;
    return false;
}

int im_vf_display_fb_target_state(void)
{
    return IM_VF_ERR_NOT_SUPPORTED;
}

int im_vf_display_fb_prime(void)
{
    return IM_VF_OK;
}
