#include "im_vf_scaler_internal.h"

#include "im_vf_scaler_backend.h"

#define IM_VF_SCALER_MIN_WIDTH   8U
#define IM_VF_SCALER_MIN_HEIGHT  8U
#define IM_VF_SCALER_MAX_WIDTH   1920U
#define IM_VF_SCALER_MAX_HEIGHT  1440U

static DEFINE_MUTEX(g_scaler_lock);
static bool g_scaler_initialized;
static uint32_t g_scaler_ref_count;
static void *g_scaler_context;
static const im_vf_scaler_backend_ops_t *g_scaler_ops;

static uint32_t im_vf_scaler_bytes_per_pixel(im_vf_pixel_format_t format)
{
    switch (format) {
    case IM_VF_FMT_YUYV:
        return 2U;
    case IM_VF_FMT_GREY:
    case IM_VF_FMT_NV12:
        return 1U;
    default:
        return 0U;
    }
}

uint32_t im_vf_scaler_required_stride(im_vf_pixel_format_t format,
                                      uint16_t width)
{
    uint32_t bytes_per_pixel = im_vf_scaler_bytes_per_pixel(format);

    if (bytes_per_pixel == 0U) {
        return 0U;
    }
    return IM_VF_ALIGN_UP((uint32_t)width, 8U) * bytes_per_pixel;
}

static int im_vf_scaler_check_dimensions(const im_vf_image_t *frame)
{
    if (frame->width < IM_VF_SCALER_MIN_WIDTH ||
        frame->width > IM_VF_SCALER_MAX_WIDTH ||
        frame->height < IM_VF_SCALER_MIN_HEIGHT ||
        frame->height > IM_VF_SCALER_MAX_HEIGHT) {
        return IM_VF_ERR_INVALID_ARG;
    }
    return IM_VF_OK;
}

int im_vf_scaler_check_process_params(const im_vf_image_t *src,
                                      const im_vf_image_t *dst)
{
    uint32_t src_stride;
    uint32_t dst_stride;

    if (src == NULL || dst == NULL || src->vaddr[0] == NULL ||
        dst->vaddr[0] == NULL) {
        return IM_VF_ERR_INVALID_ARG;
    }
    if (src->format != dst->format) {
        return IM_VF_ERR_NOT_SUPPORTED;
    }
    if (im_vf_scaler_check_dimensions(src) != IM_VF_OK ||
        im_vf_scaler_check_dimensions(dst) != IM_VF_OK) {
        return IM_VF_ERR_INVALID_ARG;
    }

    src_stride = im_vf_scaler_required_stride(src->format, src->width);
    dst_stride = im_vf_scaler_required_stride(dst->format, dst->width);
    if (src_stride == 0U || dst_stride == 0U) {
        return IM_VF_ERR_NOT_SUPPORTED;
    }
    if (src->stride[0] != src_stride || dst->stride[0] != dst_stride ||
        (((uintptr_t)src->vaddr[0] & 7U) != 0U) ||
        (((uintptr_t)dst->vaddr[0] & 7U) != 0U)) {
        return IM_VF_ERR_INVALID_ARG;
    }

    if (src->format == IM_VF_FMT_NV12) {
        if (dst->height < 32U) {
            return IM_VF_ERR_INVALID_ARG;
        }
        if (src->vaddr[1] == NULL || dst->vaddr[1] == NULL ||
            src->stride[1] != IM_VF_ALIGN_UP(src->width, 8U) ||
            dst->stride[1] != IM_VF_ALIGN_UP(dst->width, 8U) ||
            (((uintptr_t)src->vaddr[1] & 7U) != 0U) ||
            (((uintptr_t)dst->vaddr[1] & 7U) != 0U)) {
            return IM_VF_ERR_INVALID_ARG;
        }
    } else if (dst->height < 16U) {
        return IM_VF_ERR_INVALID_ARG;
    }

    return IM_VF_OK;
}

int im_vf_scaler_init(void)
{
    int status;

    os_mutex_lock(&g_scaler_lock);
    if (g_scaler_initialized) {
        if (g_scaler_ref_count == UINT32_MAX) {
            os_mutex_unlock(&g_scaler_lock);
            return IM_VF_ERR_BUSY;
        }
        g_scaler_ref_count++;
        os_mutex_unlock(&g_scaler_lock);
        return IM_VF_OK;
    }

    g_scaler_ops = im_vf_scaler_backend_get_ops();
    if (g_scaler_ops == NULL || g_scaler_ops->init == NULL ||
        g_scaler_ops->process == NULL || g_scaler_ops->deinit == NULL) {
        g_scaler_ops = NULL;
        os_mutex_unlock(&g_scaler_lock);
        return IM_VF_ERR_BAD_STATE;
    }

    g_scaler_context = NULL;
    status = g_scaler_ops->init(&g_scaler_context);
    if (status == IM_VF_OK) {
        g_scaler_initialized = true;
        g_scaler_ref_count = 1U;
    } else {
        g_scaler_ops = NULL;
        g_scaler_context = NULL;
    }

    os_mutex_unlock(&g_scaler_lock);
    return status;
}

int im_vf_scaler_deinit(void)
{
    int status;

    os_mutex_lock(&g_scaler_lock);
    if (!g_scaler_initialized) {
        os_mutex_unlock(&g_scaler_lock);
        return IM_VF_OK;
    }
    if (g_scaler_ref_count == 0U) {
        os_mutex_unlock(&g_scaler_lock);
        return IM_VF_ERR_BAD_STATE;
    }
    if (g_scaler_ref_count > 1U) {
        g_scaler_ref_count--;
        os_mutex_unlock(&g_scaler_lock);
        return IM_VF_OK;
    }

    status = g_scaler_ops->deinit(g_scaler_context);
    if (status == IM_VF_OK) {
        g_scaler_initialized = false;
        g_scaler_ref_count = 0U;
        g_scaler_context = NULL;
        g_scaler_ops = NULL;
    }

    os_mutex_unlock(&g_scaler_lock);
    return status;
}

int im_vf_scaler_process(const im_vf_image_t *src, im_vf_image_t *dst)
{
    int status;

    status = im_vf_scaler_check_process_params(src, dst);
    if (status != IM_VF_OK) {
        IM_LOGE("im_vf scaler: invalid process parameters ret=%d", status);
        return status;
    }

    os_mutex_lock(&g_scaler_lock);
    if (!g_scaler_initialized || g_scaler_ops == NULL) {
        os_mutex_unlock(&g_scaler_lock);
        IM_LOGE("im_vf scaler: process before init");
        return IM_VF_ERR_BAD_STATE;
    }

    status = g_scaler_ops->process(g_scaler_context, src, dst);
    os_mutex_unlock(&g_scaler_lock);
    return status;
}
