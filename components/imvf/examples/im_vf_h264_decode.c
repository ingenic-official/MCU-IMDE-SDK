/* SPDX-License-Identifier: Apache-2.0 */
/*
 * Read a complete Annex B H.264 file from SD, decode it, and save I420 frames.
 * Shared main starts storage; this example starts the decode thread.
 */
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include "im_log.h"
#include "os/thread.h"

#include "im_vf_h264d.h"
#include "im_vf_example.h"

#define INPUT_FILE  "/mscblk1p0/vga.h264"
#define OUTPUT_YUV  "/mscblk1p0/vga_out.yuv"

static void h264_decode_do(void)
{
    const im_vf_h264d_config_t config = IM_VF_H264D_CONFIG_DEFAULT;
    const size_t capacity = (size_t)config.max_width * config.max_height * 3U / 2U;
    FILE *input_file = NULL;
    FILE *output_file = NULL;
    im_vf_h264d_t *decoder = NULL;
    im_vf_h264_frame_t input = {0};
    uint8_t *h264 = NULL;
    uint8_t *frame_addr = NULL;
    long h264_size = 0;
    unsigned int frames = 0;
    int success = 0;
    int ret;

    /* Load one complete test clip, up to the decoder's input limit (256 KiB). */
    input_file = fopen(INPUT_FILE, "rb");
    if (!input_file) {
        IM_LOGE("h264: open input failed errno=%d", errno);
        goto out;
    }
    if (fseek(input_file, 0, SEEK_END) != 0) {
        IM_LOGE("h264: seek input end failed errno=%d", errno);
        goto out;
    }
    h264_size = ftell(input_file);
    if (h264_size <= 0 || h264_size > (long)config.max_input_size) {
        IM_LOGE("h264: invalid input size=%ld", h264_size);
        goto out;
    }
    if (fseek(input_file, 0, SEEK_SET) != 0) {
        IM_LOGE("h264: seek input start failed errno=%d", errno);
        goto out;
    }
    h264 = malloc((size_t)h264_size);
    frame_addr = malloc(capacity);
    if (!h264 || !frame_addr) {
        IM_LOGE("h264: buffer allocation failed");
        goto out;
    }
    if (fread(h264, 1, (size_t)h264_size, input_file) != (size_t)h264_size) {
        IM_LOGE("h264: read input failed errno=%d", errno);
        goto out;
    }

    /* Create one decoder and reuse the caller-owned I420 output buffer. */
    ret = im_vf_h264d_create(&config, &decoder);
    if (ret != IM_VF_OK) {
        IM_LOGE("h264: create decoder failed ret=%d", ret);
        goto out;
    }
    output_file = fopen(OUTPUT_YUV, "wb");
    if (!output_file) {
        IM_LOGE("h264: open output failed errno=%d", errno);
        goto out;
    }

    input.data = h264;
    input.size = (uint32_t)h264_size;
    while (input.size != 0U) {
        im_vf_image_t image = {
            .vaddr = {frame_addr, NULL, NULL},
            .data_size = (uint32_t)capacity,
        };

        ret = im_vf_h264d_decode(decoder, &input, &image);
        if (ret != IM_VF_OK) {
            IM_LOGE("h264: decode failed ret=%d", ret);
            goto out;
        }
        /* Header NAL units may consume input without producing a frame. */
        if (image.data_size == 0U)
            continue;
        if (fwrite(frame_addr, 1, image.data_size, output_file) != image.data_size) {
            IM_LOGE("h264: write output failed errno=%d", errno);
            goto out;
        }
        frames++;
    }
    success = frames != 0U;
    if (!success)
        IM_LOGE("h264: no frames decoded");

out:
    im_vf_h264d_destroy(decoder);
    free(frame_addr);
    free(h264);
    if (input_file && fclose(input_file) != 0) {
        IM_LOGE("h264: close input failed errno=%d", errno);
        success = 0;
    }
    if (output_file && fclose(output_file) != 0) {
        IM_LOGE("h264: close output failed errno=%d", errno);
        success = 0;
    }
    if (success)
        IM_LOGI("h264: DONE, frames=%u, output=%s", frames, OUTPUT_YUV);
}

static void h264_decode_thread(void *unused)
{
    (void)unused;
    h264_decode_do();
}

int example_im_vf_h264_decode_start(void)
{
    /* The SDK main task has only 4 KiB; give the decoder its own stack. */
    thread_ptr_t task = os_thread_create("h264", 64U * 1024U, h264_decode_thread, NULL);
    if (!task) {
        IM_LOGE("h264: create task failed");
        return IM_VF_ERR_NO_MEMORY;
    }
    if (os_thread_detach(task) != 0) {
        IM_LOGE("h264: detach task failed");
        return IM_VF_ERR_DRIVER;
    }
    return IM_VF_OK;
}
