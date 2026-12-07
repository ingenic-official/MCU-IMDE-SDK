#include "im_vf_internal.h"

#include <im_jpege.h>

#include "im_vf_jpege_backend.h"

static bool g_backend_initialized;

static im_vf_result_t im_vf_jpege_pro_format(im_vf_pixel_format_t format,
                                            hal_jpege_pixel_format_t *out)
{
    if (out == NULL) {
        return IM_VF_ERR_INVALID_ARG;
    }

    switch (format) {
    case IM_VF_FMT_NV12:
        *out = HAL_JPEGE_PIX_FMT_NV12;
        return IM_VF_OK;
    case IM_VF_FMT_YUYV:
        *out = HAL_JPEGE_PIX_FMT_YUYV;
        return IM_VF_OK;
    case IM_VF_FMT_GREY:
        *out = HAL_JPEGE_PIX_FMT_Y;
        return IM_VF_OK;
    default:
        return IM_VF_ERR_NOT_SUPPORTED;
    }
}

int im_vf_jpege_backend_init(void)
{
    error_code_t ret;

    if (g_backend_initialized) {
        return IM_VF_OK;
    }

    ret = im_jpege_init(0U);
    if (ret != IM_OK) {
        IM_LOGE("im_vf jpege: init failed sdk=%d", (int)ret);
        return IM_VF_ERR_DRIVER;
    }

    g_backend_initialized = true;
    return IM_VF_OK;
}

void im_vf_jpege_backend_deinit(void)
{
    if (!g_backend_initialized) {
        return;
    }

    error_code_t ret = im_jpege_deinit();
    if (ret != IM_OK) {
        IM_LOGE("im_vf jpege: deinit failed sdk=%d", (int)ret);
    }
    g_backend_initialized = false;
}

int im_vf_jpege_backend_encode(const im_vf_jpege_backend_frame_t *frame,
                              uint8_t qp,
                              uint32_t *jpeg_size)
{
    im_jpege_job_t job;
    im_jpege_frame_t encode_frame;
    hal_jpege_pixel_format_t format;
    im_vf_result_t status;
    error_code_t ret;

    if (!g_backend_initialized || frame == NULL || jpeg_size == NULL ||
        frame->vaddr[0] == NULL || frame->jpeg_data == NULL ||
        frame->jpeg_capacity == 0U) {
        return IM_VF_ERR_BAD_STATE;
    }
    if (qp > 98U) {
        return IM_VF_ERR_INVALID_ARG;
    }

    status = im_vf_jpege_pro_format(frame->format, &format);
    if (status != IM_VF_OK) {
        return status;
    }

    im_jpege_struct_init(&job, &encode_frame);
    job.param.width = frame->width;
    job.param.height = frame->height;
    job.param.pix_format = format;
    job.param.qp = qp ? qp : 30U;
    job.config.start_auto = false;
    job.config.reset_auto = true;
    job.config.isp_en = false;

    encode_frame.hal_frame.src_addr = frame->vaddr[0];
    encode_frame.hal_frame.src_uv_addr = frame->vaddr[1];
    encode_frame.hal_frame.dst_addr = frame->jpeg_data;
    encode_frame.hal_frame.dst_buf_size = frame->jpeg_capacity;
    encode_frame.hal_frame.output_size = 0U;

    ret = im_jpege_encode(&job, &encode_frame);
    if (ret != IM_OK) {
        IM_LOGE("im_vf jpege: encode failed sdk=%d", (int)ret);
        if (ret == IM_ERR_TIMEOUT) {
            return IM_VF_ERR_TIMEOUT;
        }
        if (ret == IM_ERR_NO_MEMORY || ret == IM_ERR_NO_SPACE) {
            return IM_VF_ERR_NO_MEMORY;
        }
        if (ret == IM_ERR_INVALID_PARAM || ret == IM_ERR_UNSUPPORTED) {
            return IM_VF_ERR_INVALID_ARG;
        }
        return IM_VF_ERR_DRIVER;
    }

    if (encode_frame.hal_frame.output_size > frame->jpeg_capacity) {
        IM_LOGE("im_vf jpege: output exceeds capacity size=%u capacity=%u",
                (unsigned)encode_frame.hal_frame.output_size, (unsigned)frame->jpeg_capacity);
        return IM_VF_ERR_NO_MEMORY;
    }

    *jpeg_size = encode_frame.hal_frame.output_size;
    return IM_VF_OK;
}

bool im_vf_jpege_backend_requires_dma_alignment(void)
{
    return true;
}
