#include "im_vf_internal.h"

uint32_t im_vf_img_default_stride(im_vf_pixel_format_t fmt, uint32_t width)
{
    switch (fmt) {
    case IM_VF_FMT_RAW10:
    case IM_VF_FMT_YUYV:
    case IM_VF_FMT_RGB565:
        return width > UINT32_MAX / 2U ? 0U : width * 2U;
    case IM_VF_FMT_RGB888:
        return width > UINT32_MAX / 3U ? 0U : width * 3U;
    case IM_VF_FMT_ARGB8888:
        return width > UINT32_MAX / 4U ? 0U : width * 4U;
    case IM_VF_FMT_NV12:
    case IM_VF_FMT_NV21:
    case IM_VF_FMT_I420:
    case IM_VF_FMT_GREY:
    case IM_VF_FMT_RAW8:
    default:
        return width;
    }
}

uint32_t im_vf_img_calc_size(im_vf_pixel_format_t fmt, uint32_t width,
                               uint32_t height, uint32_t stride0)
{
    uint32_t stride = stride0 ? stride0 : im_vf_img_default_stride(fmt, width);
    uint64_t bytes = (uint64_t)stride * height;

    if (width == 0 || height == 0) {
        return 0;
    }

    switch (fmt) {
    case IM_VF_FMT_RAW8:
        return stride < width || bytes > UINT32_MAX ? 0U : (uint32_t)bytes;
    case IM_VF_FMT_RAW10:
        if (width > UINT32_MAX / 2U || stride < width * 2U) {
            return 0U;
        }
        return bytes > UINT32_MAX ? 0U : (uint32_t)bytes;
    case IM_VF_FMT_GREY:
        return bytes > UINT32_MAX ? 0U : (uint32_t)bytes;
    case IM_VF_FMT_I420: {
        uint64_t chroma_stride = ((uint64_t)stride + 1U) / 2U;
        uint64_t chroma_rows = ((uint64_t)height + 1U) / 2U;

        if (bytes > UINT32_MAX) {
            return 0U;
        }
        bytes += chroma_stride * chroma_rows * 2U;
        return bytes > UINT32_MAX ? 0U : (uint32_t)bytes;
    }
    case IM_VF_FMT_NV12:
    case IM_VF_FMT_NV21:
        return bytes > (uint64_t)UINT32_MAX * 2U / 3U ? 0U : (uint32_t)(bytes * 3U / 2U);
    case IM_VF_FMT_RGB888:
    case IM_VF_FMT_YUYV:
    case IM_VF_FMT_RGB565:
        return bytes > UINT32_MAX ? 0U : (uint32_t)bytes;
    case IM_VF_FMT_ARGB8888:
        return bytes > UINT32_MAX ? 0U : (uint32_t)bytes;
    default:
        return 0;
    }
}

static int im_vf_image_layout(const im_vf_image_t *im, uint32_t row[3],
                               uint32_t rows[3], uint8_t *planes)
{
    uint64_t bytes = 0;
    uint32_t bpp;
    uint8_t i;

    if (im == NULL || im->width == 0 || im->height == 0) {
        return IM_VF_ERR_INVALID_ARG;
    }
    *planes = 1;
    rows[0] = im->height;
    switch (im->format) {
    case IM_VF_FMT_NV12:
    case IM_VF_FMT_NV21:
        if ((im->width | im->height) & 1U) {
            return IM_VF_ERR_INVALID_ARG;
        }
        row[0] = row[1] = im->width;
        rows[1] = im->height / 2U;
        *planes = 2;
        break;
    case IM_VF_FMT_I420:
        row[0] = im->width;
        row[1] = row[2] = im->width / 2U + im->width % 2U;
        rows[1] = rows[2] = im->height / 2U + im->height % 2U;
        *planes = 3;
        break;
    case IM_VF_FMT_GREY:
    case IM_VF_FMT_RAW8:
        row[0] = im->width;
        break;
    case IM_VF_FMT_RAW10:
        bpp = 2;
        goto packed;
    case IM_VF_FMT_YUYV:
        if (im->width & 1U) {
            return IM_VF_ERR_INVALID_ARG;
        }
        /* fall through */
    case IM_VF_FMT_RGB565:
        bpp = 2;
        goto packed;
    case IM_VF_FMT_RGB888:
        bpp = 3;
        goto packed;
    case IM_VF_FMT_ARGB8888:
        bpp = 4;
packed:
        if (im->width > UINT32_MAX / bpp) {
            return IM_VF_ERR_INVALID_ARG;
        }
        row[0] = im->width * bpp;
        break;
    default:
        return IM_VF_ERR_NOT_SUPPORTED;
    }
    for (i = 0; i < *planes; i++) {
        if (im->vaddr[i] == NULL || im->stride[i] < row[i]) {
            return IM_VF_ERR_INVALID_ARG;
        }
        uint64_t plane_bytes = (uint64_t)im->stride[i] * rows[i];
        if (plane_bytes > UINT32_MAX || bytes > UINT32_MAX - plane_bytes) {
            return IM_VF_ERR_INVALID_ARG;
        }
        bytes += plane_bytes;
    }
    if (bytes > UINT32_MAX || (im->data_size && im->data_size < bytes)) {
        return IM_VF_ERR_INVALID_ARG;
    }
    return IM_VF_OK;
}

int im_vf_image_validate(const im_vf_image_t *image)
{
    uint32_t row[3] = {0};
    uint32_t rows[3] = {0};
    uint8_t planes;

    return im_vf_image_layout(image, row, rows, &planes);
}

int im_vf_image_copy(const im_vf_image_t *src, im_vf_image_t *dst)
{
    uint32_t row[3] = {0};
    uint32_t rows[3] = {0};
    uint8_t planes;
    uint8_t i;
    int ret = im_vf_image_layout(src, row, rows, &planes);

    if (ret != IM_VF_OK) {
        return ret;
    }
    if (dst == NULL || src->width != dst->width || src->height != dst->height ||
        src->format != dst->format) {
        return IM_VF_ERR_INVALID_ARG;
    }
    ret = im_vf_image_validate(dst);
    if (ret != IM_VF_OK) {
        return ret;
    }
    for (i = 0; i < planes; i++) {
        uint32_t y;

        for (y = 0; y < rows[i]; y++) {
            memcpy((uint8_t *)dst->vaddr[i] + (size_t)y * dst->stride[i],
                   (const uint8_t *)src->vaddr[i] + (size_t)y * src->stride[i], row[i]);
        }
    }
    dst->frame_id = src->frame_id;
    dst->timestamp = src->timestamp;
    return IM_VF_OK;
}

int im_vf_frame_init(im_vf_frame_t *frame)
{
    if (frame == NULL) {
        return IM_VF_ERR_INVALID_ARG;
    }

    memset(frame, 0, sizeof(*frame));
    frame->magic = IM_VF_FRAME_MAGIC;
    frame->image.format = IM_VF_FMT_INVALID;
    frame->ref_cnt = 1;
    return IM_VF_OK;
}

int im_vf_frame_retain(im_vf_frame_t *frame)
{
    if (frame == NULL || frame->magic != IM_VF_FRAME_MAGIC) {
        IM_LOGE("im_vf frame: retain invalid frame=%p", frame);
        return IM_VF_ERR_INVALID_ARG;
    }

    if (frame->owner_ops != NULL && frame->owner_ops->retain != NULL) {
        return frame->owner_ops->retain(frame);
    }

    frame->ref_cnt++;
    return IM_VF_OK;
}

int im_vf_frame_release(im_vf_frame_t *frame)
{
    if (frame == NULL || frame->magic != IM_VF_FRAME_MAGIC) {
        IM_LOGE("im_vf frame: release invalid frame=%p", frame);
        return IM_VF_ERR_INVALID_ARG;
    }

    if (frame->owner_ops != NULL && frame->owner_ops->release != NULL) {
        return frame->owner_ops->release(frame);
    }

    if (frame->ref_cnt <= 0) {
        IM_LOGE("im_vf frame: release invalid ref frame=%p ref=%d", frame, frame->ref_cnt);
        return IM_VF_ERR_BAD_STATE;
    }

    frame->ref_cnt--;

    return IM_VF_OK;
}

int im_vf_img_copy_payload(const im_vf_image_t *src, void *dst,
                             uint32_t dst_size)
{
    uint32_t bytes;

    if (src == NULL || dst == NULL || src->vaddr[0] == NULL) {
        return IM_VF_ERR_INVALID_ARG;
    }

    bytes = src->data_size;
    if (bytes == 0) {
        bytes = im_vf_img_calc_size(src->format, src->width, src->height,
                                      src->stride[0]);
    }

    if (bytes == 0 || bytes > dst_size) {
        return IM_VF_ERR_INVALID_ARG;
    }

    memcpy(dst, src->vaddr[0], bytes);
    return (int)bytes;
}

const char *im_vf_format_name(im_vf_pixel_format_t fmt)
{
    switch (fmt) {
    case IM_VF_FMT_NV12:
        return "NV12";
    case IM_VF_FMT_NV21:
        return "NV21";
    case IM_VF_FMT_RGB888:
        return "RGB888";
    case IM_VF_FMT_I420:
        return "I420";
    case IM_VF_FMT_GREY:
        return "GREY";
    case IM_VF_FMT_YUYV:
        return "YUYV";
    case IM_VF_FMT_RGB565:
        return "RGB565";
    case IM_VF_FMT_ARGB8888:
        return "ARGB8888";
    case IM_VF_FMT_RAW8:
        return "RAW8";
    case IM_VF_FMT_RAW10:
        return "RAW10";
    default:
        return "INVALID";
    }
}

const char *im_vf_frame_type_name(im_vf_frame_type_t type)
{
    switch (type) {
    case IM_VF_FRAME_CAM_RAW:
        return "raw";
    case IM_VF_FRAME_I2D:
        return "i2d";
    case IM_VF_FRAME_SCALED:
        return "scaled";
    case IM_VF_FRAME_DISPLAY:
        return "display";
    default:
        return "unknown";
    }
}
