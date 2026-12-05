#include "im_vf_h264e.h"
#include "im_vf_h264e_backend.h"
#include "im_log.h"

#include <limits.h>
#include <stdlib.h>
#include <string.h>

typedef struct im_vf_h264e {
    im_vf_h264e_cfg_t cfg;
    void *backend;
    int64_t next_pts;
} im_vf_h264e_handle_t;

static int h264e_open(const im_vf_h264e_cfg_t *cfg, im_vf_h264e_handle_t **encoder,
                      im_vf_image_t *image, bool low_memory)
{
    im_vf_h264e_handle_t *ctx;
    double fps_num;
    int ret;

    if (!encoder) {
        return IM_VF_ERR_INVALID_ARG;
    }
    *encoder = NULL;
    if (!cfg)
        return IM_VF_ERR_INVALID_ARG;
    fps_num = (double)cfg->fps * 1000.0 + 0.5;
    if (cfg->entropy_mode != IM_VF_H264_ENTROPY_CAVLC &&
        cfg->entropy_mode != IM_VF_H264_ENTROPY_CABAC) {
        IM_LOGE("[IM_VF_H264E] invalid entropy_mode=%d", (int)cfg->entropy_mode);
        return IM_VF_ERR_INVALID_ARG;
    }
    if (!cfg->width || !cfg->height ||
        (cfg->width & 1U) || (cfg->height & 1U) ||
        !(fps_num >= 1.0 && fps_num <= INT_MAX) ||
        cfg->qp < 1U || cfg->qp > 51U) {
        IM_LOGE("[IM_VF_H264E] invalid config: size=%ux%u fps=%g qp=%u",
                (unsigned int)cfg->width, (unsigned int)cfg->height,
                (double)cfg->fps, cfg->qp);
        return IM_VF_ERR_INVALID_ARG;
    }
    if (cfg->format != IM_VF_FMT_I420 && cfg->format != IM_VF_FMT_NV12) {
        IM_LOGE("[IM_VF_H264E] unsupported format=%d", (int)cfg->format);
        return IM_VF_ERR_NOT_SUPPORTED;
    }
    if (low_memory && (cfg->format != IM_VF_FMT_NV12 || !image)) {
        IM_LOGE("[IM_VF_H264E] low_memory requires NV12 and non-NULL image");
        return IM_VF_ERR_INVALID_ARG;
    }
    if (low_memory && cfg->gop > 1U) {
        IM_LOGE("[IM_VF_H264E] low_memory requires all-I, gop=%u",
                (unsigned int)cfg->gop);
        return IM_VF_ERR_NOT_SUPPORTED;
    }

    ctx = calloc(1, sizeof(*ctx));
    if (!ctx) {
        IM_LOGE("[IM_VF_H264E] encoder alloc failed");
        return IM_VF_ERR_NO_MEMORY;
    }
    ret = im_vf_h264e_backend_open(cfg, &ctx->backend, image, low_memory);
    if (ret != IM_VF_OK) {
        free(ctx);
        return ret;
    }
    ctx->cfg = *cfg;
    *encoder = ctx;
    return IM_VF_OK;
}

int im_vf_h264e_open(const im_vf_h264e_cfg_t *cfg, im_vf_h264e_handle_t **encoder)
{
    return h264e_open(cfg, encoder, NULL, false);
}

int im_vf_h264e_open_low_memory(const im_vf_h264e_cfg_t *cfg,
                               im_vf_h264e_handle_t **encoder,
                               im_vf_image_t *image)
{
    return h264e_open(cfg, encoder, image, true);
}

int im_vf_h264e_encode_frame(im_vf_h264e_handle_t *encoder,
                             const im_vf_image_t *image,
                             im_vf_h264_frame_t *h264_frame)
{
    uint64_t required = 0;
    unsigned int planes;
    int ret;

    if (!encoder || !image || !h264_frame)
        return IM_VF_ERR_INVALID_ARG;
    memset(h264_frame, 0, sizeof(*h264_frame));
    if (image->width != encoder->cfg.width ||
        image->height != encoder->cfg.height ||
        image->format != encoder->cfg.format) {
        IM_LOGE("[IM_VF_H264E] input=%ux%u fmt=%d, expected=%ux%u fmt=%d",
                (unsigned int)image->width, (unsigned int)image->height, (int)image->format,
                (unsigned int)encoder->cfg.width, (unsigned int)encoder->cfg.height,
                (int)encoder->cfg.format);
        return IM_VF_ERR_INVALID_ARG;
    }

    planes = image->format == IM_VF_FMT_I420 ? 3U : 2U;
    for (unsigned int i = 0; i < planes; i++) {
        uint32_t row_bytes = i && image->format == IM_VF_FMT_I420 ?
                             image->width / 2U : image->width;
        uint32_t rows = i ? image->height / 2U : image->height;
        if (!image->vaddr[i] || image->stride[i] < row_bytes ||
            image->stride[i] > INT_MAX) {
            IM_LOGE("[IM_VF_H264E] invalid plane=%u addr=%p stride=%u row_bytes=%u",
                    i, image->vaddr[i], (unsigned int)image->stride[i], (unsigned int)row_bytes);
            return IM_VF_ERR_INVALID_ARG;
        }
        required += (uint64_t)(rows - 1U) * image->stride[i] + row_bytes;
    }
    if (required > image->data_size) {
        IM_LOGE("[IM_VF_H264E] input too small: size=%u required=%llu",
                (unsigned int)image->data_size, (unsigned long long)required);
        return IM_VF_ERR_INVALID_ARG;
    }
    ret = im_vf_h264e_backend_encode(encoder->backend, image, encoder->next_pts, h264_frame);
    if (ret == IM_VF_OK)
        encoder->next_pts++;
    return ret;
}

void im_vf_h264e_close(im_vf_h264e_handle_t *encoder)
{
    if (encoder) {
        im_vf_h264e_backend_close(encoder->backend);
        free(encoder);
    }
}
