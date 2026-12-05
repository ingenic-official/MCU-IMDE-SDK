#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>
#include <x264.h>

#include "im_vf_h264e_backend.h"
#include "im_log.h"

typedef struct {
    x264_t *encoder;
    uint8_t *storage;
    im_vf_image_t input;
} im_vf_h264e_x264_t;

/* Keep the tested 8-bit NV12 layout: 32-pixel borders and 16-byte alignment. */
static int im_vf_h264e_input_alloc(im_vf_h264e_x264_t *ctx,
                                  const im_vf_h264e_cfg_t *cfg)
{
    uint32_t stride = (((cfg->width + 15U) & ~15U) + 64U + 15U) & ~15U;
    uint32_t lines = (cfg->height + 15U) & ~15U;
    uint64_t y_size, uv_size, size;

    if (!(stride & 1023U))
        stride += 16U;
    y_size = (uint64_t)stride * (lines + 64U);
    uv_size = (uint64_t)stride * (lines / 2U + 32U);
    if (!(y_size & 1023U))
        y_size += 128U;
    size = y_size + uv_size;
    if (size > SIZE_MAX || (uint64_t)stride * cfg->height * 3U / 2U > UINT32_MAX) {
        IM_LOGE("[IM_VF_H264E] input buffer size overflow");
        return IM_VF_ERR_INVALID_ARG;
    }
    ctx->storage = memalign(16, (size_t)size);
    if (!ctx->storage) {
        IM_LOGE("[IM_VF_H264E] input alloc failed: size=%llu", (unsigned long long)size);
        return IM_VF_ERR_NO_MEMORY;
    }
    memset(ctx->storage, 0, (size_t)size);
    ctx->input.width = cfg->width;
    ctx->input.height = cfg->height;
    ctx->input.format = IM_VF_FMT_NV12;
    ctx->input.stride[0] = ctx->input.stride[1] = stride;
    ctx->input.vaddr[0] = ctx->storage + (size_t)stride * 32U + 32U;
    ctx->input.vaddr[1] = ctx->storage + (size_t)y_size + (size_t)stride * 16U + 32U;
    ctx->input.data_size = (uint32_t)((uint64_t)stride * cfg->height * 3U / 2U);
    return IM_VF_OK;
}

static void im_vf_h264e_x264_param_init(x264_param_t *param,
                                       const im_vf_h264e_cfg_t *cfg,
                                       bool low_memory)
{
    x264_param_default(param);
    param->i_width = (int)cfg->width;
    param->i_height = (int)cfg->height;
    param->i_csp = cfg->format == IM_VF_FMT_I420 ? X264_CSP_I420 : X264_CSP_NV12;
    param->i_bitdepth = 8;
    param->b_external_fenc = low_memory;
    param->i_fps_num = (uint32_t)((double)cfg->fps * 1000.0 + 0.5);
    param->i_fps_den = 1000;
    param->b_annexb = 1;
    param->b_repeat_headers = 1;
    param->i_threads = 1;
    param->i_bframe = 0;
    param->i_frame_reference = 1;
    param->i_scenecut_threshold = 0;
    param->b_cabac = cfg->entropy_mode == IM_VF_H264_ENTROPY_CABAC;
    if (cfg->gop) {
        param->i_keyint_max = (int)cfg->gop;
    } else if (low_memory) {
        param->i_keyint_max = 1;
    } else {
        param->i_keyint_max = 30;
    }
    param->i_keyint_min = 1;
    param->analyse.i_subpel_refine = 0;
    param->analyse.i_trellis = 0;
    param->rc.i_rc_method = X264_RC_CQP;
    param->rc.i_qp_constant = cfg->qp;
    param->rc.i_lookahead = 0;
    param->rc.b_mb_tree = 0;
    param->i_bframe_adaptive = X264_B_ADAPT_NONE;
    x264_param_apply_profile(param, "main");
    /* Fixed-rate synchronous input avoids extra queued/lowres analysis frames. */
    param->b_vfr_input = 0;
    param->i_sync_lookahead = 0;
    param->analyse.i_weighted_pred = X264_WEIGHTP_NONE;
}

int im_vf_h264e_backend_open(const im_vf_h264e_cfg_t *cfg, void **encoder,
                            im_vf_image_t *image, bool low_memory)
{
    im_vf_h264e_x264_t *ctx;
    x264_param_t param;
    int ret;

    *encoder = NULL;
    ctx = calloc(1, sizeof(*ctx));
    if (!ctx) {
        IM_LOGE("[IM_VF_H264E] x264 context alloc failed");
        return IM_VF_ERR_NO_MEMORY;
    }
    if (low_memory) {
        ret = im_vf_h264e_input_alloc(ctx, cfg);
        if (ret != IM_VF_OK)
            goto failed;
    }
    im_vf_h264e_x264_param_init(&param, cfg, low_memory);

    ctx->encoder = x264_encoder_open(&param);
    if (!ctx->encoder) {
        IM_LOGE("[IM_VF_H264E] x264 open failed");
        ret = IM_VF_ERR_DRIVER;
        goto failed;
    }
    *encoder = ctx;
    if (low_memory)
        *image = ctx->input;
    return IM_VF_OK;

failed:
    free(ctx->storage);
    free(ctx);
    return ret;
}

int im_vf_h264e_backend_encode(void *encoder, const im_vf_image_t *image,
                               int64_t pts, im_vf_h264_frame_t *h264_frame)
{
    im_vf_h264e_x264_t *ctx = encoder;
    x264_picture_t input, output;
    x264_nal_t *nals;
    int nal_count;
    int size;

    if (ctx->storage &&
        (image->vaddr[0] != ctx->input.vaddr[0] ||
         image->vaddr[1] != ctx->input.vaddr[1] ||
         image->stride[0] != ctx->input.stride[0] ||
         image->stride[1] != ctx->input.stride[1])) {
        IM_LOGE("[IM_VF_H264E] low_memory input planes/strides changed");
        return IM_VF_ERR_INVALID_ARG;
    }
    x264_picture_init(&input);
    input.i_pts = pts;
    input.img.i_csp = image->format == IM_VF_FMT_I420 ? X264_CSP_I420 : X264_CSP_NV12;
    input.img.i_plane = image->format == IM_VF_FMT_I420 ? 3 : 2;
    for (int i = 0; i < input.img.i_plane; i++) {
        input.img.plane[i] = image->vaddr[i];
        input.img.i_stride[i] = (int)image->stride[i];
    }
    x264_picture_init(&output);
    size = x264_encoder_encode(ctx->encoder, &nals, &nal_count, &input, &output);
    if (size <= 0) {
        IM_LOGE("[IM_VF_H264E] x264 encode failed: ret=%d", size);
        return IM_VF_ERR_DRIVER;
    }
    /* x264 guarantees contiguous payloads for all returned NAL units. */
    h264_frame->data = nals[0].p_payload;
    h264_frame->size = (uint32_t)size;
    h264_frame->nal_count = (uint32_t)nal_count;
    h264_frame->pts = output.i_pts;
    h264_frame->dts = output.i_dts;
    h264_frame->keyframe = output.b_keyframe != 0;
    return IM_VF_OK;
}

void im_vf_h264e_backend_close(void *encoder)
{
    im_vf_h264e_x264_t *ctx = encoder;

    x264_encoder_close(ctx->encoder);
    free(ctx->storage);
    free(ctx);
}
