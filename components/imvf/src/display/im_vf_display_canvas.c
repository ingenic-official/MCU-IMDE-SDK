#include "im_vf_display_internal.h"

/* Compose lock held. Capability fallback only: BUSY never grows the pools. */
int im_vf_display_output_acquire(im_vf_graph_t *graph, uint8_t display_index,
    const im_vf_display_cfg_t *cfg, const im_vf_image_t *layout,
    const im_vf_frame_t *metadata, const im_vf_image_t *inputs[], uint8_t count,
    im_vf_frame_t **output)
{
    im_vf_pool_t *pool = NULL;
    uint32_t stride;
    uint32_t bytes;
    uint8_t i;
    uint8_t depth;
    bool alias = false;
    int ret;
    if (!cfg || !layout || !metadata || !output)
        return IM_VF_ERR_INVALID_ARG;
    *output = NULL;
    ret = im_vf_display_fb_target_state();
    if (ret != IM_VF_OK)
        return ret;
    for (i = 0; i < count; ++i)
        if (inputs[i] && im_vf_display_fb_overlaps(inputs[i]))
            alias = true;
    ret = alias ? IM_VF_ERR_NOT_SUPPORTED :
        im_vf_display_fb_try_acquire(layout, metadata, output);
    if (ret != IM_VF_ERR_NOT_SUPPORTED)
        return ret;
    if (!graph || display_index >= graph->cfg.display_count)
        return ret;
    stride = layout->stride[0] ? layout->stride[0] :
        IM_VF_ALIGN_UP(im_vf_img_default_stride(layout->format, layout->width), 8U);
    if (layout->stride[1] && layout->stride[1] != stride)
        return IM_VF_ERR_NOT_SUPPORTED;
    bytes = im_vf_img_calc_size(layout->format, layout->width, layout->height, stride);
    if (!bytes)
        return IM_VF_ERR_INVALID_ARG;
    for (i = 0; i < 2; ++i) {
        im_vf_pool_t *candidate = &graph->display_pools[display_index][i];
        if (candidate->initialized && candidate->width == layout->width &&
            candidate->height == layout->height && candidate->format == layout->format &&
            candidate->stride0 == stride) {
            pool = candidate;
            break;
        }
    }
    if (!pool) {
        for (i = 0; i < 2; ++i)
            if (!im_vf_pool_is_busy(&graph->display_pools[display_index][i])) {
                pool = &graph->display_pools[display_index][i];
                break;
            }
        if (!pool)
            return IM_VF_ERR_BUSY;
        im_vf_pool_deinit(pool);
        depth = cfg->pool_depth ? cfg->pool_depth : IM_VF_CFG_DISPLAY_POOL_DEPTH;
        if (depth < 2U)
            depth = 2U;
        ret = im_vf_pool_init(pool, "display_output", depth, bytes,
            layout->width, layout->height, stride, layout->format, IM_VF_FRAME_DISPLAY);
        if (ret != IM_VF_OK)
            return ret;
    }
    return im_vf_pool_acquire(pool, metadata->stream_id, metadata->camera_id,
        metadata->image.frame_id, metadata->image.timestamp, output);
}


im_vf_frame_t *im_vf_display_pick_video(const im_vf_display_cfg_t *display,
                                        im_vf_frame_t *raw,
                                        im_vf_frame_t *i2d,
                                        im_vf_frame_t *scaled)
{
    uint8_t i;

    if (display == NULL || !display->enable || raw == NULL) {
        return NULL;
    }

    for (i = 0; i < display->layer_count && i < IM_VF_CFG_MAX_LAYERS; i++) {
        im_vf_frame_type_t frame_type;
        uint8_t stream_id;
        if (!display->layers[i].enable ||
            im_vf_display_resolve_stream(display, &display->layers[i],
                                        &stream_id, &frame_type) != IM_VF_OK ||
            stream_id != raw->stream_id) {
            continue;
        }
        switch (frame_type) {
        case IM_VF_FRAME_SCALED:
            return scaled;
        case IM_VF_FRAME_I2D:
            return i2d;
        case IM_VF_FRAME_CAM_RAW:
        default:
            return raw;
        }
    }

    return NULL;
}

static bool im_vf_display_requires_full_canvas(
    const im_vf_display_cfg_t *display)
{
    if (display == NULL) {
        return false;
    }
    return display->layer_count > 1U ||
           display->backend == IM_VF_DISPLAY_BACKEND_IPU_FB ||
           display->mode == IM_VF_DISPLAY_MODE_IPU_DPU ||
           display->mode == IM_VF_DISPLAY_MODE_IPU_FB_SINGLE ||
           display->mode == IM_VF_DISPLAY_MODE_IPU_FB_CONTINUOUS;
}

int im_vf_display_set_grey_display(im_vf_graph_t *graph, uint8_t display_id,
                                   bool enable)
{
    uint8_t i;

    if (graph == NULL) {
        return IM_VF_ERR_INVALID_ARG;
    }

    os_mutex_lock(&graph->lock);
    for (i = 0; i < graph->cfg.display_count; i++) {
        if (graph->cfg.displays[i].display_id != display_id) {
            continue;
        }
        graph->cfg.displays[i].grey_display = enable;
        os_mutex_unlock(&graph->lock);
        im_vf_display_cancel_pending(graph, i);
        (void)im_vf_display_request_refresh(graph, display_id);
        return IM_VF_OK;
    }
    os_mutex_unlock(&graph->lock);

    return IM_VF_ERR_INVALID_ARG;
}

bool im_vf_display_canvas_required_for_config(const im_vf_display_cfg_t *cfg,
                                              const im_vf_image_t *src)
{
    if (cfg == NULL || src == NULL) {
        return false;
    }

    if (im_vf_display_requires_full_canvas(cfg)) {
        return true;
    }

    return cfg->lcd_size.w != 0 && cfg->lcd_size.h != 0 &&
           (src->width != cfg->lcd_size.w || src->height != cfg->lcd_size.h);
}

static const im_vf_display_layer_cfg_t *im_vf_display_canvas_video_layer(
    const im_vf_display_cfg_t *cfg)
{
    uint8_t i;

    if (cfg == NULL) {
        return NULL;
    }

    for (i = 0; i < cfg->layer_count && i < IM_VF_CFG_MAX_LAYERS; i++) {
        if (cfg->layers[i].enable &&
            im_vf_display_layer_is_stream(&cfg->layers[i])) {
            return &cfg->layers[i];
        }
    }

    return NULL;
}

static void im_vf_display_canvas_default_video_rects(
    const im_vf_image_t *src, const im_vf_image_t *dst,
    const im_vf_display_layer_cfg_t *layer,
    im_vf_rect_t *src_rect, im_vf_rect_t *dst_rect)
{
    src_rect->x = 0;
    src_rect->y = 0;
    src_rect->w = src->width;
    src_rect->h = src->height;

    if (layer != NULL && layer->src_rect.w != 0 && layer->src_rect.h != 0) {
        *src_rect = layer->src_rect;
    }

    dst_rect->x = 0;
    dst_rect->y = 0;
    dst_rect->w = src_rect->w;
    dst_rect->h = src_rect->h;

    if (layer != NULL && layer->dst_rect.w != 0 && layer->dst_rect.h != 0) {
        *dst_rect = layer->dst_rect;
    } else {
        uint16_t out_w = (int32_t)src_rect->w > (int32_t)dst->width ?
                         (uint16_t)dst->width : (uint16_t)src_rect->w;
        uint16_t out_h = (int32_t)src_rect->h > (int32_t)dst->height ?
                         (uint16_t)dst->height : (uint16_t)src_rect->h;

        dst_rect->w = out_w;
        dst_rect->h = out_h;
        src_rect->x += (src_rect->w - (int32_t)out_w) / 2;
        src_rect->y += (src_rect->h - (int32_t)out_h) / 2;
        src_rect->w = dst_rect->w;
        src_rect->h = dst_rect->h;
    }
}

static int im_vf_display_canvas_blit_nv12_like(
    const im_vf_image_t *src, im_vf_image_t *dst,
    const im_vf_rect_t *src_rect, const im_vf_rect_t *dst_rect,
    bool grey)
{
    uint16_t y;
    uint16_t uv_h;

    if (src == NULL || dst == NULL || src_rect == NULL || dst_rect == NULL ||
        src->vaddr[0] == NULL || dst->vaddr[0] == NULL ||
        src->vaddr[1] == NULL || dst->vaddr[1] == NULL) {
        return IM_VF_ERR_INVALID_ARG;
    }

    if (src_rect->w != dst_rect->w || src_rect->h != dst_rect->h) {
        return IM_VF_ERR_NOT_SUPPORTED;
    }
    if (src_rect->x < 0 || src_rect->y < 0 || src_rect->w <= 0 || src_rect->h <= 0 ||
        dst_rect->x < 0 || dst_rect->y < 0 || dst_rect->w <= 0 || dst_rect->h <= 0 ||
        src->stride[0] < src->width || src->stride[1] < src->width ||
        dst->stride[0] < dst->width || dst->stride[1] < dst->width ||
        (int32_t)src_rect->x + src_rect->w > (int32_t)src->width ||
        (int32_t)src_rect->y + src_rect->h > (int32_t)src->height ||
        (int32_t)dst_rect->x + dst_rect->w > (int32_t)dst->width ||
        (int32_t)dst_rect->y + dst_rect->h > (int32_t)dst->height) {
        return IM_VF_ERR_INVALID_ARG;
    }
    if ((src_rect->x | src_rect->y | src_rect->w | src_rect->h |
         dst_rect->x | dst_rect->y | dst_rect->w | dst_rect->h) & 1U) {
        return IM_VF_ERR_INVALID_ARG;
    }

    memset(dst->vaddr[0], 0, dst->stride[0] * dst->height);
    memset(dst->vaddr[1], 0x80, dst->stride[1] * dst->height / 2U);

    for (y = 0; y < src_rect->h; y++) {
        uint8_t *dst_line = (uint8_t *)dst->vaddr[0] +
                            (dst_rect->y + y) * dst->stride[0] + dst_rect->x;
        const uint8_t *src_line = (const uint8_t *)src->vaddr[0] +
                                  (src_rect->y + y) * src->stride[0] +
                                  src_rect->x;
        memcpy(dst_line, src_line, src_rect->w);
    }

    if (grey) {
        return IM_VF_OK;
    }

    uv_h = src_rect->h / 2U;
    for (y = 0; y < uv_h; y++) {
        uint8_t *dst_line = (uint8_t *)dst->vaddr[1] +
                            ((dst_rect->y / 2U) + y) * dst->stride[1] +
                            (dst_rect->x / 2U) * 2U;
        const uint8_t *src_line = (const uint8_t *)src->vaddr[1] +
                                  ((src_rect->y / 2U) + y) * src->stride[1] +
                                  (src_rect->x / 2U) * 2U;
        memcpy(dst_line, src_line, src_rect->w);
    }

    return IM_VF_OK;
}

static uint8_t im_vf_display_canvas_packed_bpp(im_vf_pixel_format_t fmt)
{
    switch (fmt) {
    case IM_VF_FMT_RGB565:
        return 2;
    case IM_VF_FMT_ARGB8888:
        return 4;
    default:
        return 0;
    }
}

static int im_vf_display_canvas_blit_packed_same_format(
    const im_vf_image_t *src, im_vf_image_t *dst,
    const im_vf_rect_t *src_rect, const im_vf_rect_t *dst_rect)
{
    uint16_t y;
    uint8_t bpp;
    bool full_cover;

    if (src == NULL || dst == NULL || src_rect == NULL || dst_rect == NULL ||
        src->vaddr[0] == NULL || dst->vaddr[0] == NULL) {
        return IM_VF_ERR_INVALID_ARG;
    }
    if (src->format != dst->format) {
        return IM_VF_ERR_NOT_SUPPORTED;
    }
    bpp = im_vf_display_canvas_packed_bpp(src->format);
    if (bpp == 0) {
        return IM_VF_ERR_NOT_SUPPORTED;
    }
    if (src_rect->w != dst_rect->w || src_rect->h != dst_rect->h) {
        return IM_VF_ERR_NOT_SUPPORTED;
    }
    if ((int32_t)src_rect->x + src_rect->w > (int32_t)src->width ||
        (int32_t)src_rect->y + src_rect->h > (int32_t)src->height ||
        (int32_t)dst_rect->x + dst_rect->w > (int32_t)dst->width ||
        (int32_t)dst_rect->y + dst_rect->h > (int32_t)dst->height) {
        return IM_VF_ERR_INVALID_ARG;
    }

    full_cover = dst_rect->x == 0 && dst_rect->y == 0 &&
                 (uint32_t)dst_rect->w == dst->width && (uint32_t)dst_rect->h == dst->height;
    if (!full_cover) {
        memset(dst->vaddr[0], 0, dst->stride[0] * dst->height);
    }

    for (y = 0; y < src_rect->h; y++) {
        uint8_t *dst_line = (uint8_t *)dst->vaddr[0] +
                            (dst_rect->y + y) * dst->stride[0] +
                            (uint32_t)dst_rect->x * bpp;
        const uint8_t *src_line = (const uint8_t *)src->vaddr[0] +
                                  (src_rect->y + y) * src->stride[0] +
                                  (uint32_t)src_rect->x * bpp;
        memcpy(dst_line, src_line, (uint32_t)src_rect->w * bpp);
    }

    return IM_VF_OK;
}

static int im_vf_display_canvas_blit_grey_to_nv12(
    const im_vf_image_t *src, im_vf_image_t *dst,
    const im_vf_rect_t *src_rect, const im_vf_rect_t *dst_rect)
{
    uint16_t y;
    bool full_cover;

    if (src == NULL || dst == NULL || src_rect == NULL || dst_rect == NULL ||
        src->vaddr[0] == NULL || dst->vaddr[0] == NULL || dst->vaddr[1] == NULL) {
        return IM_VF_ERR_INVALID_ARG;
    }
    if (src->format != IM_VF_FMT_GREY ||
        (dst->format != IM_VF_FMT_NV12 && dst->format != IM_VF_FMT_NV21)) {
        return IM_VF_ERR_NOT_SUPPORTED;
    }
    if (src_rect->w != dst_rect->w || src_rect->h != dst_rect->h) {
        return IM_VF_ERR_NOT_SUPPORTED;
    }
    if ((int32_t)src_rect->x + src_rect->w > (int32_t)src->width ||
        (int32_t)src_rect->y + src_rect->h > (int32_t)src->height ||
        (int32_t)dst_rect->x + dst_rect->w > (int32_t)dst->width ||
        (int32_t)dst_rect->y + dst_rect->h > (int32_t)dst->height) {
        return IM_VF_ERR_INVALID_ARG;
    }
    if ((src_rect->x | src_rect->y | src_rect->w | src_rect->h |
         dst_rect->x | dst_rect->y | dst_rect->w | dst_rect->h) & 1U) {
        return IM_VF_ERR_INVALID_ARG;
    }

    full_cover = dst_rect->x == 0 && dst_rect->y == 0 &&
                 (uint32_t)dst_rect->w == dst->width && (uint32_t)dst_rect->h == dst->height;
    if (!full_cover) {
        memset(dst->vaddr[0], 0, dst->stride[0] * dst->height);
    }
    memset(dst->vaddr[1], 0x80, dst->stride[1] * dst->height / 2U);

    for (y = 0; y < src_rect->h; y++) {
        uint8_t *dst_line = (uint8_t *)dst->vaddr[0] +
                            (dst_rect->y + y) * dst->stride[0] + dst_rect->x;
        const uint8_t *src_line = (const uint8_t *)src->vaddr[0] +
                                  (src_rect->y + y) * src->stride[0] +
                                  src_rect->x;
        memcpy(dst_line, src_line, src_rect->w);
    }

    return IM_VF_OK;
}

static int im_vf_display_canvas_copy_y_only(const im_vf_image_t *src,
                                            im_vf_image_t *dst)
{
    uint16_t y;

    if (src == NULL || dst == NULL || src->vaddr[0] == NULL ||
        dst->vaddr[0] == NULL) {
        return IM_VF_ERR_INVALID_ARG;
    }
    if (src->width > dst->stride[0] || src->height > dst->height) {
        return IM_VF_ERR_NOT_SUPPORTED;
    }
    if (dst->vaddr[1] != NULL) {
        memset((uint8_t *)dst->vaddr[1], 0x80,
               (size_t)dst->stride[1] * dst->height / 2U);
    }

    for (y = 0; y < src->height; y++) {
        memcpy((uint8_t *)dst->vaddr[0] + (size_t)y * dst->stride[0],
               (const uint8_t *)src->vaddr[0] + (size_t)y * src->stride[0],
               src->width);
    }

    return IM_VF_OK;
}

int im_vf_display_canvas_prepare(const im_vf_display_cfg_t *cfg,
                                 const im_vf_image_t *video,
                                 im_vf_image_t *display_frame)
{
    const im_vf_display_layer_cfg_t *layer;
    im_vf_rect_t src_rect;
    im_vf_rect_t dst_rect;

    if (!im_vf_display_canvas_required_for_config(cfg, video)) {
        if (video->format == IM_VF_FMT_GREY &&
            (display_frame->format == IM_VF_FMT_NV12 ||
             display_frame->format == IM_VF_FMT_NV21)) {
            src_rect.x = 0;
            src_rect.y = 0;
            src_rect.w = video->width;
            src_rect.h = video->height;
            dst_rect.x = 0;
            dst_rect.y = 0;
            dst_rect.w = display_frame->width;
            dst_rect.h = display_frame->height;
            return im_vf_display_canvas_blit_grey_to_nv12(
                video, display_frame, &src_rect, &dst_rect);
        }
        if (video->format != display_frame->format) {
            return IM_VF_ERR_NOT_SUPPORTED;
        }
        if (cfg->grey_display &&
            (video->format == IM_VF_FMT_NV12 || video->format == IM_VF_FMT_NV21)) {
            return im_vf_display_canvas_copy_y_only(video, display_frame);
        }
        return im_vf_img_copy_payload(video, display_frame->vaddr[0],
                                        display_frame->data_size);
    }

    layer = im_vf_display_canvas_video_layer(cfg);
    im_vf_display_canvas_default_video_rects(video, display_frame, layer,
                                             &src_rect, &dst_rect);

    if (video->format == IM_VF_FMT_GREY &&
        (display_frame->format == IM_VF_FMT_NV12 ||
         display_frame->format == IM_VF_FMT_NV21)) {
        return im_vf_display_canvas_blit_grey_to_nv12(
            video, display_frame, &src_rect, &dst_rect);
    }
    if (im_vf_display_canvas_packed_bpp(video->format) != 0 &&
        video->format == display_frame->format) {
        return im_vf_display_canvas_blit_packed_same_format(
            video, display_frame, &src_rect, &dst_rect);
    }
    if (video->format != display_frame->format ||
        (video->format != IM_VF_FMT_NV12 && video->format != IM_VF_FMT_NV21)) {
        return IM_VF_ERR_NOT_SUPPORTED;
    }

    return im_vf_display_canvas_blit_nv12_like(video, display_frame,
                                               &src_rect, &dst_rect,
                                               cfg->grey_display);
}
