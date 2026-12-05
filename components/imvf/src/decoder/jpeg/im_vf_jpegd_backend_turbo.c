#include "turbojpeg.h"
#include "im_vf_jpegd_backend.h"
#include "im_log.h"
#include <limits.h>
#include <malloc.h>
#include <stdlib.h>
#include <string.h>

#define JZ_JPEG_BUF_ALIGN 256U

typedef struct {
    int width;
    int height;
    int subsamp;
    int colorspace;
    size_t jpeg_size;
    size_t yuv_size;
} im_vf_jpegd_turbo_meta_t;

typedef struct {
    tjhandle tj;
    unsigned char *jpeg_buf;
    size_t jpeg_cap;
    unsigned char *workspace;
    size_t workspace_cap;
    im_vf_jpegd_turbo_meta_t meta;
} im_vf_jpegd_turbo_t;

/* Average when reducing chroma; replicate the nearest sample when enlarging. */
static void yuv_to_output(const unsigned char *src, unsigned char *dst,
                       int width, int height, int subsamp,
                       im_vf_pixel_format_t format)
{
    int src_hstep = subsamp == TJSAMP_444 ? 1 : 2;
    int src_vstep = subsamp == TJSAMP_420 ? 2 : 1;
    int dst_hstep = 2;
    int dst_vstep = (format == IM_VF_FMT_NV12 || format == IM_VF_FMT_NV21 ||
                    format == IM_VF_FMT_I420) ? 2 : 1;
    int vu = format == IM_VF_FMT_NV21;
    int src_stride = width / src_hstep;
    int uv_width = width / dst_hstep;
    int uv_height = height / dst_vstep;
    int samples_x = dst_hstep > src_hstep ? dst_hstep / src_hstep : 1;
    int samples_y = dst_vstep > src_vstep ? dst_vstep / src_vstep : 1;
    size_t y_size = (size_t)width * height;
    const unsigned char *u = src + y_size;
    const unsigned char *v = u + y_size / (src_hstep * src_vstep);
    unsigned char *uv = dst + y_size;

    if (format != IM_VF_FMT_YUYV) {
        memcpy(dst, src, y_size);
    }
    for (int y = 0; y < uv_height; y++) {
        for (int x = 0; x < uv_width; x++) {
            int sx = x * dst_hstep / src_hstep;
            int sy = y * dst_vstep / src_vstep;
            int sum_u = 0, sum_v = 0;
            int offset = (y * uv_width + x) * 2;

            for (int j = 0; j < samples_y; j++) {
                for (int i = 0; i < samples_x; i++) {
                    int index = (sy + j) * src_stride + sx + i;
                    sum_u += u[index];
                    sum_v += v[index];
                }
            }
            unsigned char value_u = sum_u / (samples_x * samples_y);
            unsigned char value_v = sum_v / (samples_x * samples_y);

            if (format == IM_VF_FMT_I420) {
                uv[offset / 2] = value_u;
                uv[y_size / 4U + offset / 2] = value_v;
            } else if (format == IM_VF_FMT_YUYV) {
                int y_offset = y * width + x * 2;
                unsigned char *pair = dst + y_offset * 2;

                pair[0] = src[y_offset];
                pair[1] = value_u;
                pair[2] = src[y_offset + 1];
                pair[3] = value_v;
            } else {
                uv[offset + vu] = value_u;
                uv[offset + 1 - vu] = value_v;
            }
        }
    }
}

static void rgb_to_rgb565(const unsigned char *src, unsigned char *dst,
                           size_t pixels)
{
    uint16_t *packed = (uint16_t *)dst;

    for (size_t i = 0; i < pixels; i++) {
        packed[i] = ((uint16_t)(src[0] >> 3) << 11) |
                    ((uint16_t)(src[1] >> 2) << 5) | (src[2] >> 3);
        src += 3;
    }
}

static int turbo_ensure_capacity(unsigned char **buf, size_t *capacity,
                                  size_t need)
{
    size_t aligned;

    if (need == 0 || need > SIZE_MAX - (JZ_JPEG_BUF_ALIGN - 1U)) {
        return IM_VF_ERR_INVALID_ARG;
    }
    aligned = (need + JZ_JPEG_BUF_ALIGN - 1U) & ~((size_t)JZ_JPEG_BUF_ALIGN - 1U);
    if (*buf && *capacity >= aligned) {
        return IM_VF_OK;
    }

    free(*buf);
    *buf = NULL;
    *capacity = 0;
    *buf = (unsigned char *)memalign(JZ_JPEG_BUF_ALIGN, aligned);
    if (!*buf) {
        IM_LOGE("im_vf jpegd: buffer alloc failed bytes=%lu", (unsigned long)aligned);
        return IM_VF_ERR_NO_MEMORY;
    }
    *capacity = aligned;
    return IM_VF_OK;
}

static int turbo_init(void **decoder_handle)
{
    im_vf_jpegd_turbo_t *decoder;

    if (!decoder_handle) {
        return IM_VF_ERR_INVALID_ARG;
    }
    *decoder_handle = NULL;
    decoder = (im_vf_jpegd_turbo_t *)calloc(1, sizeof(*decoder));
    if (!decoder) {
        IM_LOGE("im_vf jpegd: decoder alloc failed");
        return IM_VF_ERR_NO_MEMORY;
    }
    decoder->tj = tjInitDecompress();
    if (!decoder->tj) {
        IM_LOGE("im_vf jpegd: decoder init failed: %s", tjGetErrorStr());
        free(decoder);
        return IM_VF_ERR_DRIVER;
    }
    *decoder_handle = decoder;
    return IM_VF_OK;
}

static void turbo_reset_decoder(im_vf_jpegd_turbo_t *decoder)
{
    if (decoder->tj) {
        tjDestroy(decoder->tj);
        decoder->tj = NULL;
    }
    memset(&decoder->meta, 0, sizeof(decoder->meta));
}

static void turbo_deinit(void *decoder_handle)
{
    im_vf_jpegd_turbo_t *decoder = (im_vf_jpegd_turbo_t *)decoder_handle;

    if (!decoder) {
        return;
    }
    free(decoder->jpeg_buf);
    free(decoder->workspace);
    turbo_reset_decoder(decoder);
    free(decoder);
}

static int turbo_read_info(im_vf_jpegd_turbo_t *decoder,
                            const void *jpeg, size_t size,
                            im_vf_pixel_format_t format, im_vf_jpegd_info_t *info)
{
    int width, height, subsamp, colorspace;
    uint64_t pixels, output_size;
    int ret;

    if (decoder) {
        memset(&decoder->meta, 0, sizeof(decoder->meta));
    }
    if (!decoder || !jpeg || !info || size == 0 ||
        size > IM_VF_CFG_JPEGD_MAX_INPUT_SIZE || size > ULONG_MAX) {
        return IM_VF_ERR_INVALID_ARG;
    }
    memset(info, 0, sizeof(*info));
    if (!decoder->tj) {
        decoder->tj = tjInitDecompress();
        if (!decoder->tj) {
            IM_LOGE("im_vf jpegd: decoder reinit failed: %s", tjGetErrorStr());
            return IM_VF_ERR_DRIVER;
        }
    }
    ret = turbo_ensure_capacity(&decoder->jpeg_buf, &decoder->jpeg_cap, size);
    if (ret != IM_VF_OK) {
        return ret;
    }
    memcpy(decoder->jpeg_buf, jpeg, size);
    if (tjDecompressHeader3(decoder->tj, decoder->jpeg_buf, (unsigned long)size,
                             &width, &height, &subsamp, &colorspace) != 0 ||
        width <= 0 || height <= 0) {
        IM_LOGE("im_vf jpegd: header parse failed: %s", tjGetErrorStr2(decoder->tj));
        /* Header errors can leave TurboJPEG 2.0.4 in an unfinished state. */
        turbo_reset_decoder(decoder);
        return IM_VF_ERR_DRIVER;
    }
    decoder->meta.width = width;
    decoder->meta.height = height;
    decoder->meta.subsamp = subsamp;
    decoder->meta.colorspace = colorspace;
    decoder->meta.jpeg_size = size;
    info->width = (uint32_t)width;
    info->height = (uint32_t)height;
    info->format = format;
    pixels = (uint64_t)width * height;
    switch (format) {
    case IM_VF_FMT_NV12:
    case IM_VF_FMT_NV21:
    case IM_VF_FMT_I420:
        output_size = pixels * 3U / 2U;
        break;
    case IM_VF_FMT_YUYV:
    case IM_VF_FMT_RGB565:
        output_size = pixels * 2U;
        break;
    case IM_VF_FMT_RGB888:
        output_size = pixels * 3U;
        break;
    case IM_VF_FMT_ARGB8888:
        output_size = pixels * 4U;
        break;
    default:
        return IM_VF_ERR_NOT_SUPPORTED;
    }
    if ((uint32_t)width <= IM_VF_CFG_JPEGD_MAX_WIDTH &&
        (uint32_t)height <= IM_VF_CFG_JPEGD_MAX_HEIGHT &&
        !(width & 1) && !(height & 1) &&
        pixels <= IM_VF_CFG_JPEGD_MAX_PIXELS &&
        output_size <= UINT32_MAX && colorspace == TJCS_YCbCr &&
        (subsamp == TJSAMP_420 || subsamp == TJSAMP_422 || subsamp == TJSAMP_444)) {
        info->output_size = (size_t)output_size;
        info->alignment = JZ_JPEG_BUF_ALIGN;
    }
    return IM_VF_OK;
}

static int turbo_get_info(void *decoder_handle, const void *jpeg, size_t size,
                           im_vf_pixel_format_t format, im_vf_jpegd_info_t *info)
{
    return turbo_read_info((im_vf_jpegd_turbo_t *)decoder_handle,
                           jpeg, size, format, info);
}

static int turbo_decode(void *decoder_handle, const void *jpeg, size_t jpeg_size,
                         im_vf_image_t *image, size_t capacity)
{
    im_vf_jpegd_turbo_t *decoder = (im_vf_jpegd_turbo_t *)decoder_handle;
    im_vf_jpegd_turbo_meta_t *meta;
    im_vf_jpegd_info_t info;
    unsigned long yuv_size;
    unsigned char *dst;
    int ret;

    if (!decoder || !image || !image->vaddr[0] || capacity == 0) {
        return IM_VF_ERR_INVALID_ARG;
    }
    dst = image->vaddr[0];
    ret = turbo_read_info(decoder, jpeg, jpeg_size, image->format, &info);
    if (ret != IM_VF_OK) {
        return ret;
    }
    if (info.output_size == 0 || info.alignment == 0) {
        return IM_VF_ERR_NOT_SUPPORTED;
    }
    if (((uintptr_t)dst & (info.alignment - 1U)) != 0U) {
        return IM_VF_ERR_INVALID_ARG;
    }
    if (capacity < info.output_size) {
        IM_LOGE("im_vf jpegd: output capacity too small capacity=%lu required=%lu",
                (unsigned long)capacity, (unsigned long)info.output_size);
        return IM_VF_ERR_NO_MEMORY;
    }
    meta = &decoder->meta;
    if (info.format == IM_VF_FMT_RGB888 || info.format == IM_VF_FMT_RGB565 ||
        info.format == IM_VF_FMT_ARGB8888) {
        unsigned char *rgb_dst = dst;
        int pixel_format = TJPF_RGB;
        int pixel_size = 3;

        if (info.format == IM_VF_FMT_ARGB8888) {
            const uint32_t endian_test = 1U;

            /* Native 0xAARRGGBB words; TurboJPEG fills alpha with 0xFF. */
            pixel_format = *(const unsigned char *)&endian_test ? TJPF_BGRA : TJPF_ARGB;
            pixel_size = 4;
        } else if (info.format == IM_VF_FMT_RGB565) {
            ret = turbo_ensure_capacity(&decoder->workspace, &decoder->workspace_cap,
                                        (size_t)meta->width * meta->height * 3U);
            if (ret != IM_VF_OK) {
                return ret;
            }
            rgb_dst = decoder->workspace;
        }
        if (tjDecompress2(decoder->tj, decoder->jpeg_buf,
                           (unsigned long)meta->jpeg_size, rgb_dst, meta->width,
                           meta->width * pixel_size, meta->height,
                           pixel_format, TJFLAG_FASTDCT) != 0) {
            IM_LOGE("im_vf jpegd: RGB decode failed: %s", tjGetErrorStr2(decoder->tj));
            turbo_reset_decoder(decoder);
            return IM_VF_ERR_DRIVER;
        }
        if (info.format == IM_VF_FMT_RGB565) {
            rgb_to_rgb565(rgb_dst, dst, (size_t)meta->width * meta->height);
        }
    } else {
        yuv_size = tjBufSizeYUV2(meta->width, 1, meta->height, meta->subsamp);
        if (yuv_size == 0 || yuv_size == (unsigned long)-1 ||
            (unsigned long)(size_t)yuv_size != yuv_size) {
            return IM_VF_ERR_DRIVER;
        }
        meta->yuv_size = (size_t)yuv_size;
        /* The workspace holds intermediate YUV or RGB565's RGB input. */
        ret = turbo_ensure_capacity(&decoder->workspace, &decoder->workspace_cap,
                                    meta->yuv_size);
        if (ret != IM_VF_OK) {
            return ret;
        }
        if (tjDecompressToYUV2(decoder->tj, decoder->jpeg_buf,
                               (unsigned long)meta->jpeg_size, decoder->workspace,
                               meta->width, 1, meta->height, TJFLAG_FASTDCT) != 0) {
            IM_LOGE("im_vf jpegd: YUV decode failed: %s", tjGetErrorStr2(decoder->tj));
            turbo_reset_decoder(decoder);
            return IM_VF_ERR_DRIVER;
        }
        yuv_to_output(decoder->workspace, dst, meta->width, meta->height,
                   meta->subsamp, info.format);
    }

    image->width = info.width;
    image->height = info.height;
    image->format = info.format;
    image->data_size = (uint32_t)info.output_size;
    memset(image->stride, 0, sizeof(image->stride));
    image->vaddr[1] = NULL;
    image->vaddr[2] = NULL;
    switch (info.format) {
    case IM_VF_FMT_YUYV:
    case IM_VF_FMT_RGB565:
        image->stride[0] = info.width * 2U;
        break;
    case IM_VF_FMT_RGB888:
        image->stride[0] = info.width * 3U;
        break;
    case IM_VF_FMT_ARGB8888:
        image->stride[0] = info.width * 4U;
        break;
    case IM_VF_FMT_I420:
        image->stride[0] = info.width;
        image->stride[1] = image->stride[2] = info.width / 2U;
        image->vaddr[1] = dst + (size_t)info.width * info.height;
        image->vaddr[2] = (unsigned char *)image->vaddr[1] +
                          (size_t)info.width * info.height / 4U;
        break;
    default:
        image->stride[0] = info.width;
        image->stride[1] = info.width;
        image->vaddr[1] = dst + (size_t)info.width * info.height;
        break;
    }
    return IM_VF_OK;
}

static const im_vf_jpegd_backend_ops_t g_turbo_backend_ops = {
    .init = turbo_init,
    .get_info = turbo_get_info,
    .decode = turbo_decode,
    .deinit = turbo_deinit,
};

const im_vf_jpegd_backend_ops_t *im_vf_jpegd_backend_get_ops(void)
{
    return &g_turbo_backend_ops;
}
