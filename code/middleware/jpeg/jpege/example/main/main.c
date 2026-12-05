/**
 * @file main.c
 * @brief JPEGE MID example: configuration reuse and per-frame QP update.
 *
 * Data flow:
 *
 *   embedded 640x480 NV12 -> RAM -> JPEGE -> JPEG bitstream in RAM
 *
 * The input image is linked into the firmware. The example runs two cases:
 *
 *   reuse:     encode two frames with the same job. The first encode configures
 *              the sequence and the second reuses it.
 *   shadow_qp: keep the job unchanged, then update QP from 30 to 60 through
 *              frame.shadow before the second encode.
 *
 * No SD card or other storage device is accessed.
 */
#include "im_jpege.h"

#include <malloc.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "im_error.h"
#include "im_include_bin.h"
#include "im_log.h"

IM_INCBIN(example_nv12_640x480,
          "../code/examples/resource/input_640x480_nv12.bin");

#define EXAMPLE_JPEGE_ALIGN             256U
#define EXAMPLE_JPEGE_SRC_WIDTH         640U
#define EXAMPLE_JPEGE_SRC_HEIGHT        480U
#define EXAMPLE_JPEGE_SRC_Y_SIZE \
    (EXAMPLE_JPEGE_SRC_WIDTH * EXAMPLE_JPEGE_SRC_HEIGHT)
#define EXAMPLE_JPEGE_SRC_SIZE \
    (EXAMPLE_JPEGE_SRC_Y_SIZE + (EXAMPLE_JPEGE_SRC_Y_SIZE / 2U))
#define EXAMPLE_JPEGE_DST_SIZE          (1024U * 1024U)

#define EXAMPLE_JPEGE_REUSE_FRAMES      2U
#define EXAMPLE_JPEGE_QP                30U
#define EXAMPLE_JPEGE_QP_UPDATED        60U

static void example_make_job(im_jpege_job_t *job, im_jpege_frame_t *frame)
{
    im_jpege_struct_init(job, frame);

    job->param.width = EXAMPLE_JPEGE_SRC_WIDTH;
    job->param.height = EXAMPLE_JPEGE_SRC_HEIGHT;
    job->param.pix_format = HAL_JPEGE_PIX_FMT_NV12;
    job->param.qp = EXAMPLE_JPEGE_QP;
    job->config.start_auto = false;
    job->config.codec.qt_mode = HAL_JPEGE_QT_MODE_HARD;
    job->config.codec.qt_table = HAL_JPEGE_QT_TABLE_1;
}

static error_code_t example_run_reuse(im_jpege_job_t *job,
                                      im_jpege_frame_t *frame)
{
    uint32_t frame_index;
    error_code_t ret;

    frame->shadow.type = IM_JPEGE_SHADOW_NONE;

    for (frame_index = 0U;
         frame_index < EXAMPLE_JPEGE_REUSE_FRAMES;
         frame_index++) {
        ret = im_jpege_encode(job, frame);
        if (ret != IM_OK) {
            IM_LOGE("JPEGE example: reuse frame %u failed ret=%d",
                    (unsigned int)frame_index, (int)ret);
            return ret;
        }

        IM_LOGI("JPEGE example: case=reuse frame=%u qp=%u size=%u",
                (unsigned int)frame_index,
                (unsigned int)job->param.qp,
                (unsigned int)frame->hal_frame.output_size);
    }

    return IM_OK;
}

static error_code_t example_run_shadow_qp(im_jpege_job_t *job,
                                          im_jpege_frame_t *frame)
{
    error_code_t ret;

    frame->shadow.type = IM_JPEGE_SHADOW_NONE;
    ret = im_jpege_encode(job, frame);
    if (ret != IM_OK) {
        IM_LOGE("JPEGE example: shadow_qp base frame failed ret=%d", (int)ret);
        return ret;
    }
    IM_LOGI("JPEGE example: case=shadow_qp frame=0 qp=%u size=%u",
            (unsigned int)job->param.qp,
            (unsigned int)frame->hal_frame.output_size);

    /*
     * The job remains unchanged. This shadow update changes the hardware QP for
     * the next frame without reconfiguring the whole JPEGE sequence.
     */
    frame->shadow.type = IM_JPEGE_SHADOW_QP;
    frame->shadow.timing = HAL_JPEGE_SHADOW_NEXT_START;
    frame->shadow.value = EXAMPLE_JPEGE_QP_UPDATED;

    ret = im_jpege_encode(job, frame);
    if (ret != IM_OK) {
        IM_LOGE("JPEGE example: shadow_qp updated frame failed ret=%d",
                (int)ret);
        return ret;
    }
    IM_LOGI("JPEGE example: case=shadow_qp frame=1 qp=%u size=%u",
            (unsigned int)EXAMPLE_JPEGE_QP_UPDATED,
            (unsigned int)frame->hal_frame.output_size);

    frame->shadow.type = IM_JPEGE_SHADOW_NONE;
    return IM_OK;
}

int main(void)
{
    im_jpege_job_t job;
    im_jpege_frame_t frame;
    uint8_t *src = NULL;
    uint8_t *dst = NULL;
    bool initialized = false;
    error_code_t ret;

    src = (uint8_t *)memalign(EXAMPLE_JPEGE_ALIGN, EXAMPLE_JPEGE_SRC_SIZE);
    dst = (uint8_t *)memalign(EXAMPLE_JPEGE_ALIGN, EXAMPLE_JPEGE_DST_SIZE);
    if ((src == NULL) || (dst == NULL)) {
        IM_LOGE("JPEGE example: buffer allocation failed");
        ret = IM_ERR_NO_MEMORY;
        goto cleanup;
    }

    if (example_nv12_640x480Size != EXAMPLE_JPEGE_SRC_SIZE) {
        IM_LOGE("JPEGE example: embedded input size=%u, expected=%u",
                (unsigned int)example_nv12_640x480Size,
                (unsigned int)EXAMPLE_JPEGE_SRC_SIZE);
        ret = IM_ERR_INVALID_PARAM;
        goto cleanup;
    }
    (void)memcpy(src, example_nv12_640x480Data, EXAMPLE_JPEGE_SRC_SIZE);

    example_make_job(&job, &frame);
    frame.hal_frame.src_addr = src;
    frame.hal_frame.src_uv_addr = src + EXAMPLE_JPEGE_SRC_Y_SIZE;
    frame.hal_frame.dst_addr = dst;
    frame.hal_frame.dst_buf_size = EXAMPLE_JPEGE_DST_SIZE;

    IM_LOGI("JPEGE example: embedded input %ux%u NV12, %u bytes",
            (unsigned int)EXAMPLE_JPEGE_SRC_WIDTH,
            (unsigned int)EXAMPLE_JPEGE_SRC_HEIGHT,
            (unsigned int)example_nv12_640x480Size);

    ret = im_jpege_init(0U);
    if (ret != IM_OK) {
        IM_LOGE("JPEGE example: init failed ret=%d", (int)ret);
        goto cleanup;
    }
    initialized = true;

    ret = example_run_reuse(&job, &frame);
    if (ret == IM_OK) {
        ret = example_run_shadow_qp(&job, &frame);
    }
    if (ret == IM_OK) {
        IM_LOGI("JPEGE example: reuse and shadow QP cases done");
    }

cleanup:
    if (initialized) {
        error_code_t deinit_ret = im_jpege_deinit();
        if ((ret == IM_OK) && (deinit_ret != IM_OK)) {
            ret = deinit_ret;
        }
    }
    free(dst);
    free(src);

    if (ret != IM_OK) {
        IM_LOGE("JPEGE example: exit ret=%d", (int)ret);
    }
    return (int)ret;
}
