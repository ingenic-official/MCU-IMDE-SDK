#include "osd/im_vf_osd_draw_box.h"

#include <string.h>
#include "im_vf_config.h"

typedef struct {
    uint8_t y;
    uint8_t u;
    uint8_t v;
    uint16_t rgb565;
    uint32_t argb8888;
} im_vf_osd_color_value_t;

/* Keep the established YUV palette, including the historical red U=44. */
static const im_vf_osd_color_value_t g_osd_colors[IM_VF_OSD_COLOR_COUNT] = {
    [IM_VF_OSD_COLOR_RED]    = {100U, 44U, 255U, 0xF800U, 0xFFFF0000U},
    [IM_VF_OSD_COLOR_GREEN]  = {120U, 70U, 60U,  0x07E0U, 0xFF00FF00U},
    [IM_VF_OSD_COLOR_BLUE]   = {100U, 240U, 70U, 0x001FU, 0xFF0000FFU},
    [IM_VF_OSD_COLOR_YELLOW] = {170U, 70U, 190U, 0xFCC8U, 0xFFFF983FU},
    [IM_VF_OSD_COLOR_CYAN]   = {170U, 220U, 40U, 0x07FFU, 0xFF00FFFFU},
};

typedef void (*im_vf_osd_fill_t)(uint8_t *dst, uint32_t count, uint32_t pixel);

typedef struct {
    uint8_t *plane[2];
    uint32_t stride[2];
    uint32_t width;
    uint32_t height;
    uint8_t bpp;
    im_vf_pixel_format_t format;
    im_vf_osd_fill_t fill;
    uint32_t clip_left;
    uint32_t clip_top;
    uint32_t clip_right;
    uint32_t clip_bottom;
} im_vf_osd_surface_t;

typedef struct {
    uint32_t left;
    uint32_t top;
    uint32_t right;
    uint32_t bottom;
} im_vf_osd_rect_t;

static void im_vf_osd_fill8(uint8_t *dst, uint32_t count, uint32_t pixel)
{
    memset(dst, (uint8_t)pixel, count);
}

/* Explicit builtins stay inline with the SDK's -fno-builtin. Aligned rows use
 * halfword/word stores; unaligned rows use safe byte stores, without aliasing
 * typed pointers onto caller storage. */
static void im_vf_osd_fill16(uint8_t *dst, uint32_t count, uint32_t pixel)
{
    uint16_t value = (uint16_t)pixel;
    if (((uintptr_t)dst & 1U) == 0U) {
        while (count-- != 0U) {
            __builtin_memcpy(__builtin_assume_aligned(dst, 2U), &value, sizeof(value));
            dst += sizeof(value);
        }
        return;
    }
    while (count-- != 0U) {
        __builtin_memcpy(dst, &value, sizeof(value));
        dst += sizeof(value);
    }
}

static void im_vf_osd_fill32(uint8_t *dst, uint32_t count, uint32_t pixel)
{
    if (((uintptr_t)dst & 3U) == 0U) {
        while (count-- != 0U) {
            __builtin_memcpy(__builtin_assume_aligned(dst, 4U), &pixel, sizeof(pixel));
            dst += sizeof(pixel);
        }
        return;
    }
    while (count-- != 0U) {
        __builtin_memcpy(dst, &pixel, sizeof(pixel));
        dst += sizeof(pixel);
    }
}

static bool im_vf_osd_plane_valid(const void *base, uint32_t stride,
                                 uint32_t rows)
{
    uint64_t bytes = (uint64_t)stride * rows;
    return base != NULL && bytes <= SIZE_MAX &&
        bytes <= UINTPTR_MAX - (uintptr_t)base;
}

static int im_vf_osd_prepare_surface(const im_vf_image_t *image,
                                     im_vf_osd_surface_t *surface)
{
    uint64_t bytes;
    uint32_t row_bytes;

    if (image == NULL || image->vaddr[0] == NULL ||
        image->width == 0U || image->height == 0U) {
        return IM_VF_ERR_INVALID_ARG;
    }
    memset(surface, 0, sizeof(*surface));
    surface->width = image->width;
    surface->height = image->height;
    surface->format = image->format;
    surface->plane[0] = image->vaddr[0];
    surface->clip_right = image->width;
    surface->clip_bottom = image->height;
    switch (image->format) {
    case IM_VF_FMT_GREY:
    case IM_VF_FMT_NV12:
    case IM_VF_FMT_NV21:
        surface->bpp = 1U;
        surface->fill = im_vf_osd_fill8;
        break;
    case IM_VF_FMT_RGB565:
        surface->bpp = 2U;
        surface->fill = im_vf_osd_fill16;
        break;
    case IM_VF_FMT_ARGB8888:
        surface->bpp = 4U;
        surface->fill = im_vf_osd_fill32;
        break;
    case IM_VF_FMT_YUYV:
        if (image->width & 1U)
            return IM_VF_ERR_INVALID_ARG;
        surface->bpp = 2U;
        break;
    default:
        return IM_VF_ERR_NOT_SUPPORTED;
    }
    if (image->width > UINT32_MAX / surface->bpp) {
        return IM_VF_ERR_INVALID_ARG;
    }
    row_bytes = image->width * surface->bpp;
    surface->stride[0] = image->stride[0] ? image->stride[0] : row_bytes;
    if (surface->stride[0] < row_bytes ||
        !im_vf_osd_plane_valid(surface->plane[0], surface->stride[0], image->height)) {
        return IM_VF_ERR_INVALID_ARG;
    }
    bytes = (uint64_t)surface->stride[0] * image->height;

    if (image->format == IM_VF_FMT_NV12 || image->format == IM_VF_FMT_NV21) {
        if ((image->width | image->height) & 1U) {
            return IM_VF_ERR_INVALID_ARG;
        }
        surface->stride[1] = image->stride[1] ? image->stride[1] : surface->stride[0];
        if (bytes > SIZE_MAX ||
            bytes > UINTPTR_MAX - (uintptr_t)surface->plane[0]) {
            return IM_VF_ERR_INVALID_ARG;
        }
        surface->plane[1] = image->vaddr[1] ? image->vaddr[1] :
            surface->plane[0] + (size_t)bytes;
        if (surface->stride[1] < image->width ||
            !im_vf_osd_plane_valid(surface->plane[1], surface->stride[1], image->height / 2U)) {
            return IM_VF_ERR_INVALID_ARG;
        }
        bytes += (uint64_t)surface->stride[1] * (image->height / 2U);
    }
    if (bytes > SIZE_MAX || (image->data_size != 0U && bytes > image->data_size)) {
        return IM_VF_ERR_INVALID_ARG;
    }
    return IM_VF_OK;
}

static int im_vf_osd_check_boxes(const im_vf_osd_box_t *boxes,
                                const im_vf_osd_render_item_t *items,
                                size_t count)
{
    size_t i;
    for (i = 0U; i < count; i++) {
        const im_vf_osd_box_t *box = items ? &items[i].box : &boxes[i];
        if (box->valid && ((unsigned int)box->color >= IM_VF_OSD_COLOR_COUNT ||
                           box->width <= 0 || box->height <= 0)) {
            return IM_VF_ERR_INVALID_ARG;
        }
    }
    return IM_VF_OK;
}

static bool im_vf_osd_clip(const im_vf_osd_surface_t *surface,
                           const im_vf_osd_box_t *box,
                           int origin_x, int origin_y,
                           im_vf_osd_rect_t *rect)
{
    int64_t left = (int64_t)box->x - origin_x;
    int64_t top = (int64_t)box->y - origin_y;
    int64_t right = left + box->width;
    int64_t bottom = top + box->height;
    if (!box->valid || right <= surface->clip_left || bottom <= surface->clip_top ||
        left >= surface->clip_right || top >= surface->clip_bottom) {
        return false;
    }
    rect->left = left < surface->clip_left ? surface->clip_left : (uint32_t)left;
    rect->top = top < surface->clip_top ? surface->clip_top : (uint32_t)top;
    rect->right = right > surface->clip_right ? surface->clip_right : (uint32_t)right;
    rect->bottom = bottom > surface->clip_bottom ? surface->clip_bottom : (uint32_t)bottom;
    return true;
}

static void im_vf_osd_fill_yuyv_rect(const im_vf_osd_surface_t *surface,
    const im_vf_osd_rect_t *rect, uint32_t pixel)
{
    uint8_t values[4];
    __builtin_memcpy(values, &pixel, sizeof(values));
    for (uint32_t row_index = rect->top; row_index < rect->bottom; ++row_index) {
        uint8_t *row = surface->plane[0] + (size_t)row_index * surface->stride[0];
        uint32_t left = rect->left;
        if (left & 1U) {
            row[2U * left] = values[0];
            if (left > surface->clip_left) {
                row[2U * left - 1U] = values[1];
                row[2U * left + 1U] = values[3];
            }
            ++left;
        }
        uint32_t pairs = (rect->right - left) / 2U;
        im_vf_osd_fill32(row + 2U * left, pairs, pixel);
        left += pairs * 2U;
        if (left < rect->right) {
            row[2U * left] = values[0];
            if (left + 1U < surface->clip_right) {
                row[2U * left + 1U] = values[1];
                row[2U * left + 3U] = values[3];
            }
        }
    }
}

static void im_vf_osd_fill_rect(const im_vf_osd_surface_t *surface,
                               uint8_t *base, uint32_t stride, uint8_t bpp,
                               const im_vf_osd_rect_t *rect,
                               uint32_t pixel, im_vf_osd_fill_t fill)
{
    uint32_t row;
    uint8_t *dst;
    if (rect->left >= rect->right || rect->top >= rect->bottom)
        return;
    if (surface->format == IM_VF_FMT_YUYV) {
        im_vf_osd_fill_yuyv_rect(surface, rect, pixel);
        return;
    }
    dst = base + (size_t)rect->top * stride + (size_t)rect->left * bpp;
    for (row = rect->top; row < rect->bottom; row++) {
        fill(dst, rect->right - rect->left, pixel);
        if (row + 1U < rect->bottom)
            dst += stride;
    }
}

/* Four non-overlapping strips: each border pixel is written once. */
static void im_vf_osd_fill_ring(const im_vf_osd_surface_t *surface,
                               uint8_t *base, uint32_t stride, uint8_t bpp,
                               const im_vf_osd_rect_t *outer,
                               const im_vf_osd_rect_t *inner,
                               uint32_t pixel, im_vf_osd_fill_t fill)
{
    im_vf_osd_rect_t strip;
    if (inner->left >= inner->right || inner->top >= inner->bottom) {
        im_vf_osd_fill_rect(surface, base, stride, bpp, outer, pixel, fill);
        return;
    }
    strip = *outer;
    strip.bottom = inner->top;
    im_vf_osd_fill_rect(surface, base, stride, bpp, &strip, pixel, fill);
    strip.top = inner->bottom;
    strip.bottom = outer->bottom;
    im_vf_osd_fill_rect(surface, base, stride, bpp, &strip, pixel, fill);
    strip.top = inner->top;
    strip.bottom = inner->bottom;
    strip.right = inner->left;
    im_vf_osd_fill_rect(surface, base, stride, bpp, &strip, pixel, fill);
    strip.left = inner->right;
    strip.right = outer->right;
    im_vf_osd_fill_rect(surface, base, stride, bpp, &strip, pixel, fill);
}

static void im_vf_osd_render_rect(const im_vf_osd_surface_t *surface,
                                 const im_vf_osd_rect_t *rect,
                                 uint8_t line_width,
                                 const im_vf_osd_color_value_t *color)
{
    im_vf_osd_rect_t inner;
    uint32_t width = rect->right - rect->left;
    uint32_t height = rect->bottom - rect->top;
    uint32_t thickness = line_width ? line_width : 1U;
    uint32_t pixel = color->y;
    if (thickness > 8U)
        thickness = 8U;
    if (thickness > width / 2U + width % 2U)
        thickness = width / 2U + width % 2U;
    if (thickness > height / 2U + height % 2U)
        thickness = height / 2U + height % 2U;
    inner = (im_vf_osd_rect_t){rect->left + thickness, rect->top + thickness,
        rect->right - thickness, rect->bottom - thickness};
    if (surface->format == IM_VF_FMT_RGB565)
        pixel = color->rgb565;
    else if (surface->format == IM_VF_FMT_ARGB8888)
        pixel = color->argb8888;
    else if (surface->format == IM_VF_FMT_YUYV) {
        uint8_t values[4] = {color->y, color->u, color->y, color->v};
        __builtin_memcpy(&pixel, values, sizeof(pixel));
    }
    im_vf_osd_fill_ring(surface, surface->plane[0], surface->stride[0], surface->bpp,
        rect, &inner, pixel, surface->fill);

    if (surface->plane[1] != NULL) {
        uint8_t pair[2];
        uint16_t uv_pixel;
        im_vf_osd_rect_t uv_outer = {rect->left / 2U, rect->top / 2U,
            rect->right / 2U + rect->right % 2U,
            rect->bottom / 2U + rect->bottom % 2U};
        /* Only cells wholly inside the unpainted luma interior stay intact. */
        im_vf_osd_rect_t uv_inner = {
            inner.left / 2U + inner.left % 2U,
            inner.top / 2U + inner.top % 2U,
            inner.right / 2U, inner.bottom / 2U};
        /* Update only chroma cells wholly inside the allowed clip. */
        uint32_t clip_left = (surface->clip_left + 1U) / 2U;
        uint32_t clip_top = (surface->clip_top + 1U) / 2U;
        uint32_t clip_right = surface->clip_right / 2U;
        uint32_t clip_bottom = surface->clip_bottom / 2U;
        if (uv_outer.left < clip_left) uv_outer.left = clip_left;
        if (uv_outer.top < clip_top) uv_outer.top = clip_top;
        if (uv_outer.right > clip_right) uv_outer.right = clip_right;
        if (uv_outer.bottom > clip_bottom) uv_outer.bottom = clip_bottom;
        if (uv_outer.left >= uv_outer.right || uv_outer.top >= uv_outer.bottom)
            return;
        if (uv_inner.left < uv_outer.left) uv_inner.left = uv_outer.left;
        if (uv_inner.top < uv_outer.top) uv_inner.top = uv_outer.top;
        if (uv_inner.right > uv_outer.right) uv_inner.right = uv_outer.right;
        if (uv_inner.bottom > uv_outer.bottom) uv_inner.bottom = uv_outer.bottom;
        pair[0] = surface->format == IM_VF_FMT_NV21 ? color->v : color->u;
        pair[1] = surface->format == IM_VF_FMT_NV21 ? color->u : color->v;
        memcpy(&uv_pixel, pair, sizeof(uv_pixel));
        im_vf_osd_fill_ring(surface, surface->plane[1], surface->stride[1], 2U,
            &uv_outer, &uv_inner, uv_pixel, im_vf_osd_fill16);
    }
}

static int im_vf_osd_render(im_vf_image_t *image,
                            const im_vf_osd_box_t *boxes,
                            const im_vf_osd_render_item_t *items,
                            size_t count, uint8_t line_width,
                            int origin_x, int origin_y, const im_vf_rect_t *clip_rect)
{
    im_vf_osd_surface_t surface;
    int ret;
    size_t i;
    if (image == NULL || (count != 0U && boxes == NULL && items == NULL))
        return IM_VF_ERR_INVALID_ARG;
    if (count == 0U)
        return IM_VF_OK;
    ret = im_vf_osd_prepare_surface(image, &surface);
    if (ret != IM_VF_OK)
        return ret;
    ret = im_vf_osd_check_boxes(boxes, items, count);
    if (ret != IM_VF_OK)
        return ret;
    if (clip_rect != NULL) {
        if (clip_rect->w <= 0 || clip_rect->h <= 0)
            return IM_VF_ERR_INVALID_ARG;
        int64_t left = (int64_t)clip_rect->x - origin_x;
        int64_t top = (int64_t)clip_rect->y - origin_y;
        int64_t right = left + clip_rect->w;
        int64_t bottom = top + clip_rect->h;
        if (right <= 0 || bottom <= 0 || left >= image->width || top >= image->height)
            return IM_VF_OK;
        surface.clip_left = left < 0 ? 0U : (uint32_t)left;
        surface.clip_top = top < 0 ? 0U : (uint32_t)top;
        surface.clip_right = right > image->width ? image->width : (uint32_t)right;
        surface.clip_bottom = bottom > image->height ? image->height : (uint32_t)bottom;
    }
    for (i = 0U; i < count; i++) {
        const im_vf_osd_box_t *box = items ? &items[i].box : &boxes[i];
        im_vf_osd_rect_t rect;
        if (im_vf_osd_clip(&surface, box, origin_x, origin_y, &rect)) {
            im_vf_osd_render_rect(&surface, &rect,
                items ? items[i].line_width : line_width, &g_osd_colors[box->color]);
        }
    }
    return IM_VF_OK;
}

int im_vf_osd_render_items(im_vf_image_t *image,
                           const im_vf_osd_render_item_t *items,
                           size_t item_count, int origin_x, int origin_y)
{
    return im_vf_osd_render(image, NULL, items, item_count, 0U, origin_x, origin_y, NULL);
}

int im_vf_osd_render_items_clipped(im_vf_image_t *image,
    const im_vf_osd_render_item_t *items, size_t item_count,
    int origin_x, int origin_y, const im_vf_rect_t *clip_rect)
{
    return im_vf_osd_render(image, NULL, items, item_count, 0U, origin_x, origin_y, clip_rect);
}

int im_vf_osd_draw_box(im_vf_image_t *image, const im_vf_osd_box_t *box,
                       uint8_t line_width)
{
    return im_vf_osd_render(image, box, NULL, 1U, line_width, 0, 0, NULL);
}

int im_vf_osd_draw_boxes(im_vf_image_t *image, const im_vf_osd_box_t *boxes,
                         size_t box_count, uint8_t line_width)
{
    return im_vf_osd_render(image, boxes, NULL, box_count, line_width, 0, 0, NULL);
}
