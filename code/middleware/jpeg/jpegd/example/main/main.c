/**
 * @file main.c
 * @brief JPEGD MID example: format inspection and RAM decode.
 *
 * Data flow:
 *
 *   embedded baseline JPEG -> header inspection -> JPEGD -> NV12 in RAM
 *
 * The input JPEG is linked into the firmware. The example parses its header,
 * reports the image geometry, component count, sampling factors and restart
 * information, then decodes it to NV12. No storage device is accessed.
 */
#include "im_jpegd.h"

#include <malloc.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "im_error.h"
#include "im_include_bin.h"
#include "im_jpegd_parser.h"
#include "im_log.h"

IM_INCBIN(example_jpeg_320x240,
          "../code/examples/resource/input_320x240.jpg");

#define EXAMPLE_JPEGD_ALIGN         256U
#define EXAMPLE_JPEGD_WIDTH         320U
#define EXAMPLE_JPEGD_HEIGHT        240U
/* NV12 needs 1.5 bytes/pixel and YUYV needs 2 bytes/pixel. */
#define EXAMPLE_JPEGD_DST_SIZE \
    (EXAMPLE_JPEGD_WIDTH * EXAMPLE_JPEGD_HEIGHT * 2U)

#ifndef EXAMPLE_JPEGD_OUT_FORMAT
#define EXAMPLE_JPEGD_OUT_FORMAT    HAL_JPEGD_PIX_FMT_NV12
#endif

/* The parser result contains the hardware QT/Huffman tables; keep it off the
 * application task stack. */
static im_jpegd_header_parse_result_t s_parse_result;

static const char *example_format_name(hal_jpegd_pixel_format_t format)
{
    switch (format) {
    case HAL_JPEGD_PIX_FMT_NV12:
        return "NV12";
    case HAL_JPEGD_PIX_FMT_YUYV:
        return "YUYV";
    case HAL_JPEGD_PIX_FMT_Y:
        return "Y";
    default:
        return "unknown";
    }
}

int main(void)
{
    im_jpegd_job_t job;
    im_jpegd_frame_t frame;
    uint8_t *src = NULL;
    uint8_t *dst = NULL;
    uint32_t input_size = example_jpeg_320x240Size;
    bool initialized = false;
    error_code_t ret;

    src = (uint8_t *)memalign(EXAMPLE_JPEGD_ALIGN, input_size);
    if (src == NULL) {
        IM_LOGE("JPEGD example: input allocation failed");
        ret = IM_ERR_NO_MEMORY;
        goto cleanup;
    }
    (void)memcpy(src, example_jpeg_320x240Data, input_size);

    ret = im_jpegd_parse_header(src, input_size, &s_parse_result);
    if (ret != IM_OK) {
        IM_LOGE("JPEGD example: header parse failed ret=%d", (int)ret);
        goto cleanup;
    }

    if ((s_parse_result.param.width != EXAMPLE_JPEGD_WIDTH) ||
        (s_parse_result.param.height != EXAMPLE_JPEGD_HEIGHT)) {
        IM_LOGE("JPEGD example: unexpected geometry %ux%u, expected %ux%u",
                (unsigned int)s_parse_result.param.width,
                (unsigned int)s_parse_result.param.height,
                (unsigned int)EXAMPLE_JPEGD_WIDTH,
                (unsigned int)EXAMPLE_JPEGD_HEIGHT);
        ret = IM_ERR_INVALID_PARAM;
        goto cleanup;
    }

    IM_LOGI("JPEGD example: JPEG=%ux%u components=%u header=%u bytes",
            (unsigned int)s_parse_result.param.width,
            (unsigned int)s_parse_result.param.height,
            (unsigned int)s_parse_result.num_components,
            (unsigned int)s_parse_result.header_bytes);
    IM_LOGI("JPEGD example: sampling C0=%ux%u C1=%ux%u C2=%ux%u",
            (unsigned int)s_parse_result.sample_h[0U],
            (unsigned int)s_parse_result.sample_v[0U],
            (unsigned int)s_parse_result.sample_h[1U],
            (unsigned int)s_parse_result.sample_v[1U],
            (unsigned int)s_parse_result.sample_h[2U],
            (unsigned int)s_parse_result.sample_v[2U]);
    IM_LOGI("JPEGD example: restart_markers=%u interval=%u",
            (unsigned int)s_parse_result.config.re.restart_markers_en,
            (unsigned int)s_parse_result.config.re.restart_mcu_num);

    dst = (uint8_t *)memalign(EXAMPLE_JPEGD_ALIGN, EXAMPLE_JPEGD_DST_SIZE);
    if (dst == NULL) {
        IM_LOGE("JPEGD example: output allocation failed");
        ret = IM_ERR_NO_MEMORY;
        goto cleanup;
    }

    im_jpegd_job_struct_init(&job);
    job.out_format = EXAMPLE_JPEGD_OUT_FORMAT;

    (void)memset(&frame, 0, sizeof(frame));
    frame.jpeg_addr = src;
    frame.jpeg_size = input_size;
    frame.dst_y_addr = dst;
    frame.dst_buf_size = EXAMPLE_JPEGD_DST_SIZE;

    ret = im_jpegd_init(0U);
    if (ret != IM_OK) {
        IM_LOGE("JPEGD example: init failed ret=%d", (int)ret);
        goto cleanup;
    }
    initialized = true;

    ret = im_jpegd_decode(&job, &frame);
    if (ret != IM_OK) {
        IM_LOGE("JPEGD example: decode failed ret=%d", (int)ret);
        goto cleanup;
    }

    IM_LOGI("JPEGD example: decoded %ux%u to %s, output=%u bytes",
            (unsigned int)frame.width,
            (unsigned int)frame.height,
            example_format_name(job.out_format),
            (unsigned int)frame.output_size);

cleanup:
    if (initialized) {
        error_code_t deinit_ret = im_jpegd_deinit();
        if ((ret == IM_OK) && (deinit_ret != IM_OK)) {
            ret = deinit_ret;
        }
    }
    free(dst);
    free(src);

    if (ret != IM_OK) {
        IM_LOGE("JPEGD example: exit ret=%d", (int)ret);
    }
    return (int)ret;
}
