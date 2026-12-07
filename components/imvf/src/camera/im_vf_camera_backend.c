#include "im_vf_camera_backend.h"

#include "im_log.h"

#include <string.h>


#include "im_camera_vic.h"

static int im_vf_camera_map_error(error_code_t error)
{
    switch (error) {
    case IM_OK:
        return IM_VF_OK;
    case IM_ERR_INVALID_PARAM:
        return IM_VF_ERR_INVALID_ARG;
    case IM_ERR_BUSY:
        return IM_VF_ERR_BUSY;
    case IM_ERR_NOT_READY:
        return IM_VF_ERR_BAD_STATE;
    case IM_ERR_TIMEOUT:
        return IM_VF_ERR_DRIVER;
    case IM_ERR_NO_MEMORY:
        return IM_VF_ERR_NO_MEMORY;
    case IM_ERR_NOT_FOUND:
    case IM_ERR_NO_DEVICE:
        return IM_VF_ERR_NOT_FOUND;
    case IM_ERR_UNSUPPORTED:
        return IM_VF_ERR_NOT_SUPPORTED;
    default:
        return IM_VF_ERR_DRIVER;
    }
}

static im_vf_pixel_format_t im_vf_from_middleware_format(
    camera_pixel_format_t format,
    camera_yuv422_byte_order_t byte_order)
{
    switch (format) {
    case CAMERA_PIXEL_FORMAT_RAW8:
        return IM_VF_FMT_RAW8;
    case CAMERA_PIXEL_FORMAT_RAW10:
        return IM_VF_FMT_RAW10;
    case CAMERA_PIXEL_FORMAT_NV12:
        return IM_VF_FMT_NV12;
    case CAMERA_PIXEL_FORMAT_GREY:
        return IM_VF_FMT_GREY;
    case CAMERA_PIXEL_FORMAT_YUV422:
        return byte_order == CAMERA_YUV422_BYTE_ORDER_YUYV
                   ? IM_VF_FMT_YUYV
                   : IM_VF_FMT_INVALID;
    default:
        return IM_VF_FMT_INVALID;
    }
}

static int im_vf_to_middleware_format(
    im_vf_pixel_format_t format,
    camera_pixel_format_t *middleware_format)
{
    if (middleware_format == NULL) {
        return IM_VF_ERR_INVALID_ARG;
    }

    switch (format) {
    case IM_VF_FMT_RAW8:
        *middleware_format = CAMERA_PIXEL_FORMAT_RAW8;
        return IM_VF_OK;
    case IM_VF_FMT_RAW10:
        *middleware_format = CAMERA_PIXEL_FORMAT_RAW10;
        return IM_VF_OK;
    case IM_VF_FMT_NV12:
        *middleware_format = CAMERA_PIXEL_FORMAT_NV12;
        return IM_VF_OK;
    case IM_VF_FMT_GREY:
        *middleware_format = CAMERA_PIXEL_FORMAT_GREY;
        return IM_VF_OK;
    case IM_VF_FMT_YUYV:
        *middleware_format = CAMERA_PIXEL_FORMAT_YUV422;
        return IM_VF_OK;
    default:
        return IM_VF_ERR_NOT_SUPPORTED;
    }
}

static void im_vf_copy_middleware_status(
    const camera_status_t *status,
    im_vf_camera_info_t *info)
{
    memset(info, 0, sizeof(*info));
    info->width = status->width;
    info->height = status->height;
    info->pixel_format = im_vf_from_middleware_format(
        status->pixel_format, status->yuv422_byte_order);
    info->line_length = status->line_length;
    info->frame_size = status->frame_size;
    info->frame_align_size = status->frame_align_size;
    info->uv_data_offset = status->uv_data_offset;
    info->frame_count = status->frame_count;
    if (status->paddr != 0U) {
        info->paddr = (uintptr_t)status->paddr;
    }
    if (status->mapped_mem != NULL) {
        info->mapped_mem = status->mapped_mem;
    }
}

static int im_vf_camera_open(uint8_t camera_id,
                             const im_vf_camera_cfg_t *cfg,
                             void **device_out,
                             im_vf_camera_info_t *info_out)
{
    camera_device_t *device;
    camera_status_t status;
    error_code_t error;
    camera_pixel_format_t middleware_format;
    int ret;

    if (cfg == NULL || device_out == NULL || info_out == NULL) {
        return IM_VF_ERR_INVALID_ARG;
    }

    device = camera_detect((uint32_t)camera_id);
    if (device == NULL) {
        IM_LOGE("im_vf camera: detect failed cam=%u", camera_id);
        return IM_VF_ERR_NOT_FOUND;
    }

    error = camera_open(device);
    if (error != IM_OK) {
        IM_LOGE("im_vf camera: open failed cam=%u sdk=%d", camera_id, (int)error);
        return im_vf_camera_map_error(error);
    }

    if (cfg->expect_format != IM_VF_FMT_INVALID) {
        ret = im_vf_to_middleware_format(cfg->expect_format,
                                         &middleware_format);
        if (ret != IM_VF_OK) {
            camera_close(device);
            return ret;
        }
        error = camera_set_format(device, middleware_format);
        if (error != IM_OK) {
            IM_LOGE("im_vf camera: set format failed cam=%u sdk=%d", camera_id, (int)error);
            camera_close(device);
            return im_vf_camera_map_error(error);
        }
    }

    if (cfg->fps != 0U) {
        error = camera_set_fps(device, cfg->fps);
        if (error != IM_OK) {
            IM_LOGE("im_vf camera: set fps failed cam=%u sdk=%d", camera_id, (int)error);
            camera_close(device);
            return im_vf_camera_map_error(error);
        }
    }

    error = camera_get_status(device, &status);
    if (error != IM_OK) {
        IM_LOGE("im_vf camera: get status failed cam=%u sdk=%d", camera_id, (int)error);
        camera_close(device);
        return im_vf_camera_map_error(error);
    }

    im_vf_copy_middleware_status(&status, info_out);
    if (info_out->pixel_format == IM_VF_FMT_INVALID) {
        camera_close(device);
        return IM_VF_ERR_NOT_SUPPORTED;
    }

    *device_out = device;
    return IM_VF_OK;
}

static int im_vf_camera_set_format(void *device,
                                   im_vf_pixel_format_t format,
                                   im_vf_camera_info_t *info_out)
{
    camera_status_t status;
    error_code_t error;
    camera_pixel_format_t middleware_format;
    int ret;

    if (device == NULL || info_out == NULL) {
        return IM_VF_ERR_INVALID_ARG;
    }

    ret = im_vf_to_middleware_format(format, &middleware_format);
    if (ret != IM_VF_OK) {
        return ret;
    }
    error = camera_set_format((camera_device_t *)device, middleware_format);
    if (error != IM_OK) {
        return im_vf_camera_map_error(error);
    }
    error = camera_get_status((camera_device_t *)device, &status);
    if (error != IM_OK) {
        return im_vf_camera_map_error(error);
    }
    im_vf_copy_middleware_status(&status, info_out);
    return info_out->pixel_format == IM_VF_FMT_INVALID
               ? IM_VF_ERR_NOT_SUPPORTED
               : IM_VF_OK;
}

int im_vf_camera_set_fps(void *camera_handle, uint32_t fps)
{
    error_code_t status;

    if (camera_handle == NULL) {
        return IM_VF_ERR_INVALID_ARG;
    }

    status = camera_set_fps((camera_device_t *)camera_handle, fps);
    if (status != IM_OK) {
        IM_LOGE("[IM_VF_CAM] camera_set_fps failed status=%d", (int)status);
        return IM_VF_ERR_DRIVER;
    }
    return IM_VF_OK;
}

int im_vf_camera_get_fps(void *camera_handle, uint32_t *fps_out)
{
    error_code_t status;

    if (camera_handle == NULL || fps_out == NULL) {
        return IM_VF_ERR_INVALID_ARG;
    }

    status = camera_get_fps((camera_device_t *)camera_handle, fps_out);
    if (status != IM_OK) {
        IM_LOGE("[IM_VF_CAM] camera_get_fps failed status=%d", (int)status);
        return IM_VF_ERR_DRIVER;
    }
    return IM_VF_OK;
}

int im_vf_camera_set_gain(void *camera_handle, uint32_t gain)
{
    error_code_t status;

    if (camera_handle == NULL) {
        return IM_VF_ERR_INVALID_ARG;
    }

    status = camera_set_gain((camera_device_t *)camera_handle, gain);
    if (status != IM_OK) {
        IM_LOGE("[IM_VF_CAM] camera_set_gain failed status=%d", (int)status);
        return IM_VF_ERR_DRIVER;
    }
    return IM_VF_OK;
}

int im_vf_camera_get_gain(void *camera_handle, uint32_t *gain_out)
{
    error_code_t status;

    if (camera_handle == NULL || gain_out == NULL) {
        return IM_VF_ERR_INVALID_ARG;
    }

    status = camera_get_gain((camera_device_t *)camera_handle, gain_out);
    if (status != IM_OK) {
        IM_LOGE("[IM_VF_CAM] camera_get_gain failed status=%d", (int)status);
        return IM_VF_ERR_DRIVER;
    }
    return IM_VF_OK;
}

int im_vf_camera_set_exposure(void *camera_handle, uint32_t exposure)
{
    error_code_t status;

    if (camera_handle == NULL) {
        return IM_VF_ERR_INVALID_ARG;
    }

    status = camera_set_exposure((camera_device_t *)camera_handle, exposure);
    if (status != IM_OK) {
        IM_LOGE("[IM_VF_CAM] camera_set_exposure failed status=%d", (int)status);
        return IM_VF_ERR_DRIVER;
    }
    return IM_VF_OK;
}

int im_vf_camera_get_exposure(void *camera_handle, uint32_t *exposure_out)
{
    error_code_t status;

    if (camera_handle == NULL || exposure_out == NULL) {
        return IM_VF_ERR_INVALID_ARG;
    }

    status = camera_get_exposure((camera_device_t *)camera_handle, exposure_out);
    if (status != IM_OK) {
        IM_LOGE("[IM_VF_CAM] camera_get_exposure failed status=%d", (int)status);
        return IM_VF_ERR_DRIVER;
    }
    return IM_VF_OK;
}

static int im_vf_camera_start(void *device)
{
    error_code_t status;
    if (device == NULL) {
        return IM_VF_ERR_INVALID_ARG;
    }
    status = camera_start((camera_device_t *)device);
    if (status != IM_OK) {
        IM_LOGE("im_vf camera: start failed sdk=%d", (int)status);
    }
    return im_vf_camera_map_error(status);
}

static error_code_t im_vf_camera_wait_frame(void *device,
                                           camera_frame_info_t *frame_out,
                                           uint32_t timeout_ms)
{
    if (frame_out == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    memset(frame_out, 0, sizeof(*frame_out));
    if (device == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    return camera_wait_frame_info((camera_device_t *)device, frame_out,
                                   timeout_ms);
}

static int im_vf_camera_put_frame(void *device, void *buffer)
{
    error_code_t status;
    if (device == NULL || buffer == NULL) {
        IM_LOGE("im_vf camera: put frame invalid arguments");
        return IM_VF_ERR_INVALID_ARG;
    }
    status = camera_put_frame((camera_device_t *)device, buffer);
    if (status != IM_OK) {
        IM_LOGE("im_vf camera: put frame failed sdk=%d", (int)status);
    }
    return im_vf_camera_map_error(status);
}

static im_vf_camera_wait_error_t im_vf_camera_get_frame_error(void *device)
{
    error_code_t error;

    if (device == NULL) {
        return IM_VF_CAMERA_WAIT_DRIVER_ERROR;
    }
    error = camera_get_frame_error((camera_device_t *)device);
    if (error == IM_OK) {
        return IM_VF_CAMERA_WAIT_OK;
    }
    if (error == IM_ERR_TIMEOUT) {
        return IM_VF_CAMERA_WAIT_TIMEOUT;
    }
    if (error == IM_ERR_NOT_READY) {
        return IM_VF_CAMERA_WAIT_NOT_READY;
    }
    return IM_VF_CAMERA_WAIT_DRIVER_ERROR;
}

static int im_vf_camera_recover(void *device,
                                im_vf_camera_wait_error_t error)
{
    error_code_t status;
    (void)error;
    if (device == NULL) {
        IM_LOGE("im_vf camera: recover invalid device");
        return IM_VF_ERR_INVALID_ARG;
    }
    status = camera_stop((camera_device_t *)device);
    if (status != IM_OK) {
        IM_LOGE("im_vf camera: recovery stop failed sdk=%d", (int)status);
    }
    return im_vf_camera_start(device);
}

static int im_vf_camera_backend_get_info(void *device,
                                         im_vf_camera_info_t *info_out)
{
    camera_status_t status;
    error_code_t error;

    if (device == NULL || info_out == NULL) {
        return IM_VF_ERR_INVALID_ARG;
    }
    error = camera_get_status((camera_device_t *)device, &status);
    if (error != IM_OK) {
        return im_vf_camera_map_error(error);
    }
    im_vf_copy_middleware_status(&status, info_out);
    return IM_VF_OK;
}

static int im_vf_camera_stop(void *device)
{
    error_code_t status;
    if (device == NULL) {
        return IM_VF_ERR_INVALID_ARG;
    }
    status = camera_stop((camera_device_t *)device);
    if (status != IM_OK) {
        IM_LOGE("im_vf camera: stop failed sdk=%d", (int)status);
    }
    return im_vf_camera_map_error(status);
}

static int im_vf_camera_close(void *device)
{
    if (device != NULL) {
        camera_close((camera_device_t *)device);
    }
    return IM_VF_OK;
}

static const im_vf_camera_backend_ops_t g_im_vf_camera_backend_ops = {
    .open = im_vf_camera_open,
    .set_format = im_vf_camera_set_format,
    .set_fps = im_vf_camera_set_fps,
    .start = im_vf_camera_start,
    .wait_frame = im_vf_camera_wait_frame,
    .put_frame = im_vf_camera_put_frame,
    .get_frame_error = im_vf_camera_get_frame_error,
    .recover = im_vf_camera_recover,
    .get_info = im_vf_camera_backend_get_info,
    .stop = im_vf_camera_stop,
    .close = im_vf_camera_close,
    .get_legacy_info = NULL,
};


const im_vf_camera_backend_ops_t *im_vf_camera_backend_get_ops(void)
{
    return &g_im_vf_camera_backend_ops;
}
