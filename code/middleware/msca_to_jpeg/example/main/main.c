/**
 * @file main.c
 * @brief MSCALER to JPEGE MID example with embedded NV12 input.
 *
 * Data flow:
 *
 *   embedded 640x480 NV12
 *       -> MSCALER -> 1280x960 NV12 intermediate buffer
 *       -> JPEGE   -> JPEG bitstream
 *
 * Both image sizes are MCU aligned for the NV12 linked path, so the source can
 * be used without an extra padding step. Both the input image and encoded JPEG
 * result stay in RAM.
 */
#include "im_msca_to_jpeg.h"

#include <malloc.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "im_error.h"
#include "im_include_bin.h"
#include "im_log.h"

IM_INCBIN(example_nv12_640x480,
          "../code/examples/resource/input_640x480_nv12.bin");

#define EXAMPLE_ALIGN               256U
#define EXAMPLE_SRC_WIDTH           640U
#define EXAMPLE_SRC_HEIGHT          480U
#define EXAMPLE_DST_WIDTH           1280U
#define EXAMPLE_DST_HEIGHT          960U
#define EXAMPLE_SRC_Y_SIZE \
    (EXAMPLE_SRC_WIDTH * EXAMPLE_SRC_HEIGHT)
#define EXAMPLE_SRC_SIZE \
    (EXAMPLE_SRC_Y_SIZE + (EXAMPLE_SRC_Y_SIZE / 2U))
#define EXAMPLE_DST_Y_SIZE \
    (EXAMPLE_DST_WIDTH * EXAMPLE_DST_HEIGHT)
#define EXAMPLE_DST_SIZE \
    (EXAMPLE_DST_Y_SIZE + (EXAMPLE_DST_Y_SIZE / 2U))
#define EXAMPLE_JPEG_SIZE           (1024U * 1024U)

#define EXAMPLE_MSCALER_TIMEOUT_MS  3000U
#define EXAMPLE_JPEGE_TIMEOUT_MS    5000U

int main(void)
{
    im_msca_to_jpeg_job_t job;
    im_msca_to_jpeg_frame_t frame;
    uint8_t *src = NULL;
    uint8_t *scaled = NULL;
    uint8_t *jpeg = NULL;
    bool initialized = false;
    error_code_t ret;

    src = (uint8_t *)memalign(EXAMPLE_ALIGN, EXAMPLE_SRC_SIZE);
    scaled = (uint8_t *)memalign(EXAMPLE_ALIGN, EXAMPLE_DST_SIZE);
    jpeg = (uint8_t *)memalign(EXAMPLE_ALIGN, EXAMPLE_JPEG_SIZE);
    if ((src == NULL) || (scaled == NULL) || (jpeg == NULL)) {
        IM_LOGE("MSCA to JPEGE example: buffer allocation failed");
        ret = IM_ERR_NO_MEMORY;
        goto cleanup;
    }
    (void)memcpy(src, example_nv12_640x480Data, EXAMPLE_SRC_SIZE);

    im_msca_to_jpeg_struct_init(&job, &frame);
    job.src_width = EXAMPLE_SRC_WIDTH;
    job.src_height = EXAMPLE_SRC_HEIGHT;
    job.dst_width = EXAMPLE_DST_WIDTH;
    job.dst_height = EXAMPLE_DST_HEIGHT;
    job.qp = 60U;

    frame.src_y_addr = src;
    frame.src_uv_addr = src + EXAMPLE_SRC_Y_SIZE;
    frame.dst_y_addr = scaled;
    frame.dst_uv_addr = scaled + EXAMPLE_DST_Y_SIZE;
    frame.dst_jpeg_addr = jpeg;
    frame.dst_jpeg_size = EXAMPLE_JPEG_SIZE;

    IM_LOGI("MSCA to JPEGE example: embedded NV12 %ux%u -> %ux%u, QP=%u",
            (unsigned int)EXAMPLE_SRC_WIDTH,
            (unsigned int)EXAMPLE_SRC_HEIGHT,
            (unsigned int)EXAMPLE_DST_WIDTH,
            (unsigned int)EXAMPLE_DST_HEIGHT,
            (unsigned int)job.qp);

    ret = im_msca_to_jpeg_init(EXAMPLE_MSCALER_TIMEOUT_MS,
                               EXAMPLE_JPEGE_TIMEOUT_MS);
    if (ret == IM_OK) {
        ret = im_msca_to_jpeg_set_configure(&job);
    }
    if (ret != IM_OK) {
        IM_LOGE("MSCA to JPEGE example: init failed ret=%d", (int)ret);
        goto cleanup;
    }
    initialized = true;

    ret = im_msca_to_jpeg_convert(&frame);
    if (ret != IM_OK) {
        IM_LOGE("MSCA to JPEGE example: convert failed ret=%d", (int)ret);
        goto cleanup;
    }

    IM_LOGI("MSCA to JPEGE example: converted JPEG size=%u",
            (unsigned int)frame.output_size);

cleanup:
    if (initialized) {
        error_code_t deinit_ret = im_msca_to_jpeg_deinit();
        if ((ret == IM_OK) && (deinit_ret != IM_OK)) {
            ret = deinit_ret;
        }
    }
    free(jpeg);
    free(scaled);
    free(src);

    if (ret != IM_OK) {
        IM_LOGE("MSCA to JPEGE example: exit ret=%d", (int)ret);
    }
    return (int)ret;
}
