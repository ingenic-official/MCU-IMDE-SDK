#include <limits.h>
#include <malloc.h>
#include <stdlib.h>
#include <string.h>

#include "im_vf_h264e_backend.h"
#include "im_log.h"
#include "minih264e.h"

typedef struct {
    H264E_persist_t *persist;
    H264E_scratch_t *scratch;
    int qp;
} im_vf_h264e_minih264e_t;

static void im_vf_h264e_minih264e_nalu(const unsigned char *data, int size,
                                       void *token)
{
    im_vf_h264_frame_t *frame = token;

    if (size > 0) {
        frame->nal_count++;
        if ((data[0] & 0x1fU) == 5U)  /* IDR slice */
            frame->keyframe = true;
    }
}

int im_vf_h264e_backend_open(const im_vf_h264e_cfg_t *cfg, void **encoder,
                             im_vf_image_t *image, bool low_memory)
{
    im_vf_h264e_minih264e_t *ctx;
    H264E_create_param_t param = {0};
    uint64_t mb_width = ((uint64_t)cfg->width + 15U) / 16U;
    uint64_t mb_height = ((uint64_t)cfg->height + 15U) / 16U;
    int persist_size, scratch_size, status, ret;

    (void)image;
    *encoder = NULL;
    if (cfg->format != IM_VF_FMT_I420 ||
        cfg->entropy_mode != IM_VF_H264_ENTROPY_CAVLC || low_memory) {
        IM_LOGE("[IM_VF_H264E] minih264e requires I420, CAVLC and normal input");
        return IM_VF_ERR_NOT_SUPPORTED;
    }
    /* The library uses signed 16-bit quarter-pixel coordinates and tops out at level 5.1. */
    if (cfg->qp < 10U || cfg->gop > INT_MAX ||
        mb_width * 64U > INT16_MAX || mb_height * 64U > INT16_MAX ||
        mb_width * mb_height > 36864U) {
        IM_LOGE("[IM_VF_H264E] minih264e size, QP or GOP out of range");
        return IM_VF_ERR_INVALID_ARG;
    }

    param.width = (int)cfg->width;
    param.height = (int)cfg->height;
    param.gop = cfg->gop ? (int)cfg->gop : 30;
    param.const_input_flag = 1;
    status = H264E_sizeof(&param, &persist_size, &scratch_size);
    if (status != H264E_STATUS_SUCCESS || persist_size <= 0 || scratch_size <= 0) {
        IM_LOGE("[IM_VF_H264E] minih264e sizeof failed: %d", status);
        return IM_VF_ERR_INVALID_ARG;
    }

    ctx = calloc(1, sizeof(*ctx));
    if (!ctx)
        return IM_VF_ERR_NO_MEMORY;
    ctx->persist = memalign(64U, (size_t)persist_size);
    ctx->scratch = memalign(64U, (size_t)scratch_size);
    if (!ctx->persist || !ctx->scratch) {
        ret = IM_VF_ERR_NO_MEMORY;
        goto failed;
    }
    memset(ctx->persist, 0, (size_t)persist_size);
    memset(ctx->scratch, 0, (size_t)scratch_size);

    status = H264E_init(ctx->persist, &param);
    if (status != H264E_STATUS_SUCCESS) {
        IM_LOGE("[IM_VF_H264E] minih264e init failed: %d", status);
        ret = IM_VF_ERR_INIT;
        goto failed;
    }
    ctx->qp = cfg->qp;
    *encoder = ctx;
    return IM_VF_OK;

failed:
    im_vf_h264e_backend_close(ctx);
    return ret;
}

int im_vf_h264e_backend_encode(void *encoder, const im_vf_image_t *image,
                               int64_t pts, im_vf_h264_frame_t *h264_frame)
{
    im_vf_h264e_minih264e_t *ctx = encoder;
    im_vf_h264_frame_t frame = {.pts = pts, .dts = pts};
    H264E_run_param_t param = {
        .encode_speed = H264E_SPEED_BALANCED,
        .frame_type = H264E_FRAME_TYPE_DEFAULT,
        .qp_min = ctx->qp,
        .qp_max = ctx->qp,
        .nalu_callback = im_vf_h264e_minih264e_nalu,
        .nalu_callback_token = &frame,
    };
    H264E_io_yuv_t input;
    unsigned char *data;
    int size, status;

    for (unsigned int i = 0; i < 3U; i++) {
        input.yuv[i] = image->vaddr[i];
        input.stride[i] = (int)image->stride[i];
    }
    status = H264E_encode(ctx->persist, ctx->scratch, &param, &input, &data, &size);
    if (status != H264E_STATUS_SUCCESS || size <= 0) {
        IM_LOGE("[IM_VF_H264E] minih264e encode failed: %d", status);
        return IM_VF_ERR_DRIVER;
    }
    frame.data = data;
    frame.size = (uint32_t)size;
    *h264_frame = frame;
    return IM_VF_OK;
}

void im_vf_h264e_backend_close(void *encoder)
{
    im_vf_h264e_minih264e_t *ctx = encoder;

    free(ctx->scratch);
    free(ctx->persist);
    free(ctx);
}
