#include <errno.h>
#include <malloc.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ivs_common.h"
#include "face_app.h"
#include "face_reg_core.h"
#include "face_reg_image.h"
#include "face_alg.h"
#include "face_internal.h"
#include "im_log.h"
#include "im_vf_jpegd.h"

#define FACE_REG_IMAGE_MIN_WIDTH 320
#define FACE_REG_IMAGE_MIN_HEIGHT 240
#define FACE_REG_IMAGE_MAX_WIDTH 1280
#define FACE_REG_IMAGE_MAX_HEIGHT 720

static int im_face_reg_image_validate_meta(const im_vf_jpegd_info_t *meta)
{
    if (!meta || meta->width == 0U || meta->height == 0U) {
        return IM_FACE_REG_ERR_IMAGE_INFO_INVALID;
    }

    if (((uint64_t)meta->width * meta->height) < (FACE_REG_IMAGE_MIN_WIDTH * FACE_REG_IMAGE_MIN_HEIGHT)) {
        return IM_FACE_REG_ERR_IMAGE_TOO_SMALL;
    }

    if (((uint64_t)meta->width * meta->height) > (FACE_REG_IMAGE_MAX_WIDTH * FACE_REG_IMAGE_MAX_HEIGHT)) {
        return IM_FACE_REG_ERR_IMAGE_TOO_LARGE;
    }

    return IM_FACE_REG_OK;
}

int im_face_reg_image_open(im_face_reg_image_ctx_t *ctx)
{
    if (!ctx) {
        return -EINVAL;
    }

    memset(ctx, 0, sizeof(*ctx));
    if (im_vf_jpegd_init() != IM_VF_OK) {
        return -EIO;
    }

    ctx->inited = true;
    return 0;
}

void im_face_reg_image_close(im_face_reg_image_ctx_t *ctx)
{
    if (!ctx || !ctx->inited) {
        return;
    }

    free(ctx->nv12_buf);
    im_vf_jpegd_deinit();
    memset(ctx, 0, sizeof(*ctx));
}

int im_face_reg_image_one(im_face_reg_image_ctx_t *ctx,
                          const im_face_reg_image_request_t *req,
                          im_face_reg_image_result_t *res)
{
    IMPIVSInterface *interface = im_face_alg_get_interface();
    rec_handle_t *rec_handle = im_face_alg_get_rec_handle();
    im_vf_image_t image = {0};
    facecap_param_output_t *result = NULL;
    im_vf_jpegd_info_t meta;
    IVSFrame frame;
    int ret;
    int max_area = 0;
    int face_index = -1;
    int valid_face_count = 0;
    im_face_reg_status_t status = IM_FACE_REG_OK;

    if (res) {
        memset(res, 0, sizeof(*res));
        res->status = IM_FACE_REG_ERR_INVALID_PARAM;
    }

    if (!ctx || !ctx->inited || !req || !res || !req->image_data || req->image_len == 0) {
        return IM_FACE_REG_ERR_INVALID_PARAM;
    }

    if (!im_face_reg_busy()) {
        res->status = IM_FACE_REG_ERR_BUSY;
        return res->status;
    }

    if (!im_face_app_ready() || !interface || !rec_handle) {
        res->status = IM_FACE_REG_ERR_NOT_READY;
        return res->status;
    }

    if (req->image_type != IMAGE_TYPE_JPEG) {
        res->status = IM_FACE_REG_ERR_SOURCE_UNSUPPORTED;
        return res->status;
    }

    if (!req->name || !req->name[0]) {
        res->status = IM_FACE_REG_ERR_INVALID_PARAM;
        return res->status;
    }

    ret = im_vf_jpegd_get_info(req->image_data, req->image_len, IM_VF_FMT_NV12, &meta);
    if (ret != IM_VF_OK) {
        res->status = IM_FACE_REG_ERR_IMAGE_INFO_INVALID;
        return res->status;
    }

    res->image_width = meta.width;
    res->image_height = meta.height;

    status = im_face_reg_image_validate_meta(&meta);
    if (status != IM_FACE_REG_OK) {
        res->status = status;
        return status;
    }

    if (meta.output_size == 0U || meta.alignment == 0U) {
        res->status = IM_FACE_REG_ERR_SOURCE_DECODE;
        return res->status;
    }

    /* Reuse this session's image storage until a larger input needs more capacity. */
    if (ctx->nv12_cap < meta.output_size) {
        free(ctx->nv12_buf);
        ctx->nv12_buf = memalign(meta.alignment, meta.output_size);
        ctx->nv12_cap = ctx->nv12_buf ? meta.output_size : 0U;
        if (ctx->nv12_buf == NULL) {
            res->status = IM_FACE_REG_ERR_SOURCE_DECODE;
            return res->status;
        }
    }

    image.vaddr[0] = ctx->nv12_buf;
    image.format = IM_VF_FMT_NV12;
    ret = im_vf_jpegd_decode(req->image_data, req->image_len, &image, ctx->nv12_cap);
    if (ret != IM_VF_OK) {
        res->status = IM_FACE_REG_ERR_SOURCE_DECODE;
        return res->status;
    }

    memset(&frame, 0, sizeof(frame));
    frame.data = image.vaddr[0];
    frame.width = image.width;
    frame.height = image.height;
    frame.pixfmt = 0;
    frame.timeStamp = 0;

    ret = im_face_alg_detect(interface, &frame, (void **)&result);
    if (ret < 0 || !result) {
        res->status = IM_FACE_REG_ERR_FACE_DETECT;
        return res->status;
    }

    {
        facecap_param_output_t *r = (facecap_param_output_t *)result;

        for (int i = 0; i < r->count; ++i) {
            int current_area;

            /* A head box must not count as a valid face or enter the picture registration flow. */
            if (r->face[i].class_id != 0) {
                continue;
            }

            if (!r->face[i].face_state_quality) {
                continue;
            }

            valid_face_count++;
            current_area = (r->face[i].show_box.br.x - r->face[i].show_box.ul.x) *
                           (r->face[i].show_box.br.y - r->face[i].show_box.ul.y);
            if (face_index == -1 || current_area > max_area) {
                max_area = current_area;
                face_index = i;
            }
        }

        res->valid_face_count = valid_face_count;

        if ((req->flags & IM_FACE_REG_IMAGE_F_REQUIRE_SINGLE_FACE) && valid_face_count != 1) {
            status = IM_FACE_REG_ERR_NO_VALID_FACE;
            goto out;
        }

        if (face_index == -1) {
            status = IM_FACE_REG_ERR_NO_VALID_FACE;
            goto out;
        }

        if (r->face[face_index].confidence < FACE_REG_CONF_TH ||
            r->face[face_index].blur_score < FACE_REG_BLUR_TH ||
            fabsf(r->face[face_index].face_pose_res.yaw) > FACE_REG_YAW_TH ||
            fabsf(r->face[face_index].face_pose_res.pitch) > FACE_REG_PITCH_TH ||
            fabsf(r->face[face_index].face_pose_res.roll) > FACE_REG_ROLL_TH) {
            status = IM_FACE_REG_ERR_NO_VALID_FACE;
            goto out;
        }

        {
            fr_core_feature_t fr_output = {0};

            ret = im_face_alg_feature(rec_handle,
                                      r->face[face_index],
                                      (uint8_t *)frame.data,
                                      &fr_output);
            if (ret < 0) {
                status = IM_FACE_REG_ERR_FEATURE_EXTRACT;
                goto out;
            }

            if (im_face_reg_find_duplicate(fr_output.emb, &res->duplicate_feature)) {
                status = IM_FACE_REG_ERR_DUPLICATE;
                goto out;
            }

            ret = im_face_reg_commit_feature(req->name,
                                             req->group_id,
                                             fr_output.emb,
                                             &res->saved_feature,
                                             &res->duplicate_feature);
            if (ret != IM_FACE_REG_OK) {
                status = ret;
                goto out;
            }
        }
    }

out:
    if (result) {
        ret = interface->releaseResult(interface, (void **)&result);
        if (ret < 0) {
            IM_LOGE("releaseResult error\n");
        }
    }

    res->status = status;
    return status;
}
