#include "im_vf_scaler_backend.h"

#include <string.h>

#include "im_mscaler.h"
#include "im_vf_config.h"
#include "scaler/im_vf_scaler_internal.h"

typedef struct {
    uint32_t timeout_ms;
} im_vf_scaler_backend_context_t;

static im_vf_scaler_backend_context_t g_im_vf_scaler_backend_context;

static int im_vf_scaler_error_map(error_code_t sdk_status)
{
    switch (sdk_status) {
    case IM_OK:
        return IM_VF_OK;
    case IM_ERR_INVALID_PARAM:
        return IM_VF_ERR_INVALID_ARG;
    case IM_ERR_NO_MEMORY:
        return IM_VF_ERR_NO_MEMORY;
    case IM_ERR_BUSY:
    case IM_ERR_ALREADY_EXISTS:
    case IM_ERR_ALREADY_REGISTERED:
        return IM_VF_ERR_BUSY;
    case IM_ERR_NOT_FOUND:
    case IM_ERR_NO_DEVICE:
        return IM_VF_ERR_NOT_FOUND;
    case IM_ERR_UNSUPPORTED:
        return IM_VF_ERR_NOT_SUPPORTED;
    case IM_ERR_NOT_READY:
    case IM_ERR_INVALID_STATE:
        return IM_VF_ERR_BAD_STATE;
    case IM_ERR_TIMEOUT:
        return IM_VF_ERR_TIMEOUT;
    default:
        return IM_VF_ERR_DRIVER;
    }
}

static int im_vf_scaler_format_map(im_vf_pixel_format_t format,
                                   hal_mscaler_format_t *mapped)
{
    if (mapped == NULL) {
        return IM_VF_ERR_INVALID_ARG;
    }

    switch (format) {
    case IM_VF_FMT_GREY:
        *mapped = HAL_MSCALER_FORMAT_Y;
        return IM_VF_OK;
    case IM_VF_FMT_NV12:
        *mapped = HAL_MSCALER_FORMAT_NV12;
        return IM_VF_OK;
    case IM_VF_FMT_YUYV:
        *mapped = HAL_MSCALER_FORMAT_YUYV;
        return IM_VF_OK;
    default:
        return IM_VF_ERR_NOT_SUPPORTED;
    }
}

static int im_vf_scaler_backend_init(void **context_out)
{
    error_code_t sdk_status;

    if (context_out == NULL) {
        return IM_VF_ERR_INVALID_ARG;
    }
    memset(&g_im_vf_scaler_backend_context, 0,
           sizeof(g_im_vf_scaler_backend_context));
    g_im_vf_scaler_backend_context.timeout_ms =
        IM_VF_CFG_SCALER_TIMEOUT_MS;
    sdk_status = im_mscaler_init(g_im_vf_scaler_backend_context.timeout_ms);
    if (sdk_status != IM_OK) {
        IM_LOGE("im_vf scaler: init failed sdk=%d", (int)sdk_status);
        *context_out = NULL;
        return im_vf_scaler_error_map(sdk_status);
    }
    *context_out = &g_im_vf_scaler_backend_context;
    return IM_VF_OK;
}

static int im_vf_scaler_backend_recover(
    im_vf_scaler_backend_context_t *context)
{
    error_code_t sdk_status;

    if (context == NULL) {
        return IM_VF_ERR_INVALID_ARG;
    }
    if (im_mscaler_get_state() != IM_MSCALER_STATE_RESET) {
        return IM_VF_OK;
    }

    sdk_status = im_mscaler_init(context->timeout_ms);
    if (sdk_status != IM_OK) {
        IM_LOGE("im_vf scaler: recovery init failed sdk=%d", (int)sdk_status);
    }
    return im_vf_scaler_error_map(sdk_status);
}

static int im_vf_scaler_backend_process(void *backend_context,
                                        const im_vf_image_t *src,
                                        im_vf_image_t *dst)
{
    im_vf_scaler_backend_context_t *context =
        (im_vf_scaler_backend_context_t *)backend_context;
    im_mscaler_frame_t frame;
    error_code_t sdk_status;
    int status;

    status = im_vf_scaler_backend_recover(context);
    if (status != IM_VF_OK) {
        return status;
    }

    hal_mscaler_struct_init(&frame.param, &frame.frame);
    status = im_vf_scaler_format_map(src->format, &frame.param.out_fmt);
    if (status != IM_VF_OK) {
        return status;
    }
    if ((src->format == IM_VF_FMT_NV12 && dst->height < 32U) ||
        (src->format != IM_VF_FMT_NV12 && dst->height < 16U)) {
        return IM_VF_ERR_INVALID_ARG;
    }
    frame.param.src_width = src->width;
    frame.param.src_height = src->height;
    frame.param.dst_width = dst->width;
    frame.param.dst_height = dst->height;
    frame.param.mstj.is_enabled = false;
    frame.param.mstj.out_buff_num =
        src->format == IM_VF_FMT_NV12 ? 32U : 16U;

    frame.frame.src_y_addr = src->vaddr[0];
    frame.frame.src_uv_addr = src->vaddr[1];
    frame.frame.dst_y_addr = dst->vaddr[0];
    frame.frame.dst_uv_addr = dst->vaddr[1];

    sdk_status = im_mscaler_convert(&frame);
    if (sdk_status != IM_OK) {
        IM_LOGE("im_vf scaler: process failed sdk=%d", (int)sdk_status);
    }
    return im_vf_scaler_error_map(sdk_status);
}

static int im_vf_scaler_backend_deinit(void *backend_context)
{
    im_vf_scaler_backend_context_t *context =
        (im_vf_scaler_backend_context_t *)backend_context;
    error_code_t sdk_status;

    if (context == NULL) {
        return IM_VF_ERR_INVALID_ARG;
    }
    sdk_status = im_mscaler_deinit();
    if (sdk_status != IM_OK) {
        IM_LOGE("im_vf scaler: deinit failed sdk=%d", (int)sdk_status);
    }
    return im_vf_scaler_error_map(sdk_status);
}

static const im_vf_scaler_backend_ops_t g_im_vf_scaler_backend_ops = {
    .init = im_vf_scaler_backend_init,
    .process = im_vf_scaler_backend_process,
    .deinit = im_vf_scaler_backend_deinit,
};

const im_vf_scaler_backend_ops_t *im_vf_scaler_backend_get_ops(void)
{
    return &g_im_vf_scaler_backend_ops;
}
