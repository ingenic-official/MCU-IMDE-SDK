/*
 * Encode 90 consecutive I420 frames as a complete H.264 I/P stream.
 *
 * Flow: Read I420 frames from the SD card into one reusable buffer,
 *       encode each frame with the configured GOP, and save the complete stream.
 * Integration: shared main starts storage; the example starts its worker thread.
 */
#include <stdint.h>
#include <stdlib.h>
#include <dfs_posix.h>
#include <os/os.h>
#include <im_config.h>
#include <im_log.h>
#include <im_time.h>
#include <malloc.h>

#include "im_vf_example.h"
#include "im_vf_h264e.h"

/* SD card mount point. */
#define SD_MOUNT        "/mscblk1p0"
/* Consecutive raw I420 frames, without a container header. */
#define INPUT_FILE      SD_MOUNT "/ui_720p_90f.yuv"
#define FRAME_WIDTH     1280
#define FRAME_HEIGHT    720
#define QP_CONSTANT     26
#define FRAME_COUNT     90      /* Stop after encoding 90 frames. */

#define OUTPUT_H264     SD_MOUNT "/output.h264"

static const im_vf_h264e_cfg_t cfg = {
    .width = FRAME_WIDTH,
    .height = FRAME_HEIGHT,
    .format = IM_VF_FMT_I420,
    .fps = 10.0f,
    .qp = QP_CONSTANT,
    .entropy_mode = IM_VF_H264_ENTROPY_CAVLC,
    .gop = 30,               /* 1: all-I; >1: I/P keyframe interval. */
};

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

static void h264e_encode_do(void)
{
    im_vf_h264e_handle_t *enc = NULL;
    im_vf_h264_frame_t h264_frame = {0};
    im_vf_image_t image = {
        .width = FRAME_WIDTH,
        .height = FRAME_HEIGHT,
        .format = IM_VF_FMT_I420,
        .stride = {FRAME_WIDTH, FRAME_WIDTH / 2, FRAME_WIDTH / 2},
        .data_size = FRAME_WIDTH * FRAME_HEIGHT * 3U / 2U,
    };
    uint8_t *input;
    int fd_in = -1;
    int fd_out = -1;
    int i;
    int encoded = 0;
    uint64_t encode_us = 0;

    if (access(SD_MOUNT, F_OK) != 0) {
        IM_LOGE("h264e: %s not mounted", SD_MOUNT);
        return;
    }

    /* Allocate one caller-owned I420 image; the service owns encoder storage. */
#if defined(CONFIG_IMVF_H264E_BACKEND_MINIH264E)
    input = memalign(256U, image.data_size);
#else
    input = malloc(image.data_size);
#endif
    if (!input) {
        IM_LOGE("h264e: picture alloc failed");
        return;
    }
    image.vaddr[0] = input;
    image.vaddr[1] = input + FRAME_WIDTH * FRAME_HEIGHT;
    image.vaddr[2] = input + FRAME_WIDTH * FRAME_HEIGHT * 5U / 4U;

    /* Open files before allocating encoder storage. */
    fd_in = open(INPUT_FILE, O_RDONLY, 0);
    if (fd_in < 0) {
        IM_LOGE("h264e: open input %s failed", INPUT_FILE);
        goto done;
    }
    fd_out = open(OUTPUT_H264, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd_out < 0) {
        IM_LOGE("h264e: open output %s failed", OUTPUT_H264);
        goto done;
    }

    /* Open the encoder with the configuration above. */
    if (im_vf_h264e_open(&cfg, &enc) != IM_VF_OK) {
        IM_LOGE("h264e: encoder open failed");
        goto done;
    }

    /* Encode and save one frame per call. */
    for (i = 0; i < FRAME_COUNT; i++) {
        uint64_t frame_start_us;
        int ret;

        if (read_full(fd_in, input, image.data_size) < 0) {
            IM_LOGE("h264e: read input frame %d failed", i + 1);
            goto done;
        }
        frame_start_us = sys_time_get_us();
        ret = im_vf_h264e_encode_frame(enc, &image, &h264_frame);
        encode_us += sys_time_get_us() - frame_start_us;
        if (ret != IM_VF_OK) {
            IM_LOGE("h264e: encode failed");
            goto done;
        }
        /* Consume the borrowed frame before the next encode call. */
        if (write_full(fd_out, h264_frame.data, h264_frame.size) < 0) {
            IM_LOGE("h264e: write stream failed");
            goto done;
        }
        encoded++;
    }

    if (close(fd_out) < 0) {
        fd_out = -1;
        IM_LOGE("h264e: close output failed");
        goto done;
    }
    fd_out = -1;
    if (encoded == FRAME_COUNT) {
        IM_LOGI("h264e: complete stream written to %s (%d frames, encode %.2f fps)",
                OUTPUT_H264, encoded,
                encode_us ? (double)encoded * 1000000.0 / encode_us : 0.0);
    } else {
        IM_LOGE("h264e: only %d/%d frames encoded", encoded, FRAME_COUNT);
    }

done:
    if (fd_in >= 0)
        close(fd_in);
    if (fd_out >= 0)
        close(fd_out);
    im_vf_h264e_close(enc);
    free(input);
}

static void h264e_encode_thread(void *data)
{
    (void)data;
    os_thread_detach(NULL);
    h264e_encode_do();
    os_thread_delete(NULL);
}

int example_im_vf_h264e_encode_normal_start(void)
{
    /* Allocate a 64 KB encoding thread stack. */
    if (os_thread_create("h264e", 65536, h264e_encode_thread, NULL) == NULL) {
        IM_LOGE("h264e: encode thread create failed");
        return IM_VF_ERR_NO_MEMORY;
    }
    return IM_VF_OK;
}
