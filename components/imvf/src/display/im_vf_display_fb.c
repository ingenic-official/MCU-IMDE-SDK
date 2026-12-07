#include "im_vf_display_internal.h"
#include <fb.h>
#include <im_cache.h>

/* g_fb_lock serializes IO only. Native-slot references use short critical
 * sections, so a producer never waits behind a blocking pan_display(). */
static fb_handle_t *g_fb_handle;
static fb_handle_t *g_fb_attached;
static fb_info_t g_fb_info;
static bool g_fb_ready;
static bool g_fb_using_external_config;
static struct mutex g_fb_lock;
static bool g_fb_lock_inited;
static bool g_fb_primed;
static bool g_fb_faulted;
static bool g_fb_retiring;
static bool g_fb_stop_confirmed;
static error_code_t g_fb_stop_error;
static im_vf_frame_t *g_fb_scan_frame;
static im_vf_frame_t *g_fb_pending_frame;
static uint32_t g_fb_managed_cookie;
typedef struct {
    im_vf_frame_t frame;
    uint8_t *base;
    size_t capacity;
} im_vf_fb_slot_t;
static im_vf_fb_slot_t g_fb_slots[2];
static bool g_fb_slots_ready;
static size_t g_fb_cache_line;

static int im_vf_display_fb_map_error(error_code_t status)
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
    case IM_ERR_NOT_FOUND:
    case IM_ERR_NO_DEVICE:
        return IM_VF_ERR_NOT_FOUND;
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

static int im_vf_display_fb_format(im_vf_pixel_format_t format,
                                   fb_pixel_format_t *out)
{
    switch (format) {
    case IM_VF_FMT_NV12:
        *out = FB_PIXEL_FORMAT_NV12;
        break;
    case IM_VF_FMT_NV21:
        *out = FB_PIXEL_FORMAT_NV21;
        break;
    case IM_VF_FMT_RGB565:
        *out = FB_PIXEL_FORMAT_RGB565;
        break;
    case IM_VF_FMT_ARGB8888:
        *out = FB_PIXEL_FORMAT_ARGB8888;
        break;
    case IM_VF_FMT_YUYV:
        *out = FB_PIXEL_FORMAT_YUV422;
        break;
    default:
        return IM_VF_ERR_NOT_SUPPORTED;
    }
    return IM_VF_OK;
}

static uint8_t im_vf_display_fb_packed_bpp(im_vf_pixel_format_t format)
{
    if (format == IM_VF_FMT_YUYV) {
        return 2U;
    }
    return im_vf_display_rgb_bpp(format);
}


static int fb_slot_retain(im_vf_frame_t *frame)
{
    int ret = IM_VF_OK;
    os_enter_critical();
    if (!frame || frame->ref_cnt <= 0 || frame->ref_cnt == INT32_MAX)
        ret = IM_VF_ERR_BAD_STATE;
    else ++frame->ref_cnt;
    os_exit_critical();
    if (ret != IM_VF_OK)
        IM_LOGE("im_vf display: FB slot retain failed ret=%d", ret);
    return ret;
}

static int fb_slot_release(im_vf_frame_t *frame)
{
    bool available = false;
    os_enter_critical();
    if (!frame || frame->ref_cnt <= 0) {
        os_exit_critical();
        IM_LOGE("im_vf display: FB slot release invalid ref");
        return IM_VF_ERR_BAD_STATE;
    }
    available = --frame->ref_cnt == 0;
    os_exit_critical();
    if (available)
        im_vf_display_wake();
    return IM_VF_OK;
}

static const im_vf_frame_owner_ops_t g_fb_owner_ops = {
    .retain = fb_slot_retain, .release = fb_slot_release,
};

/* Caller owns one reference; no descriptor is modified while retained. */
static int im_vf_display_fb_make_target(const im_vf_image_t *layout,
    im_vf_fb_slot_t *slot, im_vf_image_t *target)
{
    uint32_t width = layout->width;
    uint32_t height = layout->height;
    uint32_t stride = layout->stride[0];
    uint32_t uv_stride;
    uint64_t uv_offset = 0;
    uint64_t bytes;
    uint8_t bpp = im_vf_display_fb_packed_bpp(layout->format);
    bool planar = layout->format == IM_VF_FMT_NV12 || layout->format == IM_VF_FMT_NV21;
    if (!width || !height || (!planar && !bpp))
        return IM_VF_ERR_NOT_SUPPORTED;
    if (!stride)
        stride = IM_VF_ALIGN_UP(width * (planar ? 1U : bpp), 8U);
    if ((stride & 7U) || stride < width * (planar ? 1U : bpp) || ((uintptr_t)slot->base & 7U))
        return IM_VF_ERR_NOT_SUPPORTED;
    if ((planar && ((width | height) & 1U)) ||
        (layout->format == IM_VF_FMT_YUYV && (width & 1U)))
        return IM_VF_ERR_INVALID_ARG;
    bytes = (uint64_t)stride * height;
    uv_stride = layout->stride[1] ? layout->stride[1] : stride;
    if (planar) {
        if ((uv_stride & 7U) || uv_stride < width)
            return IM_VF_ERR_NOT_SUPPORTED;
        uv_offset = IM_VF_ALIGN_UP(bytes, 8U);
        bytes = uv_offset + (uint64_t)uv_stride * (height / 2U);
    }
    if (bytes > slot->capacity || bytes > UINT32_MAX)
        return IM_VF_ERR_NOT_SUPPORTED;
    *target = *layout;
    memset(target->vaddr, 0, sizeof(target->vaddr));
    memset(target->stride, 0, sizeof(target->stride));
    target->vaddr[0] = slot->base;
    target->stride[0] = stride;
    target->data_size = (uint32_t)bytes;
    if (planar) {
        target->vaddr[1] = slot->base + (size_t)uv_offset;
        target->stride[1] = uv_stride;
    }
    return IM_VF_OK;
}

int im_vf_display_fb_try_acquire(const im_vf_image_t *layout,
    const im_vf_frame_t *metadata, im_vf_frame_t **output)
{
    im_vf_fb_slot_t *slot = NULL;
    im_vf_image_t probe;
    uint8_t i;
    int ret;
    if (!layout || !output)
        return IM_VF_ERR_INVALID_ARG;
    *output = NULL;
    os_enter_critical();
    if (!g_fb_ready || g_fb_faulted || g_fb_retiring) {
        os_exit_critical();
        return IM_VF_ERR_BAD_STATE;
    }
    if (!g_fb_slots_ready || !g_fb_cache_line ||
        (uintptr_t)g_fb_slots[0].base % g_fb_cache_line ||
        g_fb_slots[0].capacity % g_fb_cache_line) {
        os_exit_critical();
        return IM_VF_ERR_NOT_SUPPORTED;
    }
    /* Layout capability is independent of temporary slot occupancy. */
    ret = im_vf_display_fb_make_target(layout, &g_fb_slots[0], &probe);
    if (ret != IM_VF_OK) {
        os_exit_critical();
        return ret;
    }
    for (i = 0; i < 2; ++i)
        if (g_fb_slots[i].frame.ref_cnt == 0) {
            slot = &g_fb_slots[i];
            slot->frame.ref_cnt = 1;
            break;
        }
    os_exit_critical();
    if (!slot)
        return IM_VF_ERR_BUSY;
    ret = im_vf_display_fb_make_target(layout, slot, &slot->frame.image);
    if (ret != IM_VF_OK) {
        fb_slot_release(&slot->frame);
        return ret;
    }
    slot->frame.frame_type = IM_VF_FRAME_DISPLAY;
    slot->frame.stream_id = metadata ? metadata->stream_id : 0;
    slot->frame.camera_id = metadata ? metadata->camera_id : IM_VF_CAMERA_NONE;
    slot->frame.image.frame_id = metadata ? metadata->image.frame_id : layout->frame_id;
    slot->frame.image.timestamp = metadata ? metadata->image.timestamp : layout->timestamp;
    *output = &slot->frame;
    return IM_VF_OK;
}

int im_vf_display_fb_target_state(void)
{
    int ret;
    os_enter_critical();
    ret = g_fb_ready && !g_fb_faulted && !g_fb_retiring ? IM_VF_OK : IM_VF_ERR_BAD_STATE;
    os_exit_critical();
    return ret;
}

bool im_vf_display_fb_overlaps(const im_vf_image_t *image)
{
    uintptr_t begin;
    uintptr_t end;
    size_t capacity;
    uint8_t i;
    if (!image)
        return false;
    os_enter_critical();
    begin = (uintptr_t)g_fb_info.fb_mem;
    capacity = (size_t)g_fb_info.bytes_per_frame * g_fb_info.frame_count;
    os_exit_critical();
    if (!begin || !capacity)
        return false;
    end = begin + capacity;
    if (end < begin)
        return true;
    for (i = 0; i < 3; ++i)
        if (image->vaddr[i]) {
            uintptr_t address = (uintptr_t)image->vaddr[i];
            uint32_t rows = image->height;
            if ((i == 1U && (image->format == IM_VF_FMT_NV12 || image->format == IM_VF_FMT_NV21)) ||
                (i > 0U && image->format == IM_VF_FMT_I420))
                rows /= 2U;
            size_t bytes = (size_t)image->stride[i] * rows;
            if (address + bytes < address || (address < end && address + bytes > begin))
                return true;
        }
    return false;
}

/* IO lock held; new state is published before producers can claim a slot. */
static int im_vf_display_fb_open_once(void)
{
    fb_info_t info;
    error_code_t status;
    uint8_t i;
    size_t line_size;
    if (g_fb_retiring || g_fb_stop_error != IM_OK)
        return IM_VF_ERR_BAD_STATE;
    if (g_fb_ready)
        return IM_VF_OK;
    status = IM_OK;
    if (g_fb_attached)
        g_fb_handle = g_fb_attached;
    else status = fb_open(IM_VF_CFG_DISPLAY_FB_DEVICE_NAME, &g_fb_handle);
    if (status != IM_OK) {
        IM_LOGE("im_vf display: FB open failed device=%s sdk=%d",
                IM_VF_CFG_DISPLAY_FB_DEVICE_NAME, (int)status);
        return im_vf_display_fb_map_error(status);
    }
    status = fb_get_info(g_fb_handle, &info);
    if (status == IM_OK) {
        status = fb_enable(g_fb_handle);
    }
    if (status != IM_OK) {
        if (!g_fb_attached)
            (void)fb_close(g_fb_handle);
        g_fb_handle = NULL;
        return im_vf_display_fb_map_error(status);
    }
    line_size = sys_cache_data_line_size_get();
    os_enter_critical();
    g_fb_info = info;
    g_fb_cache_line = line_size ? line_size : 1U;
    g_fb_slots_ready = info.fb_mem && info.frame_count >= 2U && info.bytes_per_frame;
    for (i = 0; i < 2; ++i) {
        im_vf_frame_init(&g_fb_slots[i].frame);
        g_fb_slots[i].base = info.fb_mem ? (uint8_t *)info.fb_mem + (size_t)i * info.bytes_per_frame : NULL;
        g_fb_slots[i].capacity = info.bytes_per_frame;
        g_fb_slots[i].frame.owner = &g_fb_slots[i];
        g_fb_slots[i].frame.owner_ops = &g_fb_owner_ops;
        g_fb_slots[i].frame.ref_cnt = 0;
    }
    g_fb_stop_confirmed = false;
    g_fb_ready = true;
    os_exit_critical();
    IM_LOGI("[IM_VF_FB] %s opened xres=%u yres=%u fmt=%u stride=%u frames=%u",
        IM_VF_CFG_DISPLAY_FB_DEVICE_NAME, (unsigned)info.width, (unsigned)info.height,
        (unsigned)info.format, (unsigned)info.bytes_per_line, (unsigned)info.frame_count);
    return IM_VF_OK;
}

int im_vf_display_fb_init(void)
{
    if (!g_fb_lock_inited) {
        os_mutex_init(&g_fb_lock);
        g_fb_lock_inited = true;
    }
    return IM_VF_OK;
}

static int fb_release_ref(im_vf_frame_t **ref)
{
    int ret = *ref ? im_vf_frame_release(*ref) : IM_VF_OK;
    if (ret == IM_VF_OK)
        *ref = NULL;
    return ret;
}

int im_vf_display_fb_present_external(im_vf_frame_t *frame, const im_vf_rect_t *rect)
{
    fb_layer_config_t layer = {0};
    error_code_t status;
    int ret;
    if (!frame || !frame->owner || !rect || !frame->image.vaddr[0] || rect->x < 0 || rect->y < 0 ||
        rect->w <= 0 || rect->h <= 0 || (uint32_t)rect->w != frame->image.width ||
        (uint32_t)rect->h != frame->image.height)
        return IM_VF_ERR_INVALID_ARG;
#ifdef CONFIG_MIDDLEWARE_FB_DPU_NONBLOCK
    return IM_VF_ERR_NOT_SUPPORTED;
#endif
    ret = im_vf_display_fb_format(frame->image.format, &layer.format);
    if (ret != IM_VF_OK)
        return ret;
    os_mutex_lock(&g_fb_lock);
    ret = im_vf_display_fb_open_once();
    if (ret != IM_VF_OK || g_fb_faulted)
        goto done;
    if ((uint32_t)rect->x + rect->w > g_fb_info.width ||
        (uint32_t)rect->y + rect->h > g_fb_info.height) {
        ret = IM_VF_ERR_INVALID_ARG;
        goto done;
    }
    ret = im_vf_frame_retain(frame);
    if (ret != IM_VF_OK)
        goto done;
    layer.source = FB_LAYER_SOURCE_MEMORY;
    layer.width = frame->image.width;
    layer.height = frame->image.height;
    layer.xpos = rect->x;
    layer.ypos = rect->y;
    if (frame->image.format == IM_VF_FMT_NV12 || frame->image.format == IM_VF_FMT_NV21) {
        layer.y.addr = frame->image.vaddr[0];
        layer.y.stride_bytes = frame->image.stride[0];
        layer.uv.addr = frame->image.vaddr[1];
        layer.uv.stride_bytes = frame->image.stride[1];
    } else {
        layer.rgb.addr = frame->image.vaddr[0];
        layer.rgb.stride_bytes = frame->image.stride[0];
    }
    status = fb_set_config(g_fb_handle, &layer);
    if (status == IM_OK) {
        status = fb_enable_config(g_fb_handle);
    }
    if (status == IM_OK) {
        g_fb_using_external_config = true;
        g_fb_pending_frame = frame;
        status = fb_pan_display(g_fb_handle, 0U);
    }
    if (status == IM_OK) {
        /* Keep even a failed owner release reachable for cleanup retry. */
        im_vf_frame_t *old = g_fb_scan_frame;
        g_fb_scan_frame = frame;
        g_fb_pending_frame = old;
        ret = fb_release_ref(&g_fb_pending_frame);
        if (ret != IM_VF_OK)
            g_fb_faulted = true;
    } else if (g_fb_pending_frame) {
        os_enter_critical();
        g_fb_faulted = true;
        os_exit_critical();
        ret = im_vf_display_fb_map_error(status);
    } else {
        (void)im_vf_frame_release(frame);
        ret = im_vf_display_fb_map_error(status);
    }
done:
    if (ret == IM_VF_OK && g_fb_faulted)
        ret = IM_VF_ERR_BAD_STATE;
    os_mutex_unlock(&g_fb_lock);
    return ret;
}

static int im_vf_display_fb_copy_internal(const im_vf_image_t *frame,
                                          const im_vf_display_cfg_t *cfg,
                                          im_vf_image_t *target)
{
    im_vf_display_rects_t rects;
    uint32_t row;
    uint8_t bpp = im_vf_display_fb_packed_bpp(frame->format);
    int ret;

    ret = im_vf_display_get_direct_rects(frame, cfg, &rects);
    if (ret != IM_VF_OK) {
        return ret;
    }
    if (rects.dst_rect.x < 0 || rects.dst_rect.y < 0 ||
        (uint32_t)rects.dst_rect.x + rects.dst_rect.w > target->width ||
        (uint32_t)rects.dst_rect.y + rects.dst_rect.h > target->height) {
        return IM_VF_ERR_INVALID_ARG;
    }

    if (bpp != 0U) {
        if (frame->vaddr[0] == NULL || frame->stride[0] < frame->width * bpp ||
            target->stride[0] < target->width * bpp) {
            return IM_VF_ERR_INVALID_ARG;
        }
        memset(target->vaddr[0], 0, target->stride[0] * target->height);
        for (row = 0; row < (uint32_t)rects.src_rect.h; row++) {
            memcpy((uint8_t *)target->vaddr[0] +
                       (rects.dst_rect.y + row) * target->stride[0] +
                       (uint32_t)rects.dst_rect.x * bpp,
                   (const uint8_t *)frame->vaddr[0] +
                       (rects.src_rect.y + row) * frame->stride[0] +
                       (uint32_t)rects.src_rect.x * bpp,
                   (uint32_t)rects.src_rect.w * bpp);
        }
        return IM_VF_OK;
    }
    if ((frame->format != IM_VF_FMT_NV12 && frame->format != IM_VF_FMT_NV21) ||
        frame->vaddr[0] == NULL || frame->vaddr[1] == NULL) {
        return IM_VF_ERR_NOT_SUPPORTED;
    }
    if (frame->stride[0] < frame->width || frame->stride[1] < frame->width) {
        return IM_VF_ERR_INVALID_ARG;
    }
    if ((rects.src_rect.x | rects.src_rect.y | rects.src_rect.w |
         rects.src_rect.h | rects.dst_rect.x | rects.dst_rect.y |
         rects.dst_rect.w | rects.dst_rect.h) & 1U) {
        return IM_VF_ERR_INVALID_ARG;
    }
    memset(target->vaddr[0], 0, target->stride[0] * target->height);
    memset(target->vaddr[1], 0x80, target->stride[1] * target->height / 2U);
    for (row = 0; row < (uint32_t)rects.src_rect.h; row++) {
        memcpy((uint8_t *)target->vaddr[0] +
                   (rects.dst_rect.y + row) * target->stride[0] +
                   rects.dst_rect.x,
               (const uint8_t *)frame->vaddr[0] +
                   (rects.src_rect.y + row) * frame->stride[0] +
                   rects.src_rect.x,
               rects.src_rect.w);
    }
    for (row = 0; !cfg->grey_display &&
         row < (uint32_t)rects.src_rect.h / 2U; row++) {
        memcpy((uint8_t *)target->vaddr[1] +
                   (rects.dst_rect.y / 2U + row) * target->stride[1] +
                   rects.dst_rect.x,
               (const uint8_t *)frame->vaddr[1] +
                   (rects.src_rect.y / 2U + row) * frame->stride[1] +
                   rects.src_rect.x,
               rects.src_rect.w);
    }
    return IM_VF_OK;
}


/* Prepare only: no FB IO and no extra observation copy on the producer path. */
int im_vf_display_fb_render(im_vf_graph_t *graph, uint8_t display_index,
    const im_vf_frame_t *source, const im_vf_display_cfg_t *cfg,
    im_vf_display_present_result_t *result)
{
    im_vf_image_t layout = {0};
    const im_vf_image_t *inputs[1];
    im_vf_frame_t *output = NULL;
    int ret;
    if (!source || !cfg || !result)
        return IM_VF_ERR_INVALID_ARG;
    memset(result, 0, sizeof(*result));
    result->source_state = IM_VF_DISPLAY_LAYER_CANCELED;
    layout.format = source->image.format == IM_VF_FMT_GREY ? IM_VF_FMT_NV12 : source->image.format;
    layout.width = cfg->lcd_size.w;
    layout.height = cfg->lcd_size.h;
    layout.stride[0] = IM_VF_ALIGN_UP(im_vf_img_default_stride(layout.format, layout.width), 8U);
    if (layout.format == IM_VF_FMT_NV12 || layout.format == IM_VF_FMT_NV21)
        layout.stride[1] = layout.stride[0];
    inputs[0] = &source->image;
    ret = im_vf_display_output_acquire(graph, display_index, cfg, &layout,
        source, inputs, 1U, &output);
    if (ret != IM_VF_OK)
        return ret;
    ret = im_vf_display_fb_copy_internal(&source->image, cfg, &output->image);
    if (ret == IM_VF_ERR_NOT_SUPPORTED && cfg->allow_canvas_fallback)
        ret = im_vf_display_canvas_prepare(cfg, &source->image, &output->image);
#if !IM_VF_DISPLAY_OSD_DRAW_ON_FB
    if (ret >= 0 && cfg->enable_osd &&
        im_vf_display_osd_has_content(cfg->display_id))
        ret = im_vf_display_osd_render(cfg->display_id, &output->image, 0, 0);
#endif
    if (ret < 0) {
        im_vf_frame_release(output);
        return ret;
    }
    result->display_frame = output;
    result->output_rect = (im_vf_rect_t){0, 0, output->image.width, output->image.height};
#if IM_VF_DISPLAY_OSD_DRAW_ON_FB
    result->postprocess.draw_osd = cfg->enable_osd;
    result->postprocess.display_id = cfg->display_id;
    result->postprocess.render_rect = result->output_rect;
    result->postprocess.osd_clip_rect = result->output_rect;
#endif
    result->source_state = IM_VF_DISPLAY_LAYER_CONSUMED;
    return IM_VF_OK;
}

int im_vf_display_fb_show_internal(const im_vf_image_t *image,
    const im_vf_display_cfg_t *cfg, bool draw_osd, im_vf_display_present_result_t *result)
{
    im_vf_frame_t source;
    im_vf_display_present_result_t present = {0};
    im_vf_display_cfg_t config;
    im_vf_size_t size;
    int ret;
    if (!image || !cfg)
        return IM_VF_ERR_INVALID_ARG;
    ret = im_vf_display_fb_prepare(&size);
    if (ret != IM_VF_OK)
        return ret;
    config = *cfg;
    config.lcd_size = size;
    config.enable_osd = draw_osd;
    im_vf_frame_init(&source);
    source.image = *image;
    source.camera_id = IM_VF_CAMERA_NONE;
    ret = im_vf_display_fb_render(NULL, 0, &source, &config, &present);
    if (ret == IM_VF_OK)
        ret = im_vf_display_finish_output(present.display_frame,
            &present.output_rect, &present.postprocess);
    if (ret == IM_VF_OK) {
        ret = im_vf_display_fb_present_external(present.display_frame, &present.output_rect);
        present.fb_submitted = ret == IM_VF_OK;
    }
    if (result)
        *result = present;
    else if (present.display_frame)
        im_vf_frame_release(present.display_frame);
    return ret;
}

int im_vf_display_fb_show_direct(const im_vf_image_t *frame, const im_vf_display_cfg_t *cfg)
{
    if (!frame || !cfg)
        return IM_VF_ERR_INVALID_ARG;
    if (im_vf_display_cfg_has_external(cfg) || cfg->layer_count > 1U)
        return IM_VF_ERR_NOT_SUPPORTED;
    return im_vf_display_fb_show_internal(frame, cfg, false, NULL);
}

static int im_vf_display_fb_layout(im_vf_image_t *layout)
{
    layout->width = g_fb_info.width;
    layout->height = g_fb_info.height;
    layout->stride[0] = g_fb_info.bytes_per_line;
    switch (g_fb_info.format) {
    case FB_PIXEL_FORMAT_NV12:
        layout->format = IM_VF_FMT_NV12;
        break;
    case FB_PIXEL_FORMAT_NV21:
        layout->format = IM_VF_FMT_NV21;
        break;
    /* Black prewarm uses a supported layout of the same lane width. */
    case FB_PIXEL_FORMAT_RGB888:
    case FB_PIXEL_FORMAT_ARGB8888:
        layout->format = IM_VF_FMT_ARGB8888;
        break;
    case FB_PIXEL_FORMAT_RGB555:
    case FB_PIXEL_FORMAT_ARGB1555:
    case FB_PIXEL_FORMAT_RGB565:
        layout->format = IM_VF_FMT_RGB565;
        break;
    case FB_PIXEL_FORMAT_YUV422:
        layout->format = IM_VF_FMT_YUYV;
        break;
    default:
        return IM_VF_ERR_NOT_SUPPORTED;
    }
    return IM_VF_OK;
}

int im_vf_display_fb_prepare(im_vf_size_t *size)
{
    im_vf_image_t layout = {0};
    int ret;
    os_mutex_lock(&g_fb_lock);
    ret = im_vf_display_fb_open_once();
    if (ret == IM_VF_OK) {
        if (size)
            *size = (im_vf_size_t){g_fb_info.width, g_fb_info.height};
        ret = im_vf_display_fb_layout(&layout);
    }
    os_mutex_unlock(&g_fb_lock);
    return ret;
}

int im_vf_display_fb_prime(void)
{
    im_vf_image_t layout = {0};
    im_vf_frame_t *frame = NULL;
    int ret;

    os_mutex_lock(&g_fb_lock);
    if (!g_fb_ready || g_fb_primed || g_fb_managed_cookie) {
        os_mutex_unlock(&g_fb_lock);
        return IM_VF_OK;
    }
    ret = im_vf_display_fb_layout(&layout);
    os_mutex_unlock(&g_fb_lock);
    if (ret != IM_VF_OK) {
        IM_LOGE("imvf display: prime layout failed ret=%d", ret);
        return ret;
    }

    ret = im_vf_display_fb_try_acquire(&layout, NULL, &frame);
    if (ret == IM_VF_ERR_NOT_SUPPORTED) {
        /* A native slot can still prime scanout when it cannot be loaned to
         * asynchronous DMA writers (one slot or shared cache-line boundary). */
        os_enter_critical();
        if (g_fb_ready && !g_fb_retiring && !g_fb_faulted && g_fb_info.frame_count &&
            g_fb_slots[0].base && g_fb_slots[0].frame.ref_cnt == 0) {
            g_fb_slots[0].frame.ref_cnt = 1;
            frame = &g_fb_slots[0].frame;
        }
        os_exit_critical();
        if (frame) {
            ret = im_vf_display_fb_make_target(&layout, &g_fb_slots[0], &frame->image);
            frame->frame_type = IM_VF_FRAME_DISPLAY;
            frame->camera_id = IM_VF_CAMERA_NONE;
            if (ret != IM_VF_OK) {
                im_vf_frame_release(frame);
                frame = NULL;
            }
        }
    }
    if (ret == IM_VF_OK) {
        memset(frame->image.vaddr[0], 0, frame->image.data_size);
        if (frame->image.vaddr[1])
            memset(frame->image.vaddr[1], 0x80,
                   (size_t)frame->image.stride[1] * frame->image.height / 2U);
        im_vf_rect_t rect = {0, 0, frame->image.width, frame->image.height};
        ret = im_vf_display_fb_present_external(frame, &rect);
        im_vf_frame_release(frame);
    }
    if (ret == IM_VF_OK) {
        os_mutex_lock(&g_fb_lock);
        g_fb_primed = true;
        os_mutex_unlock(&g_fb_lock);
    }
    return ret;
}

/* IO lock held. No native storage may be returned to LVGL while a reader pins it. */
static int fb_drain_refs(void)
{
    int ret;
    uint8_t i;
    ret = fb_release_ref(&g_fb_scan_frame);
    if (ret == IM_VF_OK)
        ret = fb_release_ref(&g_fb_pending_frame);
    if (ret != IM_VF_OK)
        return ret;
    os_enter_critical();
    for (i = 0; i < 2; ++i)
        if (g_fb_slots[i].frame.ref_cnt) {
            os_exit_critical();
            return IM_VF_ERR_BUSY;
        }
    os_exit_critical();
    return IM_VF_OK;
}

/* IO lock held. */
static int fb_retire(void)
{
    error_code_t status;
    os_enter_critical();
    g_fb_retiring = true;
    os_exit_critical();
    if (g_fb_stop_error != IM_OK)
        return IM_VF_ERR_BAD_STATE;
    if (!g_fb_stop_confirmed && g_fb_handle) {
        status = fb_disable(g_fb_handle);
        if (status != IM_OK) {
            IM_LOGE("im_vf display: FB disable failed sdk=%d", (int)status);
            g_fb_stop_error = status;
            g_fb_faulted = true;
            return im_vf_display_fb_map_error(status);
        }
        g_fb_stop_confirmed = true;
    }
    return fb_drain_refs();
}

static void fb_reset(bool keep_loan)
{
    os_enter_critical();
    g_fb_ready = g_fb_using_external_config = g_fb_faulted = g_fb_primed = false;
    g_fb_slots_ready = g_fb_retiring = false;
    g_fb_handle = NULL;
    if (!keep_loan) {
        g_fb_attached = NULL;
        g_fb_managed_cookie = 0;
        memset(&g_fb_info, 0, sizeof(g_fb_info));
        g_fb_stop_confirmed = false;
        g_fb_stop_error = IM_OK;
    }
    os_exit_critical();
}

int im_vf_display_fb_deinit(void)
{
    int ret = IM_VF_OK;
    error_code_t status;
    if (!g_fb_lock_inited)
        return IM_VF_OK;
    os_mutex_lock(&g_fb_lock);
    if (g_fb_managed_cookie) {
        ret = IM_VF_ERR_BUSY;
        goto done;
    }
    ret = fb_retire();
    if (ret != IM_VF_OK)
        goto done;
    if (g_fb_handle) {
        status = g_fb_attached ? fb_disable_config(g_fb_handle) : fb_close(g_fb_handle);
        ret = im_vf_display_fb_map_error(status);
        if (ret != IM_VF_OK) {
            IM_LOGE("im_vf display: FB %s failed sdk=%d",
                    g_fb_attached ? "disable config" : "close", (int)status);
            goto done;
        }
    }
    fb_reset(false);
done:
    os_mutex_unlock(&g_fb_lock);
    return ret;
}

int im_vf_display_fb_attach(fb_handle_t *handle)
{
    int ret = IM_VF_OK;
    im_vf_display_fb_init();
    os_mutex_lock(&g_fb_lock);
    if (g_fb_managed_cookie || g_fb_ready || g_fb_scan_frame || g_fb_pending_frame || g_fb_retiring)
        ret = IM_VF_ERR_BUSY;
    else g_fb_attached = handle;
    os_mutex_unlock(&g_fb_lock);
    return ret;
}

size_t im_vf_display_fb_capacity(void)
{
    size_t bytes;
    os_enter_critical();
    bytes = (size_t)g_fb_info.bytes_per_frame * g_fb_info.frame_count;
    os_exit_critical();
    return bytes;
}

int im_vf_display_fb_claim_managed(fb_handle_t *handle, uint32_t cookie)
{
    error_code_t status;
    int ret = IM_VF_OK;
    if (!handle || !cookie)
        return IM_VF_ERR_INVALID_ARG;
    im_vf_display_fb_init();
    os_mutex_lock(&g_fb_lock);
    if (g_fb_ready || g_fb_attached || g_fb_scan_frame || g_fb_pending_frame || g_fb_retiring) {
        ret = IM_VF_ERR_BUSY;
        goto done;
    }
    g_fb_managed_cookie = cookie;
    g_fb_attached = g_fb_handle = handle;
    g_fb_primed = false;
    g_fb_stop_error = IM_OK;
    g_fb_stop_confirmed = false;

    /* Take over an enabled display: stopping it here would power-cycle the
     * panel (and the touch controller on the same rail) on every handoff.
     * The first present_external() only re-points the DPU at the graph layer. */
    bool enabled = false;
    status = fb_is_enabled(handle, &enabled);
    if (status == IM_OK && !enabled)
        status = IM_ERR_NOT_READY;

    if (status != IM_OK) {
        g_fb_faulted = true;
        g_fb_stop_error = status;
    }
    ret = im_vf_display_fb_map_error(status);
done:
    os_mutex_unlock(&g_fb_lock);
    return ret;
}

bool im_vf_display_fb_matches_managed(fb_handle_t *handle, uint32_t cookie)
{
    bool matches;
    os_mutex_lock(&g_fb_lock);
    matches = cookie && g_fb_managed_cookie == cookie && g_fb_attached == handle;
    os_mutex_unlock(&g_fb_lock);
    return matches;
}

int im_vf_display_fb_retire_managed(uint32_t cookie)
{
    int ret;
    os_mutex_lock(&g_fb_lock);
    if (!cookie || cookie != g_fb_managed_cookie) {
        ret = IM_VF_ERR_BAD_STATE;
        goto done;
    }
    /* The native restore has already re-pointed scan-out at an internal frame,
     * so only the graph's references are dropped here. The panel stays
     * enabled across the handoff; fb_disable() would power-cycle it. */
    os_enter_critical();
    g_fb_retiring = true;
    os_exit_critical();
    ret = fb_drain_refs();
    if (ret == IM_VF_OK)
        ret = im_vf_display_fb_map_error(fb_disable_config(g_fb_attached));
    if (ret == IM_VF_OK)
        fb_reset(true);
done:
    os_mutex_unlock(&g_fb_lock);
    return ret;
}

int im_vf_display_fb_detach_managed(uint32_t cookie)
{
    int ret = IM_VF_OK;
    os_mutex_lock(&g_fb_lock);
    if (!cookie || cookie != g_fb_managed_cookie || g_fb_ready ||
        g_fb_scan_frame || g_fb_pending_frame || g_fb_stop_error != IM_OK)
        ret = IM_VF_ERR_BUSY;
    else fb_reset(false);
    os_mutex_unlock(&g_fb_lock);
    return ret;
}
