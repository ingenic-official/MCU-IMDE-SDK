#include "im_vf_display_internal.h"

#include <im_ipu.h>

/* IPU input geometry bounds: the width field supports up to 2560 pixels and the
 * height field is 16-bit wide (IPU_IN_FM_GS 0x018). Kept local so the component
 * depends only on the middleware contract instead of driver headers. */
#define IM_VF_IPU_WIDTH_MAX  2560U
#define IM_VF_IPU_HEIGHT_MAX 65535U

typedef struct {
    im_ipu_t *handle;
    im_vf_image_t staging;
    bool faulted;
    bool logged_layout;
} im_vf_display_ipu_context_t;

static im_vf_display_ipu_context_t g_ipu;
static struct mutex g_ipu_lock;
static bool g_ipu_lock_inited;

static int im_vf_display_ipu_map_error(error_code_t status)
{
    switch (status) {
    case IM_OK:
        return IM_VF_OK;
    case IM_ERR_INVALID_PARAM:
        return IM_VF_ERR_INVALID_ARG;
    case IM_ERR_NO_MEMORY:
        return IM_VF_ERR_NO_MEMORY;
    case IM_ERR_BUSY:
        return IM_VF_ERR_BUSY;
    case IM_ERR_NOT_READY:
    case IM_ERR_INVALID_STATE:
        return IM_VF_ERR_BAD_STATE;
    case IM_ERR_UNSUPPORTED:
        return IM_VF_ERR_NOT_SUPPORTED;
    case IM_ERR_TIMEOUT:
        return IM_VF_ERR_TIMEOUT;
    default:
        return IM_VF_ERR_DRIVER;
    }
}

static bool im_vf_ipu_planar(im_vf_pixel_format_t fmt)
{
    return fmt == IM_VF_FMT_NV12 || fmt == IM_VF_FMT_NV21;
}

static int im_vf_ipu_format(im_vf_pixel_format_t fmt, im_ipu_format_t *out)
{
    switch (fmt) {
    case IM_VF_FMT_NV12:
        *out = IM_IPU_FORMAT_NV12;
        break;
    case IM_VF_FMT_NV21:
        *out = IM_IPU_FORMAT_NV21;
        break;
    case IM_VF_FMT_ARGB8888:
        *out = IM_IPU_FORMAT_ARGB8888;
        break;
    case IM_VF_FMT_YUYV:
        *out = IM_IPU_FORMAT_YUV422;
        break;
    default:
        return IM_VF_ERR_NOT_SUPPORTED;
    }
    return IM_VF_OK;
}

static void im_vf_display_blend_default(im_vf_pixel_format_t format,
                                        im_vf_display_blend_param_t *blend)
{
    blend->mode = format == IM_VF_FMT_ARGB8888 ?
        IM_VF_DISPLAY_ALPHA_PIXEL : IM_VF_DISPLAY_ALPHA_GLOBAL;
    blend->global_alpha = UINT8_MAX;
    blend->premultiplied = false;
}

static int im_vf_ipu_apply_blend(const im_vf_display_blend_param_t *blend,
                                 im_ipu_alpha_t *alpha, bool *premultiplied)
{
    switch (blend->mode) {
    case IM_VF_DISPLAY_ALPHA_PIXEL:
        alpha->select = IM_IPU_ALPHA_SELECT_PIXEL;
        break;
    case IM_VF_DISPLAY_ALPHA_GLOBAL:
        alpha->select = IM_IPU_ALPHA_SELECT_GLOBAL;
        break;
    case IM_VF_DISPLAY_ALPHA_PIXEL_X_GLOBAL:
        alpha->select = IM_IPU_ALPHA_SELECT_PIXEL_X_GLOBAL;
        break;
    default:
        IM_LOGE("[IM_VF_DISP] invalid internal alpha mode=%d", blend->mode);
        return IM_VF_ERR_INVALID_ARG;
    }
    alpha->override = true;
    alpha->global_alpha = blend->global_alpha;
    *premultiplied = blend->premultiplied;
    return IM_VF_OK;
}

/* Derive UV from the original height before cropping. Strides stay independent. */
static int im_vf_ipu_normalize(const im_vf_display_layer_cfg_t *layer,
                               const im_vf_image_t *image,
                               const im_vf_display_cfg_t *display_config,
                               im_vf_ipu_view_t *view)
{
    im_vf_rect_t crop;
    uint32_t bpp;

    if (image == NULL || image->vaddr[0] == NULL || image->width == 0U ||
        image->height == 0U || image->width > IM_VF_IPU_WIDTH_MAX ||
        image->height > IM_VF_IPU_HEIGHT_MAX) {
        return IM_VF_ERR_INVALID_ARG;
    }
    crop = (im_vf_rect_t){0, 0, image->width, image->height};
    if (layer->src_rect.w != 0 || layer->src_rect.h != 0) {
        crop = layer->src_rect;
    }
    if (crop.x < 0 || crop.y < 0 || crop.w < 4 || crop.h < 4 ||
        (uint32_t)crop.x + crop.w > image->width ||
        (uint32_t)crop.y + crop.h > image->height) {
        return IM_VF_ERR_INVALID_ARG;
    }
    memset(view, 0, sizeof(*view));
    view->image = *image;
    view->layer_id = layer->layer_id;
    im_vf_display_blend_default(image->format, &view->blend);
    view->video = im_vf_display_layer_is_stream(layer);
    view->dst = (im_vf_rect_t){0, 0, crop.w, crop.h};
    if (layer->dst_rect.w != 0 || layer->dst_rect.h != 0) {
        view->dst = layer->dst_rect;
    }
    if (view->dst.w != crop.w || view->dst.h != crop.h) {
        return IM_VF_ERR_NOT_SUPPORTED;
    }
    if (view->dst.x < 0 || view->dst.y < 0 ||
        (uint32_t)view->dst.x + view->dst.w > display_config->lcd_size.w ||
        (uint32_t)view->dst.y + view->dst.h > display_config->lcd_size.h) {
        return IM_VF_ERR_INVALID_ARG;
    }
    bpp = im_vf_img_default_stride(image->format, 1U);
    if (image->stride[0] < image->width * bpp) {
        return IM_VF_ERR_INVALID_ARG;
    }
    if (im_vf_ipu_planar(image->format)) {
        if ((crop.x | crop.y | crop.w | crop.h |
             image->width | image->height) & 1U) {
            return IM_VF_ERR_INVALID_ARG;
        }
        if (view->image.stride[1] == 0U) {
            view->image.stride[1] = image->stride[0];
        }
        if (view->image.stride[1] < image->width) {
            return IM_VF_ERR_INVALID_ARG;
        }
        if (view->image.vaddr[1] == NULL) {
            view->image.vaddr[1] = (uint8_t *)image->vaddr[0] +
                image->stride[0] * image->height;
        }
        view->image.vaddr[1] = (uint8_t *)view->image.vaddr[1] +
            crop.y / 2U * view->image.stride[1] + crop.x;
    } else if (image->format == IM_VF_FMT_YUYV && ((crop.x | crop.w) & 1U)) {
        return IM_VF_ERR_INVALID_ARG;
    }
    view->image.vaddr[0] = (uint8_t *)image->vaddr[0] +
        crop.y * image->stride[0] + crop.x * bpp;
    view->image.width = crop.w;
    view->image.height = crop.h;
    view->image.data_size = 0U;
    return IM_VF_OK;
}

static bool im_vf_ipu_dma_valid(const im_vf_image_t *image)
{
    if (image->width < 4U || image->height < 4U ||
        image->width > IM_VF_IPU_WIDTH_MAX || image->height > IM_VF_IPU_HEIGHT_MAX ||
        ((uintptr_t)image->vaddr[0] & 7U) ||
        (image->stride[0] & 7U) || image->stride[0] <
        im_vf_img_default_stride(image->format, image->width)) {
        return false;
    }
    return !im_vf_ipu_planar(image->format) ||
        (image->vaddr[1] != NULL && !((uintptr_t)image->vaddr[1] & 7U) &&
         !(image->stride[1] & 7U) && image->stride[1] >= image->width);
}

static bool im_vf_ipu_contains(const im_vf_rect_t *outer,
                               const im_vf_rect_t *inner)
{
    return outer->x <= inner->x && outer->y <= inner->y &&
        (int32_t)outer->x + outer->w >= (int32_t)inner->x + inner->w &&
        (int32_t)outer->y + outer->h >= (int32_t)inner->y + inner->h;
}

/* Bit N means input N can be background. Combine geometry, slot format and
 * output coverage masks; selecting slots never allocates or touches hardware. */
static uint8_t im_vf_ipu_background_mask(const im_vf_ipu_view_t views[2],
                                         uint8_t count,
                                         const im_vf_display_cfg_t *display_config)
{
    uint8_t bg_mask = 0U;
    uint8_t ch_mask = 0U;
    uint8_t cover_mask = 0U;
    uint8_t contain_mask = 0U;
    uint8_t i;

    for (i = 0U; i < count; i++) {
        im_vf_pixel_format_t fmt = views[i].image.format;
        uint8_t bit = 1U << i;

        if (!im_vf_ipu_dma_valid(&views[i].image)) {
            continue;
        }
        if (fmt == IM_VF_FMT_NV12 || fmt == IM_VF_FMT_ARGB8888 ||
            fmt == IM_VF_FMT_YUYV) {
            bg_mask |= bit;
        }
        if (fmt == IM_VF_FMT_NV12 || fmt == IM_VF_FMT_NV21 ||
            fmt == IM_VF_FMT_ARGB8888) {
            ch_mask |= bit;
        }
        if (views[i].dst.x == 0 && views[i].dst.y == 0 &&
            views[i].dst.w == display_config->lcd_size.w &&
            views[i].dst.h == display_config->lcd_size.h) {
            cover_mask |= bit;
        }
        if (count == 1U || im_vf_ipu_contains(&views[i].dst,
                                               &views[1U - i].dst)) {
            contain_mask |= bit;
        }
    }
    if (count == 1U) {
        /* Middleware switches a disabled-channel0 OSD job to CSC; that path
         * cannot emit packed YUYV even though two-layer OSD supports it. */
        if (views[0].image.format == IM_VF_FMT_YUYV) {
            return 0U;
        }
        return bg_mask & cover_mask;
    }
    return bg_mask & cover_mask & contain_mask &
        (((ch_mask & 1U) << 1U) | ((ch_mask & 2U) >> 1U));
}

uint32_t im_vf_display_ipu_required_stride(const im_vf_display_cfg_t *display_config,
                                           im_vf_pixel_format_t fmt,
                                           uint16_t width)
{
    (void)display_config;
    return IM_VF_ALIGN_UP(im_vf_img_default_stride(fmt, width), 8U);
}

static int im_vf_ipu_stage_video(im_vf_ipu_view_t *video,
                                 const im_vf_display_cfg_t *display_config,
                                 bool full_output, bool draw_osd)
{
    im_vf_display_cfg_t copy_cfg;
    im_vf_image_t *target = &g_ipu.staging;
    im_vf_pixel_format_t fmt = video->image.format == IM_VF_FMT_GREY ?
        IM_VF_FMT_NV12 : video->image.format;
    uint16_t width = full_output ? display_config->lcd_size.w : video->image.width;
    uint16_t height = full_output ? display_config->lcd_size.h : video->image.height;
    uint32_t stride = im_vf_display_ipu_required_stride(display_config, fmt, width);
    uint32_t bytes = im_vf_img_calc_size(fmt, width, height, stride);
    int ret;

    if (!display_config->allow_canvas_fallback || (fmt != IM_VF_FMT_NV12 &&
        fmt != IM_VF_FMT_NV21 && fmt != IM_VF_FMT_ARGB8888)) {
        return IM_VF_ERR_NOT_SUPPORTED;
    }
    if (bytes == 0U || width > IM_VF_IPU_WIDTH_MAX) {
        return IM_VF_ERR_INVALID_ARG;
    }
    if (target->vaddr[0] == NULL || target->data_size != bytes ||
        target->width != width || target->height != height || target->format != fmt) {
        void *storage = im_vf_memalign(IM_VF_IPU_DMA_ALIGN, bytes);

        if (storage == NULL) {
            return IM_VF_ERR_NO_MEMORY;
        }
        im_vf_free(target->vaddr[0]);
        memset(target, 0, sizeof(*target));
        target->vaddr[0] = storage;
        target->width = width;
        target->height = height;
        target->format = fmt;
        target->stride[0] = stride;
        target->data_size = bytes;
        if (im_vf_ipu_planar(fmt)) {
            target->vaddr[1] = (uint8_t *)storage + stride * height;
            target->stride[1] = stride;
        }
    }
    memset(&copy_cfg, 0, sizeof(copy_cfg));
    copy_cfg.lcd_size = (im_vf_size_t){width, height};
    copy_cfg.grey_display = display_config->grey_display;
    copy_cfg.layer_count = 1U;
    copy_cfg.layers[0].enable = true;
    copy_cfg.layers[0].source.type = IM_VF_DISPLAY_SOURCE_DISPLAY_STREAM;
    copy_cfg.layers[0].source.stream.frame_type = IM_VF_FRAME_INPUT;
    copy_cfg.layers[0].src_rect = (im_vf_rect_t){0, 0,
        video->image.width, video->image.height};
    copy_cfg.layers[0].dst_rect = full_output ? video->dst :
        copy_cfg.layers[0].src_rect;
    /* Force row-wise blit even for cropped views with padded strides. */
    copy_cfg.backend = IM_VF_DISPLAY_BACKEND_IPU_FB;
    ret = im_vf_display_canvas_prepare(&copy_cfg, &video->image, target);
    if (ret >= 0 && draw_osd) {
        ret = im_vf_display_osd_render(display_config->display_id, target,
            full_output ? 0 : video->dst.x, full_output ? 0 : video->dst.y);
    }
    if (ret < 0) {
        return ret;
    }
    video->image = *target;
    if (full_output) {
        video->dst = (im_vf_rect_t){0, 0, width, height};
    }
    return IM_VF_OK;
}

static void im_vf_ipu_fill_image(const im_vf_image_t *src,
                                 im_ipu_image_t *image,
                                 im_ipu_planes_t *planes)
{
    (void)im_vf_ipu_format(src->format, &image->format);
    /* AARRGGBB words are stored as B,G,R,A bytes on this SoC. */
    image->order = IM_IPU_ORDER_BGRA;
    image->width = src->width;
    image->height = src->height;
    planes->y.addr = src->vaddr[0];
    planes->y.stride_bytes = src->stride[0];
    if (im_vf_ipu_planar(src->format)) {
        planes->uv.addr = src->vaddr[1];
        planes->uv.stride_bytes = src->stride[1];
    }
}

int im_vf_display_ipu_init(void)
{
    if (!g_ipu_lock_inited) {
        os_mutex_init(&g_ipu_lock);
        g_ipu_lock_inited = true;
    }
    return IM_VF_OK;
}

#if IM_VF_DISPLAY_OSD_DRAW_ON_FB
/* Compose a full-width video and an optional contained UI directly into a
 * region of the full output. Other geometries retain the existing fallback. */
static int try_prepare_nv12_region_plan(const im_vf_display_cfg_t *display_config,
    const im_vf_ipu_view_t layer_views[2], uint8_t layer_count,
    int video_layer_index, im_vf_display_ipu_plan_t *compose_plan)
{
    const im_vf_ipu_view_t *video_view;
    uint8_t video_count = 0;
    uint8_t layer_index;
    if (video_layer_index < 0 || display_config->grey_display ||
        !display_config->lcd_size.w || !display_config->lcd_size.h ||
        display_config->lcd_size.w > IM_VF_IPU_WIDTH_MAX ||
        ((display_config->lcd_size.w | display_config->lcd_size.h) & 1U))
        return IM_VF_ERR_NOT_SUPPORTED;
    video_view = &layer_views[video_layer_index];
    if (video_view->image.format != IM_VF_FMT_NV12 || video_view->dst.x != 0 ||
        video_view->dst.w != display_config->lcd_size.w ||
        ((video_view->dst.y | video_view->dst.h) & 1U))
        return IM_VF_ERR_NOT_SUPPORTED;
    for (layer_index = 0; layer_index < layer_count; ++layer_index) {
        const im_vf_ipu_view_t *layer_view = &layer_views[layer_index];
        video_count += layer_view->video;
        if (!im_vf_ipu_dma_valid(&layer_view->image) ||
            (!layer_view->video && (layer_view->image.format != IM_VF_FMT_ARGB8888 ||
                !im_vf_ipu_contains(&video_view->dst, &layer_view->dst))))
            return IM_VF_ERR_NOT_SUPPORTED;
    }
    if (video_count != 1U)
        return IM_VF_ERR_NOT_SUPPORTED;
    memcpy(compose_plan->views, layer_views, layer_count * sizeof(*layer_views));
    compose_plan->count = layer_count;
    compose_plan->background = (uint8_t)video_layer_index;
    compose_plan->output_layout.format = IM_VF_FMT_NV12;
    compose_plan->output_layout.width = display_config->lcd_size.w;
    compose_plan->output_layout.height = display_config->lcd_size.h;
    compose_plan->output_layout.stride[0] = im_vf_display_ipu_required_stride(
        display_config, IM_VF_FMT_NV12, display_config->lcd_size.w);
    compose_plan->output_layout.stride[1] = compose_plan->output_layout.stride[0];
    compose_plan->output_rect = (im_vf_rect_t){0, 0,
        display_config->lcd_size.w, display_config->lcd_size.h};
    compose_plan->postprocess.render_rect = video_view->dst;
    compose_plan->postprocess.fill_nv12_border = true;
    compose_plan->postprocess.draw_osd = display_config->enable_osd;
    compose_plan->postprocess.display_id = display_config->display_id;
    /* The previous geometry fallback drew OSD on a full-screen staging image. */
    compose_plan->postprocess.osd_clip_rect = compose_plan->output_rect;
    return IM_VF_OK;
}
#endif

int im_vf_display_ipu_prepare_layers(const im_vf_frame_t *metadata,
    const im_vf_display_cfg_t *display_config, const im_vf_image_t *images[],
    im_vf_display_ipu_plan_t *compose_plan)
{
    im_vf_ipu_view_t views[2];
    im_vf_display_mode_t mode;
    uint8_t count = 0;
    uint8_t i;
    uint8_t mask;
    uint8_t bg;
    int video_index = -1;
    int ret;
    bool draw_osd = false;
    if (!metadata || !display_config || !compose_plan)
        return IM_VF_ERR_INVALID_ARG;
    memset(compose_plan, 0, sizeof(*compose_plan));
    ret = im_vf_display_resolve_mode(display_config, &mode);
    if (ret != IM_VF_OK || mode != IM_VF_DISPLAY_MODE_IPU_FB_SINGLE)
        return ret != IM_VF_OK ? ret : IM_VF_ERR_NOT_SUPPORTED;
    ret = im_vf_display_validate_config(display_config);
    if (ret != IM_VF_OK)
        return ret;
    for (i = 0; i < display_config->layer_count; ++i) {
        const im_vf_display_layer_cfg_t *layer = &display_config->layers[i];
        const im_vf_image_t *image;
        if (!layer->enable)
            continue;
        if (count >= 2U)
            return IM_VF_ERR_NOT_SUPPORTED;
        image = images ? images[i] : (im_vf_display_layer_is_external(layer) ?
            im_vf_display_layer_image(layer) : &metadata->image);
        ret = im_vf_ipu_normalize(layer, image, display_config, &views[count]);
        if (ret != IM_VF_OK)
            return ret;
        if (views[count].video)
            video_index = count;
        ++count;
    }
    if (!count)
        return IM_VF_ERR_INVALID_ARG;
    os_mutex_lock(&g_ipu_lock);
    if (g_ipu.faulted) {
        ret = IM_VF_ERR_BAD_STATE;
        goto done;
    }
    if (video_index < 0 && (display_config->enable_osd || display_config->grey_display)) {
        ret = IM_VF_ERR_NOT_SUPPORTED;
        goto done;
    }
#if !IM_VF_DISPLAY_OSD_DRAW_ON_FB
    draw_osd = display_config->enable_osd && im_vf_display_osd_has_content(display_config->display_id);
#endif
    mask = im_vf_ipu_background_mask(views, count, display_config);
#if IM_VF_DISPLAY_OSD_DRAW_ON_FB
    if (!mask) {
        ret = try_prepare_nv12_region_plan(display_config, views, count, video_index, compose_plan);
        if (ret != IM_VF_ERR_NOT_SUPPORTED)
            goto done;
    }
#endif
    if (!mask) {
        if (video_index < 0) {
            ret = IM_VF_ERR_NOT_SUPPORTED;
            goto done;
        }
        ret = im_vf_ipu_stage_video(&views[video_index], display_config, true, draw_osd);
        if (ret != IM_VF_OK)
            goto done;
    } else if (video_index >= 0 && (draw_osd || display_config->grey_display ||
               views[video_index].image.format == IM_VF_FMT_GREY)) {
        ret = im_vf_ipu_stage_video(&views[video_index], display_config, false, draw_osd);
        if (ret != IM_VF_OK)
            goto done;
    }
    mask = im_vf_ipu_background_mask(views, count, display_config);
    if (!mask) {
        ret = IM_VF_ERR_NOT_SUPPORTED;
        goto done;
    }
    bg = mask == 3U ? (views[0].layer_id < views[1].layer_id ? 0U : 1U) :
        (mask & 1U ? 0U : 1U);
    memcpy(compose_plan->views, views, count * sizeof(*views));
    compose_plan->count = count;
    compose_plan->background = bg;
    compose_plan->output_rect = views[bg].dst;
    compose_plan->output_layout.format = views[bg].image.format;
    compose_plan->output_layout.width = views[bg].image.width;
    compose_plan->output_layout.height = views[bg].image.height;
    compose_plan->output_layout.stride[0] = im_vf_display_ipu_required_stride(display_config,
        views[bg].image.format, views[bg].image.width);
    if (views[bg].image.format == IM_VF_FMT_NV12 || views[bg].image.format == IM_VF_FMT_NV21)
        compose_plan->output_layout.stride[1] = compose_plan->output_layout.stride[0];
    compose_plan->postprocess.render_rect = (im_vf_rect_t){0, 0,
        compose_plan->output_layout.width, compose_plan->output_layout.height};
#if IM_VF_DISPLAY_OSD_DRAW_ON_FB
    compose_plan->postprocess.draw_osd = display_config->enable_osd;
    compose_plan->postprocess.display_id = display_config->display_id;
    if (video_index >= 0)
        compose_plan->postprocess.osd_clip_rect = views[video_index].dst;
#endif
    ret = IM_VF_OK;
done:
    os_mutex_unlock(&g_ipu_lock);
    return ret;
}

/* The display executor owns target and every input lease. This function never
 * allocates output pixels or submits FB; plans cannot outlive the compose lock. */
int im_vf_display_ipu_compose_to(const im_vf_display_ipu_plan_t *compose_plan,
    im_vf_image_t *target, im_vf_display_present_result_t *result)
{
    im_ipu_config_t config = {0};
    im_ipu_frame_t frame = {0};
    im_ipu_frame_result_t frame_result = IM_IPU_FRAME_HW_ERROR;
    const im_vf_ipu_view_t *bg;
    const im_vf_ipu_view_t *ch;
    error_code_t status;
    int ret;
    if (!compose_plan || !target || !result || !compose_plan->count || compose_plan->count > 2U ||
        compose_plan->background >= compose_plan->count)
        return IM_VF_ERR_INVALID_ARG;
    result->source_state = IM_VF_DISPLAY_LAYER_CANCELED;
    if (target->format != compose_plan->output_layout.format ||
        target->width != compose_plan->output_layout.width || target->height != compose_plan->output_layout.height)
        return IM_VF_ERR_INVALID_ARG;
    ret = im_vf_image_validate(target);
    if (ret != IM_VF_OK)
        return ret;
    bg = &compose_plan->views[compose_plan->background];
    ch = &compose_plan->views[1U - compose_plan->background];
    const im_vf_rect_t *render_rect = &compose_plan->postprocess.render_rect;
    if (render_rect->x < 0 || render_rect->y < 0 || render_rect->w <= 0 || render_rect->h <= 0 ||
        (uint32_t)render_rect->w != bg->image.width ||
        (uint32_t)render_rect->h != bg->image.height ||
        (uint32_t)render_rect->x + render_rect->w > target->width ||
        (uint32_t)render_rect->y + render_rect->h > target->height ||
        (im_vf_ipu_planar(target->format) &&
            ((render_rect->x | render_rect->y | render_rect->w | render_rect->h) & 1U)))
        return IM_VF_ERR_INVALID_ARG;
    os_mutex_lock(&g_ipu_lock);
    if (g_ipu.faulted) {
        ret = IM_VF_ERR_BAD_STATE;
        goto done;
    }
    if (!g_ipu.handle) {
        status = im_ipu_init(&g_ipu.handle);
        if (status != IM_OK) {
            IM_LOGE("im_vf display: IPU init failed sdk=%d", (int)status);
            ret = im_vf_display_ipu_map_error(status);
            goto done;
        }
    }
    config.mode = IM_IPU_MODE_OSD;
    config.refresh = IM_IPU_REFRESH_SINGLE;
    config.route = IM_IPU_ROUTE_PSRAM;
    im_vf_ipu_fill_image(&bg->image, &config.background,
        &frame.background);
    ret = im_vf_ipu_apply_blend(&bg->blend, &config.background_alpha,
                               &config.premultiply.background_premultiplied);
    if (ret != IM_VF_OK)
        goto done;
    if (compose_plan->count == 2U) {
        config.channel0.enable = true;
        im_vf_ipu_fill_image(&ch->image, &config.channel0.image,
            &frame.channel0);
        ret = im_vf_ipu_apply_blend(&ch->blend, &config.channel0.alpha,
                                   &config.premultiply.channel0_premultiplied);
        if (ret != IM_VF_OK)
            goto done;
        config.channel0.xpos = ch->dst.x - bg->dst.x;
        config.channel0.ypos = ch->dst.y - bg->dst.y;
        config.foreground = bg->layer_id > ch->layer_id ?
            IM_IPU_LAYER_BACKGROUND : IM_IPU_LAYER_CHANNEL0;
    }
    frame.output.format = config.background.format;
    frame.output.order = config.background.order;
    frame.output.y.addr = (uint8_t *)target->vaddr[0] +
        (size_t)render_rect->y * target->stride[0] +
        (size_t)render_rect->x * im_vf_img_default_stride(target->format, 1U);
    frame.output.y.stride_bytes = target->stride[0];
    if (im_vf_ipu_planar(target->format))
        frame.output.uv.addr = (uint8_t *)target->vaddr[1] +
            (size_t)(render_rect->y / 2) * target->stride[1] + render_rect->x;
    frame.output.uv.stride_bytes = target->stride[1];
    status = im_ipu_process_frame(g_ipu.handle, &config, &frame,
        &frame_result, IM_VF_CFG_IPU_TIMEOUT_MS);
    if (status != IM_OK || frame_result != IM_IPU_FRAME_DONE) {
        IM_LOGE("im_vf display: IPU compose failed sdk=%d result=%d", (int)status, frame_result);
        ret = status != IM_OK ? im_vf_display_ipu_map_error(status) :
            (frame_result == IM_IPU_FRAME_TIMEOUT ? IM_VF_ERR_TIMEOUT : IM_VF_ERR_DRIVER);
        status = im_ipu_stop(g_ipu.handle, IM_VF_CFG_IPU_TIMEOUT_MS);
        if (status != IM_OK) {
            g_ipu.faulted = true;
            result->source_state = IM_VF_DISPLAY_LAYER_UNKNOWN;
        }
        goto done;
    }
    result->source_state = IM_VF_DISPLAY_LAYER_CONSUMED;
    result->output_rect = compose_plan->output_rect;
    result->postprocess = compose_plan->postprocess;
    ret = IM_VF_OK;
    if (!g_ipu.logged_layout) {
        IM_LOGI("[IM_VF_IPU] bg=layer%u foreground=%s output=%ux%u %s",
            bg->layer_id, compose_plan->count == 2U && bg->layer_id < ch->layer_id ? "channel0" : "background",
            (unsigned)target->width, (unsigned)target->height, im_vf_format_name(target->format));
        g_ipu.logged_layout = true;
    }
done:
    os_mutex_unlock(&g_ipu_lock);
    return ret;
}

void im_vf_display_ipu_memory(im_vf_memory_info_t *info)
{
    if (!g_ipu_lock_inited)
        return;
    os_mutex_lock(&g_ipu_lock);
    info->ipu_staging_bytes = g_ipu.staging.data_size;
    os_mutex_unlock(&g_ipu_lock);
}

int im_vf_display_ipu_quiesce(void)
{
    error_code_t status = IM_OK;

    if (!g_ipu_lock_inited) {
        return IM_VF_OK;
    }
    os_mutex_lock(&g_ipu_lock);
    if (g_ipu.handle != NULL) {
        status = im_ipu_stop(g_ipu.handle, IM_VF_CFG_IPU_TIMEOUT_MS);
    }
    if (status == IM_OK) {
        g_ipu.faulted = false;
    }
    os_mutex_unlock(&g_ipu_lock);
    return im_vf_display_ipu_map_error(status);
}

int im_vf_display_ipu_deinit(void)
{
    error_code_t status;
    int ret = im_vf_display_ipu_quiesce();

    if (ret != IM_VF_OK || !g_ipu_lock_inited) {
        return ret;
    }
    os_mutex_lock(&g_ipu_lock);
    status = im_ipu_deinit(&g_ipu.handle);
    if (status != IM_OK) {
        os_mutex_unlock(&g_ipu_lock);
        IM_LOGE("im_vf display: IPU deinit failed sdk=%d", (int)status);
        return im_vf_display_ipu_map_error(status);
    }
    im_vf_free(g_ipu.staging.vaddr[0]);
    memset(&g_ipu, 0, sizeof(g_ipu));
    os_mutex_unlock(&g_ipu_lock);
    return IM_VF_OK;
}
