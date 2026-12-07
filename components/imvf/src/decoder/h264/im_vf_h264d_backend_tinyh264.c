#include "im_vf_h264d_backend.h"
#include "tinyh264_decoder.h"

#include <string.h>

static int tiny_result(tinyh264_result_t result)
{
    switch (result) {
    case TINYH264_OK:
        return IM_VF_OK;
    case TINYH264_ERR_ARGUMENT:
    case TINYH264_ERR_LIMIT:
        return IM_VF_ERR_INVALID_ARG;
    case TINYH264_ERR_NOMEM:
        return IM_VF_ERR_NO_MEMORY;
    case TINYH264_ERR_UNSUPPORTED:
        return IM_VF_ERR_NOT_SUPPORTED;
    case TINYH264_ERR_STATE:
        return IM_VF_ERR_BAD_STATE;
    default:
        return IM_VF_ERR_DRIVER;
    }
}

static int tiny_create(const im_vf_h264d_config_t *config, void **handle_out)
{
    const tinyh264_decoder_config_t selected = {
        .max_width = config->max_width,
        .max_height = config->max_height,
        .max_reference_frames = config->max_reference_frames,
        .max_input_size = config->max_input_size,
    };
    tinyh264_decoder_t *decoder = NULL;
    tinyh264_result_t ret = tinyh264_decoder_create(&selected, &decoder);

    *handle_out = decoder;
    return tiny_result(ret);
}

static void copy_plane(uint8_t *dst, const uint8_t *src, uint32_t stride,
                        uint32_t width, uint32_t height)
{
    for (uint32_t row = 0; row < height; row++)
        memcpy(dst + (size_t)row * width, src + (size_t)row * stride, width);
}

static int tiny_decode(void *handle, const void *data, size_t size,
                        im_vf_image_t *image_out, size_t capacity,
                        size_t *consumed_out)
{
    tinyh264_frame_t frame;
    tinyh264_result_t ret;
    uint64_t pixels;
    size_t y_size;
    size_t output_size;
    uint8_t *output = image_out->vaddr[0];

    ret = tinyh264_decoder_decode(handle, data, size, consumed_out, &frame);
    if (ret != TINYH264_FRAME_READY)
        return tiny_result(ret);
    if (frame.error_macroblocks != 0U)
        return IM_VF_ERR_DRIVER;
    pixels = (uint64_t)frame.width * frame.height;
    if (pixels > UINT32_MAX / 3U * 2U)
        return IM_VF_ERR_NOT_SUPPORTED;
    y_size = (size_t)pixels;
    output_size = y_size + y_size / 2U;
    if (output_size > capacity)
        return IM_VF_ERR_NO_MEMORY;

    copy_plane(output, frame.y, frame.stride_y, frame.width, frame.height);
    copy_plane(output + y_size, frame.u, frame.stride_u,
                frame.width / 2U, frame.height / 2U);
    copy_plane(output + y_size + y_size / 4U, frame.v, frame.stride_v,
                frame.width / 2U, frame.height / 2U);
    image_out->width = frame.width;
    image_out->height = frame.height;
    image_out->data_size = (uint32_t)output_size;
    image_out->stride[0] = frame.width;
    image_out->stride[1] = image_out->stride[2] = frame.width / 2U;
    image_out->vaddr[1] = output + y_size;
    image_out->vaddr[2] = output + y_size + y_size / 4U;
    return IM_VF_OK;
}

static int tiny_reset(void *handle)
{
    return tiny_result(tinyh264_decoder_reset(handle));
}

static void tiny_destroy(void *handle)
{
    tinyh264_decoder_destroy(handle);
}

static const im_vf_h264d_backend_ops_t g_tiny_backend_ops = {
    .create = tiny_create,
    .decode = tiny_decode,
    .reset = tiny_reset,
    .destroy = tiny_destroy,
};

const im_vf_h264d_backend_ops_t *im_vf_h264d_backend_get_ops(void)
{
    return &g_tiny_backend_ops;
}
