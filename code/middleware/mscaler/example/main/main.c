/**
 * @file main.c
 * @brief MSCALER MID example: embedded NV12 input and configuration reuse.
 *
 * Data flow:
 *
 *   embedded 640x480 NV12 -> RAM -> MSCALER -> RAM 1280x960 NV12
 *
 * The input image is linked into the firmware. The same source and destination
 * buffer addresses are converted four times with one MID configuration. The
 * example does not access SD cards or any other storage device.
 */
#include "im_mscaler.h"

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "im_cache.h"
#include "im_error.h"
#include "im_include_bin.h"
#include "im_log.h"

IM_INCBIN(example_nv12_640x480,
          "../code/examples/resource/input_640x480_nv12.bin");

#define EXAMPLE_SRC_WIDTH       640U
#define EXAMPLE_SRC_HEIGHT      480U
#define EXAMPLE_DST_WIDTH       1280U
#define EXAMPLE_DST_HEIGHT      960U

#define EXAMPLE_SRC_Y_SIZE \
    (EXAMPLE_SRC_WIDTH * EXAMPLE_SRC_HEIGHT)
#define EXAMPLE_SRC_SIZE \
    (EXAMPLE_SRC_Y_SIZE + (EXAMPLE_SRC_Y_SIZE / 2U))
#define EXAMPLE_DST_Y_SIZE \
    (EXAMPLE_DST_WIDTH * EXAMPLE_DST_HEIGHT)
#define EXAMPLE_DST_SIZE \
    (EXAMPLE_DST_Y_SIZE + (EXAMPLE_DST_Y_SIZE / 2U))

#define EXAMPLE_FRAME_COUNT     4U

int main(void)
{
    im_mscaler_frame_t frame;
    uint8_t *src = NULL;
    uint8_t *dst = NULL;
    uint32_t frame_index;
    bool initialized = false;
    error_code_t ret;

    src = (uint8_t *)sys_cache_aligned_malloc(EXAMPLE_SRC_SIZE);
    dst = (uint8_t *)sys_cache_aligned_malloc(EXAMPLE_DST_SIZE);
    if ((src == NULL) || (dst == NULL)) {
        IM_LOGE("MSCALER example: buffer allocation failed");
        ret = IM_ERR_NO_MEMORY;
        goto cleanup;
    }

    if (example_nv12_640x480Size != EXAMPLE_SRC_SIZE) {
        IM_LOGE("MSCALER example: embedded input size=%u, expected=%u",
                (unsigned int)example_nv12_640x480Size,
                (unsigned int)EXAMPLE_SRC_SIZE);
        ret = IM_ERR_INVALID_PARAM;
        goto cleanup;
    }
    (void)memcpy(src, example_nv12_640x480Data, EXAMPLE_SRC_SIZE);
    IM_LOGI("MSCALER example: embedded input %ux%u NV12, %u bytes",
            (unsigned int)EXAMPLE_SRC_WIDTH,
            (unsigned int)EXAMPLE_SRC_HEIGHT,
            (unsigned int)example_nv12_640x480Size);

    /*
     * These are the static parameters. im_mscaler_convert() programs the
     * hardware on the first call and reuses that configuration while these
     * fields remain unchanged.
     */
    hal_mscaler_struct_init(&frame.param, &frame.frame);
    frame.param.out_fmt = HAL_MSCALER_FORMAT_NV12;
    frame.param.src_width = EXAMPLE_SRC_WIDTH;
    frame.param.src_height = EXAMPLE_SRC_HEIGHT;
    frame.param.dst_width = EXAMPLE_DST_WIDTH;
    frame.param.dst_height = EXAMPLE_DST_HEIGHT;
    frame.param.mstj.is_enabled = false;

    ret = im_mscaler_init(0U);
    if (ret != IM_OK) {
        IM_LOGE("MSCALER example: init failed ret=%d", (int)ret);
        goto cleanup;
    }
    initialized = true;

    frame.frame.src_y_addr = src;
    frame.frame.src_uv_addr = src + EXAMPLE_SRC_Y_SIZE;
    frame.frame.dst_y_addr = dst;
    frame.frame.dst_uv_addr = dst + EXAMPLE_DST_Y_SIZE;

    for (frame_index = 0U; frame_index < EXAMPLE_FRAME_COUNT; frame_index++) {
        ret = im_mscaler_convert(&frame);
        if (ret != IM_OK) {
            IM_LOGE("MSCALER example: frame %u failed ret=%d",
                    (unsigned int)frame_index, (int)ret);
            goto cleanup;
        }

        IM_LOGI("MSCALER example: frame=%u done",
                (unsigned int)frame_index);
    }

    IM_LOGI("MSCALER example: %ux%u -> %ux%u, %u frames done, "
            "configuration reused",
            (unsigned int)EXAMPLE_SRC_WIDTH,
            (unsigned int)EXAMPLE_SRC_HEIGHT,
            (unsigned int)EXAMPLE_DST_WIDTH,
            (unsigned int)EXAMPLE_DST_HEIGHT,
            (unsigned int)EXAMPLE_FRAME_COUNT);

cleanup:
    if (initialized) {
        error_code_t deinit_ret = im_mscaler_deinit();
        if ((ret == IM_OK) && (deinit_ret != IM_OK)) {
            ret = deinit_ret;
        }
    }
    sys_cache_free(dst);
    sys_cache_free(src);

    if (ret != IM_OK) {
        IM_LOGE("MSCALER example: exit ret=%d", (int)ret);
    }
    return (int)ret;
}
