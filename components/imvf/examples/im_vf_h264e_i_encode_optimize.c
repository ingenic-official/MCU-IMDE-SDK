/*
 * Encode one 720p I420 image as 30 I-frames and save only the last frame.
 * Fill the encoder-owned NV12 input directly; shared main initializes storage.
 */
#include <stdint.h>
#include <dfs_posix.h>
#include <os/os.h>
#include <im_log.h>

#include "im_vf_example.h"
#include "im_vf_h264e.h"

/* Load this image once; encoding does not read it from the SD card again. */
#define INPUT_FILE      "/mscblk1p0/ui_720p.yuv"

#define FRAME_WIDTH     1280
#define FRAME_HEIGHT    720
#define QP_CONSTANT     26
#define FRAME_COUNT     30      /* Stop after encoding 30 frames. */
#define OUTPUT_H264     "/mscblk1p0/x264_ui.h264"  /* Final encoded frame output. */

static const im_vf_h264e_cfg_t cfg = {
    .width = FRAME_WIDTH,
    .height = FRAME_HEIGHT,
    .format = IM_VF_FMT_NV12,
    .fps = 10.0f,
    .qp = QP_CONSTANT,
    .entropy_mode = IM_VF_H264_ENTROPY_CAVLC,
};

static void i420_uv_to_nv12(const uint8_t *u, const uint8_t *v,
                            uint8_t *uv, int width)
{
    int x;

    for (x = 0; x < width / 2; x++) {
        uv[2 * x] = u[x];
        uv[2 * x + 1] = v[x];
    }
}

/* Read exactly size bytes because FAT may return partial reads. */
static int read_full(int fd, void *buf, size_t size)
{
    size_t done = 0;
    char *p = (char *)buf;

    while (done < size) {
        int n = read(fd, p + done, size - done);
        if (n <= 0)
            return -1;
        done += (size_t)n;
    }
    return 0;
}

/* Write exactly size bytes because FAT may perform partial writes. */
static int write_full(int fd, const void *buf, size_t size)
{
    size_t done = 0;
    const char *p = (const char *)buf;

    while (done < size) {
        int n = write(fd, p + done, size - done);
        if (n <= 0)
            return -1;
        done += (size_t)n;
    }
    return 0;
}

static void h264e_i_encode_do(void)
{
    im_vf_h264e_handle_t *enc = NULL;
    im_vf_h264_frame_t h264_frame = {0};
    im_vf_image_t image = {0};
    uint8_t u_row[FRAME_WIDTH / 2];
    uint8_t v_row[FRAME_WIDTH / 2];
    int fd_in;
    int fd_v = -1;
    int i;
    int encoded;

    /* Fill the service-owned NV12 input directly, without a full-frame copy. */
    if (im_vf_h264e_open_low_memory(&cfg, &enc, &image) != IM_VF_OK) {
        IM_LOGE("h264e: encoder/input setup failed");
        im_vf_h264e_close(enc);
        return;
    }

    /* Read I420 rows and convert chroma into the service-owned NV12 input. */
    fd_in = open(INPUT_FILE, O_RDONLY, 0);
    if (fd_in < 0) {
        IM_LOGE("h264e: open input %s failed", INPUT_FILE);
        im_vf_h264e_close(enc);
        return;
    }
    for (i = 0; i < FRAME_HEIGHT; i++) {
        if (read_full(fd_in, (uint8_t *)image.vaddr[0] + (size_t)i * image.stride[0], FRAME_WIDTH) < 0)
            goto read_failed;
    }

    /* Read U and V sequentially through separate file descriptors. */
    fd_v = open(INPUT_FILE, O_RDONLY, 0);
    if (fd_v < 0 || lseek(fd_v, (off_t)FRAME_WIDTH * FRAME_HEIGHT * 5 / 4, SEEK_SET) < 0)
        goto read_failed;

    for (i = 0; i < FRAME_HEIGHT / 2; i++) {
        if (read_full(fd_in, u_row, sizeof(u_row)) < 0 ||
            read_full(fd_v, v_row, sizeof(v_row)) < 0)
            goto read_failed;
        i420_uv_to_nv12(u_row, v_row,
                        (uint8_t *)image.vaddr[1] + (size_t)i * image.stride[1], FRAME_WIDTH);
    }
    close(fd_v);
    close(fd_in);

    /* Single-thread all-I encoding produces one output frame per call. */
    for (encoded = 0; encoded < FRAME_COUNT; encoded++) {
        int ret = im_vf_h264e_encode_frame(enc, &image, &h264_frame);
        if (ret != IM_VF_OK || h264_frame.size == 0) {
            IM_LOGE("h264e: encode failed");
            break;
        }
    }

    /* Write only the final frame after all encoding calls succeed. */
    if (encoded == FRAME_COUNT) {
        int fd_out = open(OUTPUT_H264, O_WRONLY | O_CREAT | O_TRUNC, 0666);
        if (fd_out < 0) {
            IM_LOGE("h264e: open output %s failed", OUTPUT_H264);
        } else {
            int write_status = write_full(fd_out, h264_frame.data, h264_frame.size);

            close(fd_out);
            if (write_status < 0)
                IM_LOGE("h264e: write final stream failed");
            else
                IM_LOGI("h264e: final frame stream written to %s (%lu nals)",
                       OUTPUT_H264, (unsigned long)h264_frame.nal_count);
        }
    } else {
        IM_LOGI("h264e: only %d/%d frames encoded; final frame was not written",
               encoded, FRAME_COUNT);
    }

    im_vf_h264e_close(enc);
    return;

read_failed:
    IM_LOGE("h264e: read %s failed", INPUT_FILE);
    if (fd_v >= 0)
        close(fd_v);
    close(fd_in);
    im_vf_h264e_close(enc);
}

static void h264e_i_encode_thread(void *data)
{
    (void)data;
    os_thread_detach(NULL);
    h264e_i_encode_do();
}

int example_im_vf_h264e_i_encode_optimize_start(void)
{
    /* Allocate a 64 KB encoding thread stack. */
    if (os_thread_create("h264e_i", 64 * 1024, h264e_i_encode_thread, NULL) == NULL) {
        IM_LOGE("h264e: encode thread create failed");
        return IM_VF_ERR_NO_MEMORY;
    }
    return IM_VF_OK;
}
