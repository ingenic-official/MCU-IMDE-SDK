#include "im_vf_i2d_backend.h"

#include <string.h>

#include "im_i2d.h"
#include "im_log.h"

typedef struct {
    im_i2d_t *device;
    im_i2d_config_t config;
} im_vf_i2d_backend_context_t;

static im_vf_i2d_backend_context_t g_im_vf_i2d_backend_context;

static int im_vf_i2d_error_code_map(error_code_t sdk_status)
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
    case IM_ERR_IO:
    case IM_ERR_BAD_FILE:
    case IM_ERR_PERMISSION_DENIED:
    case IM_ERR_CROSS_DEVICE:
    case IM_ERR_NOT_DIRECTORY:
    case IM_ERR_IS_DIRECTORY:
    case IM_ERR_NO_SPACE:
    case IM_ERR_ILLEGAL_SEEK:
    case IM_ERR_READ_ONLY:
    case IM_ERR_NOT_TTY:
    case IM_ERR_UNKNOWN:
    case IM_ERR_HARDWARE:
        return IM_VF_ERR_DRIVER;
    default:
        return IM_VF_ERR_DRIVER;
    }
}

static int im_vf_i2d_format_map(im_vf_pixel_format_t format,
                                im_i2d_format_t *mapped)
{
    if (mapped == NULL) {
        return IM_VF_ERR_INVALID_ARG;
    }

    switch (format) {
    case IM_VF_FMT_NV12:
        *mapped = IM_I2D_FORMAT_NV12;
        return IM_VF_OK;
    case IM_VF_FMT_GREY:
        *mapped = IM_I2D_FORMAT_RAW8;
        return IM_VF_OK;
    case IM_VF_FMT_YUYV:
        *mapped = IM_I2D_FORMAT_YUV422;
        return IM_VF_OK;
    case IM_VF_FMT_RGB565:
        *mapped = IM_I2D_FORMAT_RGB565;
        return IM_VF_OK;
    case IM_VF_FMT_ARGB8888:
        *mapped = IM_I2D_FORMAT_ARGB8888;
        return IM_VF_OK;
    default:
        return IM_VF_ERR_NOT_SUPPORTED;
    }
}

static int im_vf_i2d_rotation_map(im_vf_rotation_t rotation,
                                  im_i2d_rotate_t *mapped)
{
    if (mapped == NULL) {
        return IM_VF_ERR_INVALID_ARG;
    }

    switch (rotation) {
    case IM_VF_ROT_0:
        *mapped = IM_I2D_ROTATE_0;
        return IM_VF_OK;
    case IM_VF_ROT_90:
        *mapped = IM_I2D_ROTATE_90;
        return IM_VF_OK;
    case IM_VF_ROT_180:
        *mapped = IM_I2D_ROTATE_180;
        return IM_VF_OK;
    case IM_VF_ROT_270:
        *mapped = IM_I2D_ROTATE_270;
        return IM_VF_OK;
    default:
        return IM_VF_ERR_INVALID_ARG;
    }
}

static error_code_t im_vf_i2d_backend_device_init(
    im_vf_i2d_backend_context_t *context)
{
    error_code_t sdk_status;

    im_i2d_config_struct_init(&context->config);
    context->config.instance = IM_I2D_INSTANCE_0;
    context->config.timeout_ms = IM_I2D_DEFAULT_TIMEOUT_MS;
    context->config.manage_cache = true;
    sdk_status = im_i2d_init(&context->device, &context->config);
    if (sdk_status != IM_OK) {
        context->device = NULL;
    }
    return sdk_status;
}

static void im_vf_i2d_backend_recover(
    im_vf_i2d_backend_context_t *context,
    error_code_t sdk_status)
{
    if (sdk_status != IM_ERR_TIMEOUT &&
        sdk_status != IM_ERR_HARDWARE &&
        sdk_status != IM_ERR_INVALID_STATE) {
        return;
    }

    if (context->device != NULL) {
        im_i2d_deinit(context->device);
        context->device = NULL;
    }
    im_vf_i2d_backend_device_init(context);
}

static int im_vf_i2d_backend_init(void **context_out)
{
    im_vf_i2d_backend_context_t *context =
        &g_im_vf_i2d_backend_context;
    error_code_t sdk_status;

    if (context_out == NULL) {
        return IM_VF_ERR_INVALID_ARG;
    }
    *context_out = NULL;

    memset(context, 0, sizeof(*context));
    sdk_status = im_vf_i2d_backend_device_init(context);
    if (sdk_status != IM_OK) {
        IM_LOGE("im_vf i2d: init failed sdk=%d", (int)sdk_status);
        return im_vf_i2d_error_code_map(sdk_status);
    }

    *context_out = context;
    return IM_VF_OK;
}

static int im_vf_i2d_backend_process(void *backend_context,
                                     const im_vf_image_t *src,
                                     im_vf_image_t *dst,
                                     const im_vf_i2d_process_params_t *params)
{
    im_vf_i2d_backend_context_t *context =
        (im_vf_i2d_backend_context_t *)backend_context;
    im_i2d_transform_t transform;
    error_code_t sdk_status;
    int status;

    if (context == NULL || context->device == NULL) {
        return IM_VF_ERR_BAD_STATE;
    }

    im_i2d_transform_default(&transform);
    status = im_vf_i2d_format_map(src->format, &transform.format);
    if (status != IM_VF_OK) {
        return status;
    }
    status = im_vf_i2d_rotation_map(params->rotation, &transform.rotate);
    if (status != IM_VF_OK) {
        return status;
    }

    transform.src.y = src->vaddr[0];
    transform.src.stride_y = src->stride[0];
    transform.dst.y = dst->vaddr[0];
    transform.dst.stride_y = dst->stride[0];
    if (src->format == IM_VF_FMT_NV12) {
        transform.src.uv = src->vaddr[1];
        transform.src.stride_uv = src->stride[1];
        transform.dst.uv = dst->vaddr[1];
        transform.dst.stride_uv = dst->stride[1];
    }
    transform.width = src->width;
    transform.height = src->height;
    transform.horizontal_mirror = false;
    transform.vertical_flip = false;

    sdk_status = im_i2d_process(context->device, &transform, 0U);
    if (sdk_status != IM_OK) {
        IM_LOGE("im_vf i2d: process failed sdk=%d", (int)sdk_status);
    }
    im_vf_i2d_backend_recover(context, sdk_status);
    return im_vf_i2d_error_code_map(sdk_status);
}

static int im_vf_i2d_backend_deinit(void *backend_context)
{
    im_vf_i2d_backend_context_t *context =
        (im_vf_i2d_backend_context_t *)backend_context;
    error_code_t sdk_status;

    if (context == NULL) {
        return IM_VF_ERR_INVALID_ARG;
    }
    if (context->device == NULL) {
        return IM_VF_OK;
    }

    sdk_status = im_i2d_deinit(context->device);
    if (sdk_status != IM_OK) {
        IM_LOGE("im_vf i2d: deinit failed sdk=%d", (int)sdk_status);
    }
    if (sdk_status == IM_OK) {
        context->device = NULL;
    }
    return im_vf_i2d_error_code_map(sdk_status);
}

static const im_vf_i2d_backend_ops_t g_im_vf_i2d_backend_ops = {
    .init = im_vf_i2d_backend_init,
    .process = im_vf_i2d_backend_process,
    .deinit = im_vf_i2d_backend_deinit,
};

const im_vf_i2d_backend_ops_t *im_vf_i2d_backend_get_ops(void)
{
    return &g_im_vf_i2d_backend_ops;
}
