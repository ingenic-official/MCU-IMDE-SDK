#include "lib/im_fillcpy.h"

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "im_cache.h"
#include "im_utils.h"

typedef struct {
    uint32_t compact_stride;
    uint32_t padded_stride;
    uint32_t padded_height;
    uint32_t fill_pixels;
    uint32_t pixel_size;
    size_t padded_size;
} im_fillcpy_layout_t;

static bool im_fillcpy_addr_is_aligned(const void *addr)
{
    return ((uintptr_t)addr & (IM_FILLCPY_ADDR_ALIGN - 1U)) == 0U;
}

static error_code_t im_fillcpy_get_layout(uint32_t width,
                                          uint32_t height,
                                          im_fillcpy_format_t format,
                                          im_fillcpy_layout_t *layout)
{
    uint32_t stride_align_pixels;
    uint32_t height_align_pixels;
    uint64_t compact_stride;
    uint64_t padded_stride;
    uint64_t padded_width;
    uint64_t padded_height;
    uint64_t line_count;
    uint64_t padded_size;

    if (layout == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    if ((width == 0U) || (height == 0U)) {
        return IM_ERR_INVALID_PARAM;
    }

    switch (format) {
    case IM_FILLCPY_FORMAT_Y:
        stride_align_pixels = 8U;
        height_align_pixels = 8U;
        layout->pixel_size = 1U;
        break;
    case IM_FILLCPY_FORMAT_BAYER:
        stride_align_pixels = 16U;
        height_align_pixels = 16U;
        layout->pixel_size = 1U;
        break;
    case IM_FILLCPY_FORMAT_NV12:
        if (((width & 1U) != 0U) || ((height & 1U) != 0U)) {
            return IM_ERR_INVALID_PARAM;
        }
        stride_align_pixels = 16U;
        height_align_pixels = 16U;
        layout->pixel_size = 1U;
        break;
    case IM_FILLCPY_FORMAT_YUYV:
        if ((width & 1U) != 0U) {
            return IM_ERR_INVALID_PARAM;
        }
        stride_align_pixels = 16U;
        height_align_pixels = 8U;
        layout->pixel_size = 2U;
        break;
    default:
        return IM_ERR_UNSUPPORTED;
    }

    padded_width = IM_ALIGN_UP((uint64_t)width, stride_align_pixels);
    padded_height = IM_ALIGN_UP((uint64_t)height, height_align_pixels);
    compact_stride = (uint64_t)width * layout->pixel_size;
    padded_stride = padded_width * layout->pixel_size;

    line_count = padded_height;
    if (format == IM_FILLCPY_FORMAT_NV12) {
        line_count += padded_height / 2U;
    }

    if (padded_stride > (UINT64_MAX / line_count)) {
        return IM_ERR_INVALID_PARAM;
    }

    padded_size = padded_stride * line_count;

    if ((compact_stride > UINT32_MAX) ||
        (padded_stride > UINT32_MAX) ||
        (padded_size > (uint64_t)SIZE_MAX)) {
        return IM_ERR_INVALID_PARAM;
    }

    layout->compact_stride = (uint32_t)compact_stride;
    layout->padded_stride = (uint32_t)padded_stride;
    layout->padded_height = (uint32_t)padded_height;
    layout->fill_pixels = (uint32_t)(
        (padded_stride - compact_stride) / layout->pixel_size);
    layout->padded_size = (size_t)padded_size;

    return IM_OK;
}

static void im_fillcpy_copy_lines(uint8_t *dst,
                                  const uint8_t *src,
                                  uint32_t valid_lines,
                                  const im_fillcpy_layout_t *layout)
{
    uint32_t line;

    for (line = 0U; line < valid_lines; line++) {
        uint32_t pixel;
        const uint8_t *edge_pixel;
        uint8_t *padding;

        (void)memcpy(dst, src, layout->compact_stride);

        edge_pixel = src + layout->compact_stride - layout->pixel_size;
        padding = dst + layout->compact_stride;
        for (pixel = 0U; pixel < layout->fill_pixels; pixel++) {
            (void)memcpy(padding + (pixel * layout->pixel_size),
                         edge_pixel,
                         layout->pixel_size);
        }

        src += layout->compact_stride;
        dst += layout->padded_stride;
    }

    for (; line < layout->padded_height; line++) {
        (void)memcpy(dst, dst - layout->padded_stride, layout->padded_stride);
        dst += layout->padded_stride;
    }
}

static void im_packcpy_copy_lines(uint8_t *dst,
                                  const uint8_t *src,
                                  uint32_t valid_lines,
                                  const im_fillcpy_layout_t *layout)
{
    uint32_t line;

    for (line = 0U; line < valid_lines; line++) {
        (void)memcpy(dst, src, layout->compact_stride);
        src += layout->padded_stride;
        dst += layout->compact_stride;
    }
}

error_code_t im_fillcpy_get_padded_size(uint32_t width,
                                        uint32_t height,
                                        im_fillcpy_format_t format,
                                        size_t *padded_size_out)
{
    error_code_t ret;
    im_fillcpy_layout_t layout;

    if (padded_size_out == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    ret = im_fillcpy_get_layout(width, height, format, &layout);
    if (ret != IM_OK) {
        return ret;
    }

    *padded_size_out = layout.padded_size;
    return IM_OK;
}

error_code_t im_fillcpy(uint32_t width,
                        uint32_t height,
                        im_fillcpy_format_t format,
                        const void *src_addr,
                        void *dst_addr)
{
    error_code_t ret;
    im_fillcpy_layout_t layout;
    uint8_t *dst = (uint8_t *)dst_addr;
    const uint8_t *src = (const uint8_t *)src_addr;

    if ((src_addr == NULL) || (dst_addr == NULL) ||
        !im_fillcpy_addr_is_aligned(dst_addr)) {
        return IM_ERR_INVALID_PARAM;
    }

    ret = im_fillcpy_get_layout(width, height, format, &layout);
    if (ret != IM_OK) {
        return ret;
    }

    switch (format) {
    case IM_FILLCPY_FORMAT_Y:
    case IM_FILLCPY_FORMAT_BAYER:
    case IM_FILLCPY_FORMAT_YUYV:
        im_fillcpy_copy_lines(dst, src, height, &layout);
        break;
    case IM_FILLCPY_FORMAT_NV12:
    {
        const uint8_t *src_uv;
        uint8_t *dst_uv;
        im_fillcpy_layout_t uv_layout = layout;

        im_fillcpy_copy_lines(dst, src, height, &layout);

        src_uv = src + ((size_t)layout.compact_stride * height);
        dst_uv = dst + ((size_t)layout.padded_stride * layout.padded_height);
        uv_layout.pixel_size = 2U;
        uv_layout.fill_pixels = layout.fill_pixels / 2U;
        uv_layout.padded_height = layout.padded_height / 2U;
        im_fillcpy_copy_lines(dst_uv, src_uv, height / 2U, &uv_layout);
        break;
    }
    default:
        return IM_ERR_UNSUPPORTED;
    }

    sys_cache_data_clean_by_addr(dst, layout.padded_size);
    return IM_OK;
}

error_code_t im_packcpy(uint32_t width,
                        uint32_t height,
                        im_fillcpy_format_t format,
                        const void *src_addr,
                        void *dst_addr)
{
    error_code_t ret;
    im_fillcpy_layout_t layout;
    const uint8_t *src = (const uint8_t *)src_addr;
    uint8_t *dst = (uint8_t *)dst_addr;

    if ((src_addr == NULL) || (dst_addr == NULL) ||
        !im_fillcpy_addr_is_aligned(src_addr)) {
        return IM_ERR_INVALID_PARAM;
    }

    ret = im_fillcpy_get_layout(width, height, format, &layout);
    if (ret != IM_OK) {
        return ret;
    }

    switch (format) {
    case IM_FILLCPY_FORMAT_Y:
    case IM_FILLCPY_FORMAT_BAYER:
    case IM_FILLCPY_FORMAT_YUYV:
        im_packcpy_copy_lines(dst, src, height, &layout);
        break;
    case IM_FILLCPY_FORMAT_NV12:
    {
        const uint8_t *src_uv;
        uint8_t *dst_uv;

        im_packcpy_copy_lines(dst, src, height, &layout);

        src_uv = src + ((size_t)layout.padded_stride * layout.padded_height);
        dst_uv = dst + ((size_t)layout.compact_stride * height);
        im_packcpy_copy_lines(dst_uv, src_uv, height / 2U, &layout);
        break;
    }
    default:
        return IM_ERR_UNSUPPORTED;
    }

    return IM_OK;
}
