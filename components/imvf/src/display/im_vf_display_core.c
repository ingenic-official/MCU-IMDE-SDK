#include "im_vf_display_internal.h"

static bool g_logged_first_show;
static uint64_t g_display_last_frame_us[IM_VF_CFG_MAX_DISPLAYS];
static bool g_display_has_last_frame[IM_VF_CFG_MAX_DISPLAYS];
static struct mutex g_display_rate_lock;
static bool g_display_rate_lock_inited;

void im_vf_display_init(void)
{
    if (!g_display_rate_lock_inited) {
        os_mutex_init(&g_display_rate_lock);
        g_display_rate_lock_inited = true;
    }
    os_mutex_lock(&g_display_rate_lock);
    memset(g_display_last_frame_us, 0, sizeof(g_display_last_frame_us));
    memset(g_display_has_last_frame, 0, sizeof(g_display_has_last_frame));
    os_mutex_unlock(&g_display_rate_lock);
    im_vf_display_fb_init();
    im_vf_display_ipu_init();
    im_vf_display_pipeline_init();
}

/* Check is side-effect free: BUSY or failed preparation must not consume a slot. */
bool im_vf_display_frame_due(uint8_t id, uint8_t fps, uint64_t now)
{
    return im_vf_display_frame_delay(id, fps, now) == 0U;
}

uint32_t im_vf_display_frame_delay(uint8_t id, uint8_t fps, uint64_t now)
{
    uint64_t remaining = 0;
    if (!fps || id >= IM_VF_CFG_MAX_DISPLAYS)
        return 0;
    os_mutex_lock(&g_display_rate_lock);
    if (g_display_has_last_frame[id] && now < g_display_last_frame_us[id])
        remaining = g_display_last_frame_us[id] - now;
    os_mutex_unlock(&g_display_rate_lock);
    return remaining ? (uint32_t)((remaining + 999U) / 1000U) : 0U;
}

void im_vf_display_frame_accepted(uint8_t id, uint8_t fps, uint64_t now)
{
    uint64_t period;
    uint64_t next;
    if (!fps || id >= IM_VF_CFG_MAX_DISPLAYS)
        return;
    period = 1000000ULL / fps;
    os_mutex_lock(&g_display_rate_lock);
    next = g_display_has_last_frame[id] ? g_display_last_frame_us[id] : now;
    if (next <= now)
        next += ((now - next) / period + 1U) * period;
    g_display_last_frame_us[id] = next;
    g_display_has_last_frame[id] = true;
    os_mutex_unlock(&g_display_rate_lock);
}

void im_vf_display_reset_frame_due(uint8_t display_id)
{
    if (display_id < IM_VF_CFG_MAX_DISPLAYS) {
        if (g_display_rate_lock_inited) {
            os_mutex_lock(&g_display_rate_lock);
        }
        g_display_last_frame_us[display_id] = 0;
        g_display_has_last_frame[display_id] = false;
        if (g_display_rate_lock_inited) {
            os_mutex_unlock(&g_display_rate_lock);
        }
    }
}

bool im_vf_display_observation_needed(im_vf_graph_t *graph,
                                      const im_vf_frame_t *source)
{
    uint8_t i;
    bool needed = false;

    if (graph == NULL || source == NULL) {
        return false;
    }
    if (im_vf_debug_should_capture(source->camera_id, IM_VF_FRAME_DISPLAY)) {
        return true;
    }
    os_mutex_lock(&graph->lock);
    for (i = 0U; i < IM_VF_CFG_MAX_SUBSCRIBERS; i++) {
        if (graph->subscribers[i].active &&
            graph->subscribers[i].cfg.stream_id == source->stream_id &&
            graph->subscribers[i].cfg.frame_type == IM_VF_FRAME_DISPLAY) {
            needed = true;
            break;
        }
    }
    os_mutex_unlock(&graph->lock);
    return needed;
}

int im_vf_display_prepare(im_vf_graph_t *graph)
{
    uint8_t i;
    int ret;

    for (i = 0U; i < graph->cfg.display_count; i++) {
        im_vf_display_cfg_t *cfg = &graph->cfg.displays[i];
        im_vf_size_t native_size;

        if (!cfg->enable) {
            continue;
        }
        ret = im_vf_display_validate_config(cfg);
        if (ret != IM_VF_OK) {
            return ret;
        }
#ifdef CONFIG_MIDDLEWARE_FB_DPU_NONBLOCK
        IM_LOGE("[IM_VF_DISP] this memory-output path requires blocking FB pan\n");
        return IM_VF_ERR_NOT_SUPPORTED;
#endif
        if (graph->display_runtime[i].suspended)
            continue;
        ret = im_vf_display_fb_prepare(&native_size);
        if (ret != IM_VF_OK) {
            return ret;
        }
        if ((cfg->lcd_size.w != 0U && cfg->lcd_size.w != native_size.w) ||
            (cfg->lcd_size.h != 0U && cfg->lcd_size.h != native_size.h)) {
            return IM_VF_ERR_INVALID_ARG;
        }
        cfg->lcd_size = native_size;
    }
    return IM_VF_OK;
}

int im_vf_display_crop_rect(const im_vf_image_t *frame,
                            const im_vf_display_cfg_t *cfg,
                            im_vf_rect_t *out)
{
    if (frame == NULL || out == NULL) {
        return IM_VF_ERR_INVALID_ARG;
    }

    if (cfg != NULL) {
        uint8_t i;

        for (i = 0; i < cfg->layer_count && i < IM_VF_CFG_MAX_LAYERS; i++) {
            if (cfg->layers[i].enable &&
                im_vf_display_layer_is_external(&cfg->layers[i])) {
                out->x = 0;
                out->y = 0;
                out->w = frame->width;
                out->h = frame->height;
                return IM_VF_OK;
            }
        }

        for (i = 0; i < cfg->layer_count && i < IM_VF_CFG_MAX_LAYERS; i++) {
            const im_vf_display_layer_cfg_t *layer = &cfg->layers[i];

            if (!layer->enable || !im_vf_display_layer_is_stream(layer)) {
                continue;
            }
            if (layer->src_rect.w != 0 && layer->src_rect.h != 0) {
                *out = layer->src_rect;
                return IM_VF_OK;
            }
        }
    }

    out->x = 0;
    out->y = 0;
    out->w = frame->width;
    out->h = frame->height;

    if (cfg != NULL && cfg->lcd_size.w != 0 && cfg->lcd_size.h != 0 &&
        frame->width > cfg->lcd_size.w && frame->height > cfg->lcd_size.h) {
        uint32_t lcd_ar = (uint32_t)cfg->lcd_size.w * 1000U / cfg->lcd_size.h;
        uint32_t src_ar = (uint32_t)frame->width * 1000U / frame->height;

        if (src_ar > lcd_ar) {
            out->w = (int16_t)((uint32_t)frame->height * cfg->lcd_size.w /
                                cfg->lcd_size.h);
            out->h = frame->height;
        } else {
            out->w = frame->width;
            out->h = (int16_t)((uint32_t)frame->width * cfg->lcd_size.h /
                                cfg->lcd_size.w);
        }
        out->x = (frame->width - out->w) / 2U;
        out->y = (frame->height - out->h) / 2U;
    }

    return IM_VF_OK;
}

uint8_t im_vf_display_rgb_bpp(im_vf_pixel_format_t fmt)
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

static const im_vf_display_layer_cfg_t *
im_vf_display_get_video_layer(const im_vf_display_cfg_t *cfg)
{
    uint8_t i;

    if (cfg == NULL) {
        return NULL;
    }

    for (i = 0; i < cfg->layer_count && i < IM_VF_CFG_MAX_LAYERS; i++) {
        const im_vf_display_layer_cfg_t *layer = &cfg->layers[i];

        if (layer->enable && im_vf_display_layer_is_stream(layer)) {
            return layer;
        }
    }

    return NULL;
}

int im_vf_display_get_direct_rects(const im_vf_image_t *frame,
                                   const im_vf_display_cfg_t *cfg,
                                   im_vf_display_rects_t *rects)
{
    const im_vf_display_layer_cfg_t *layer;
    int ret;

    if (frame == NULL || cfg == NULL || rects == NULL) {
        return IM_VF_ERR_INVALID_ARG;
    }

    ret = im_vf_display_crop_rect(frame, cfg, &rects->src_rect);
    if (ret != IM_VF_OK) {
        return ret;
    }
    if (rects->src_rect.x < 0 || rects->src_rect.y < 0 ||
        rects->src_rect.w <= 0 || rects->src_rect.h <= 0 ||
        (uint32_t)rects->src_rect.x + rects->src_rect.w > frame->width ||
        (uint32_t)rects->src_rect.y + rects->src_rect.h > frame->height) {
        return IM_VF_ERR_INVALID_ARG;
    }

    rects->dst_rect.x = 0;
    rects->dst_rect.y = 0;
    rects->dst_rect.w = rects->src_rect.w;
    rects->dst_rect.h = rects->src_rect.h;

    layer = im_vf_display_get_video_layer(cfg);
    if (layer != NULL && layer->dst_rect.w != 0 && layer->dst_rect.h != 0) {
        rects->dst_rect = layer->dst_rect;
    }

    /* Direct FB does not scale. Scale frames with the graph scaler first. */
    if (rects->src_rect.w != rects->dst_rect.w ||
        rects->src_rect.h != rects->dst_rect.h) {
        return IM_VF_ERR_NOT_SUPPORTED;
    }

    if (rects->dst_rect.x < 0 || rects->dst_rect.y < 0) {
        return IM_VF_ERR_INVALID_ARG;
    }
    if (cfg->lcd_size.w != 0 && cfg->lcd_size.h != 0 &&
        ((uint32_t)rects->dst_rect.x + rects->dst_rect.w > cfg->lcd_size.w ||
         (uint32_t)rects->dst_rect.y + rects->dst_rect.h > cfg->lcd_size.h)) {
        return IM_VF_ERR_INVALID_ARG;
    }

    if ((frame->format == IM_VF_FMT_NV12 || frame->format == IM_VF_FMT_NV21) &&
        ((rects->src_rect.x | rects->src_rect.y |
          rects->src_rect.w | rects->src_rect.h |
          rects->dst_rect.x | rects->dst_rect.y |
          rects->dst_rect.w | rects->dst_rect.h) & 1U)) {
        return IM_VF_ERR_INVALID_ARG;
    }
    if (frame->format == IM_VF_FMT_YUYV &&
        ((rects->src_rect.x | rects->src_rect.w |
          rects->dst_rect.x | rects->dst_rect.w) & 1U)) {
        return IM_VF_ERR_INVALID_ARG;
    }

    return IM_VF_OK;
}

uint32_t im_vf_display_required_stride(const im_vf_display_cfg_t *cfg,
                                       im_vf_pixel_format_t fmt,
                                       uint16_t width)
{
    uint32_t stride = im_vf_img_default_stride(fmt, width);

    if (im_vf_display_uses_ipu_backend(cfg)) {
        stride = im_vf_display_ipu_required_stride(cfg, fmt, width);
    }

    return stride;
}

static int display_show_impl(im_vf_graph_t *graph,
                                   const im_vf_image_t *video,
                                   const im_vf_display_cfg_t *cfg,
                                   im_vf_display_present_result_t *result)
{
    bool log_first_show = false;
    im_vf_display_mode_t mode;
    im_vf_display_present_result_t local_result;
    im_vf_display_present_result_t *present = result ? result : &local_result;
    int ret;

    (void)graph;
    memset(present, 0, sizeof(*present));
    present->source_state = IM_VF_DISPLAY_LAYER_CANCELED;
    if (video == NULL || cfg == NULL || !cfg->enable) {
        return IM_VF_ERR_INVALID_ARG;
    }

    ret = im_vf_display_validate_config(cfg);
    if (ret != IM_VF_OK) {
        return ret;
    }
    ret = im_vf_display_resolve_mode(cfg, &mode);
    if (ret != IM_VF_OK) {
        return ret;
    }
    if (!g_logged_first_show) {
        g_logged_first_show = true;
        log_first_show = true;
        IM_LOGI("[IM_VF_DISP] first show enter frame=%u fmt=%s backend=%d layers=%u use_ipu=%d\n",
                (unsigned int)video->frame_id,
                im_vf_format_name(video->format),
                cfg->backend,
                (unsigned int)cfg->layer_count,
                mode == IM_VF_DISPLAY_MODE_IPU_FB_SINGLE);
    }

    if (mode == IM_VF_DISPLAY_MODE_IPU_FB_SINGLE) {
        /* Image-only callers cannot quarantine an unknown source lifetime.
         * Graph submissions use the owned-frame render entry instead. */
        ret = IM_VF_ERR_NOT_SUPPORTED;
    } else {
        ret = im_vf_display_fb_show_internal(video, cfg, cfg->enable_osd, present);
    }

    if (log_first_show) {
        IM_LOGI("[IM_VF_DISP] first show leave ret=%d\n", ret);
    }
    if (result == NULL && present->display_frame != NULL) {
        im_vf_frame_release(present->display_frame);
    }
    return ret;
}

int im_vf_display_show_with_result(im_vf_graph_t *graph,
    const im_vf_image_t *video, const im_vf_display_cfg_t *cfg,
    im_vf_display_present_result_t *result)
{
    im_vf_graph_t *managed = graph && graph->initialized ? graph : NULL;
    int index = 0;
    int ret;
    if (result) {
        memset(result, 0, sizeof(*result));
        result->source_state = IM_VF_DISPLAY_LAYER_CANCELED;
    }
    if (!cfg)
        return IM_VF_ERR_INVALID_ARG;
    if (managed) {
        ret = im_vf_graph_enter(managed);
        if (ret != IM_VF_OK)
            return ret;
        index = im_vf_display_find_index(managed, cfg->display_id);
        if (index < 0) {
            im_vf_graph_leave(managed);
            return index;
        }
    }
    if (managed && managed->running && im_vf_display_service_matches(managed)) {
        im_vf_display_mode_t mode;
        ret = im_vf_display_resolve_mode(cfg, &mode);
        if (ret == IM_VF_OK && mode != IM_VF_DISPLAY_MODE_FB)
            ret = IM_VF_ERR_NOT_SUPPORTED;
        if (ret == IM_VF_OK)
            ret = im_vf_display_submit_image(managed, (uint8_t)index, video, cfg, result);
        im_vf_graph_leave(managed);
        return ret;
    }
    ret = im_vf_display_job_begin(managed, (uint8_t)index);
    if (ret == IM_VF_OK) {
        ret = display_show_impl(graph, video, cfg, result);
        im_vf_display_job_end(managed, (uint8_t)index);
    }
    if (managed)
        im_vf_graph_leave(managed);
    return ret;
}

int im_vf_display_show(im_vf_graph_t *graph, const im_vf_image_t *video,
                       const im_vf_display_cfg_t *cfg)
{
    return im_vf_display_show_with_result(graph, video, cfg, NULL);
}

int im_vf_display_quiesce(void)
{
    if (im_vf_display_output_is_managed(NULL))
        return IM_VF_ERR_BUSY;
    int ret = im_vf_display_ipu_quiesce();

    if (ret != IM_VF_OK) {
        return ret;
    }
    im_vf_display_release_held_inputs();
    ret = im_vf_display_pipeline_clear();
    if (ret != IM_VF_OK)
        return ret;
    return im_vf_display_fb_deinit();
}

int im_vf_display_deinit(void)
{
    int ret = im_vf_display_quiesce();

    if (ret != IM_VF_OK) {
        return ret;
    }
    ret = im_vf_display_ipu_deinit();
    if (ret != IM_VF_OK) {
        return ret;
    }
    if (g_display_rate_lock_inited) {
        os_mutex_lock(&g_display_rate_lock);
    }
    memset(g_display_last_frame_us, 0, sizeof(g_display_last_frame_us));
    memset(g_display_has_last_frame, 0, sizeof(g_display_has_last_frame));
    if (g_display_rate_lock_inited) {
        os_mutex_unlock(&g_display_rate_lock);
    }
    g_logged_first_show = false;
    return IM_VF_OK;
}
