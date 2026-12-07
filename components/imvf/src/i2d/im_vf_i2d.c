#include "im_vf_i2d_internal.h"

#include "im_vf_i2d_backend.h"

#define IM_VF_I2D_MIN_WIDTH   8U
#define IM_VF_I2D_MIN_HEIGHT  8U
#define IM_VF_I2D_MAX_WIDTH   3840U
#define IM_VF_I2D_MAX_HEIGHT  2160U

static DEFINE_MUTEX(g_i2d_lock);
static bool g_i2d_initialized;
static uint32_t g_i2d_ref_count;
static void *g_i2d_context;
static const im_vf_i2d_backend_ops_t *g_i2d_ops;

static uint32_t im_vf_i2d_bytes_per_pixel(im_vf_pixel_format_t format)
{
    switch (format) {
    case IM_VF_FMT_YUYV:
    case IM_VF_FMT_RGB565:
        return 2U;
    case IM_VF_FMT_ARGB8888:
        return 4U;
    case IM_VF_FMT_NV12:
    case IM_VF_FMT_GREY:
        return 1U;
    default:
        return 0U;
    }
}

static uint32_t im_vf_i2d_format_alignment(im_vf_pixel_format_t format)
{
    switch (format) {
    case IM_VF_FMT_NV12:
    case IM_VF_FMT_GREY:
        return 8U;
    case IM_VF_FMT_YUYV:
    case IM_VF_FMT_RGB565:
        return 4U;
    case IM_VF_FMT_ARGB8888:
        return 2U;
    default:
        return 0U;
    }
}

int im_vf_i2d_check_process_params(const im_vf_image_t *src,
                                   const im_vf_image_t *dst,
                                   const im_vf_i2d_process_params_t *params)
{
    im_vf_pixel_format_t dst_format;
    uint32_t bytes_per_pixel;
    uint32_t alignment;
    uint32_t output_width;
    uint32_t output_height;

    if (src == NULL || dst == NULL || params == NULL ||
        src->vaddr[0] == NULL || dst->vaddr[0] == NULL) {
        return IM_VF_ERR_INVALID_ARG;
    }
    if (src->width < IM_VF_I2D_MIN_WIDTH ||
        src->width > IM_VF_I2D_MAX_WIDTH ||
        src->height < IM_VF_I2D_MIN_HEIGHT ||
        src->height > IM_VF_I2D_MAX_HEIGHT) {
        return IM_VF_ERR_INVALID_ARG;
    }

    bytes_per_pixel = im_vf_i2d_bytes_per_pixel(src->format);
    alignment = im_vf_i2d_format_alignment(src->format);
    if (bytes_per_pixel == 0U || alignment == 0U) {
        return IM_VF_ERR_NOT_SUPPORTED;
    }
    if ((src->width % alignment) != 0U ||
        (src->height % alignment) != 0U) {
        return IM_VF_ERR_INVALID_ARG;
    }

    dst_format = params->dst_format == IM_VF_FMT_INVALID ?
                 src->format : params->dst_format;
    if (dst_format != src->format || dst->format != dst_format) {
        return IM_VF_ERR_NOT_SUPPORTED;
    }

    switch (params->rotation) {
    case IM_VF_ROT_0:
    case IM_VF_ROT_180:
        output_width = src->width;
        output_height = src->height;
        break;
    case IM_VF_ROT_90:
    case IM_VF_ROT_270:
        output_width = src->height;
        output_height = src->width;
        break;
    default:
        return IM_VF_ERR_INVALID_ARG;
    }

    if (dst->width != output_width || dst->height != output_height ||
        src->stride[0] < src->width * bytes_per_pixel ||
        dst->stride[0] < output_width * bytes_per_pixel) {
        return IM_VF_ERR_INVALID_ARG;
    }

    if (src->format == IM_VF_FMT_NV12 &&
        (src->vaddr[1] == NULL || dst->vaddr[1] == NULL ||
         src->stride[1] < src->width ||
         dst->stride[1] < output_width)) {
        return IM_VF_ERR_INVALID_ARG;
    }
    return IM_VF_OK;
}

int im_vf_i2d_init(void)
{
    int status;

    os_mutex_lock(&g_i2d_lock);

    if (g_i2d_initialized) {
        if (g_i2d_ref_count == UINT32_MAX) {
            os_mutex_unlock(&g_i2d_lock);
            return IM_VF_ERR_BUSY;
        }
        g_i2d_ref_count++;
        os_mutex_unlock(&g_i2d_lock);
        return IM_VF_OK;
    }

    g_i2d_ops = im_vf_i2d_backend_get_ops();
    if (g_i2d_ops == NULL || g_i2d_ops->init == NULL ||
        g_i2d_ops->process == NULL || g_i2d_ops->deinit == NULL) {
        g_i2d_ops = NULL;
        os_mutex_unlock(&g_i2d_lock);
        return IM_VF_ERR_BAD_STATE;
    }

    g_i2d_context = NULL;
    status = g_i2d_ops->init(&g_i2d_context);
    if (status == IM_VF_OK) {
        g_i2d_initialized = true;
        g_i2d_ref_count = 1U;
    } else {
        g_i2d_ops = NULL;
        g_i2d_context = NULL;
    }

    os_mutex_unlock(&g_i2d_lock);
    return status;
}

int im_vf_i2d_deinit(void)
{
    int status;

    os_mutex_lock(&g_i2d_lock);

    if (!g_i2d_initialized) {
        os_mutex_unlock(&g_i2d_lock);
        return IM_VF_OK;
    }
    if (g_i2d_ref_count == 0U) {
        os_mutex_unlock(&g_i2d_lock);
        return IM_VF_ERR_BAD_STATE;
    }
    if (g_i2d_ref_count > 1U) {
        g_i2d_ref_count--;
        os_mutex_unlock(&g_i2d_lock);
        return IM_VF_OK;
    }

    status = g_i2d_ops->deinit(g_i2d_context);
    if (status == IM_VF_OK) {
        g_i2d_initialized = false;
        g_i2d_ref_count = 0U;
        g_i2d_context = NULL;
        g_i2d_ops = NULL;
    }

    os_mutex_unlock(&g_i2d_lock);
    return status;
}

int im_vf_i2d_process(const im_vf_image_t *src, im_vf_image_t *dst,
                      const im_vf_i2d_process_params_t *params)
{
    int status;

    status = im_vf_i2d_check_process_params(src, dst, params);
    if (status != IM_VF_OK) {
        IM_LOGE("im_vf i2d: invalid process parameters ret=%d", status);
        return status;
    }

    os_mutex_lock(&g_i2d_lock);
    if (!g_i2d_initialized || g_i2d_ops == NULL) {
        os_mutex_unlock(&g_i2d_lock);
        IM_LOGE("im_vf i2d: process before init");
        return IM_VF_ERR_BAD_STATE;
    }

    status = g_i2d_ops->process(g_i2d_context, src, dst, params);
    os_mutex_unlock(&g_i2d_lock);
    return status;
}
