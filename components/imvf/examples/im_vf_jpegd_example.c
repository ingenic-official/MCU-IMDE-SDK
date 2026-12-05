/*
 * Decode one JPEG to the format selected by EXAMPLE_IM_VF_JPEGD_OUTPUT_FORMAT.
 * Board storage is started by main.c; wait for the input file.
 * Build: CONFIG_IMVF_BUILD_EXAMPLES=y and CONFIG_IMVF_EXAMPLE_JPEGD=y.
 * Runtime needs CONFIG_IMVF_ENABLE_JPEGD=y and CONFIG_DFS=y.
 */
#include <stdio.h>
#include <stdlib.h>
#include <malloc.h>
#include <sys/stat.h>

#include "im_log.h"
#include "im_vf_frame.h"
#include "im_vf_jpegd.h"
#include "im_vf_example.h"
#include <os/thread.h>

#define EXAMPLE_IM_VF_JPEGD_INPUT_FILE    "/mscblk1p0/jpeg_b.jpg"
#define EXAMPLE_IM_VF_JPEGD_OUTPUT_DIR    "/mscblk1p0"
#define EXAMPLE_IM_VF_JPEGD_WAIT_MS       10000U

/* Output format: NV12, NV21, YUYV, I420, RGB888, RGB565 or ARGB8888. */
#define EXAMPLE_IM_VF_JPEGD_OUTPUT_FORMAT IM_VF_FMT_RGB565

static int example_im_vf_jpegd_decode_file(void)
{
    FILE *file = NULL;
    struct stat st;
    im_vf_jpegd_info_t info = {0};
    im_vf_image_t image = {0};
    unsigned char *jpeg = NULL;
    unsigned char *output = NULL;
    size_t nread;
    long jpeg_size;
    bool initialized = false;
    int ret = IM_VF_ERR_DRIVER;
    const char *format_name = im_vf_format_name(EXAMPLE_IM_VF_JPEGD_OUTPUT_FORMAT);
    char path[128];

    IM_LOGI("jpegd: input=%s format=%s", EXAMPLE_IM_VF_JPEGD_INPUT_FILE, format_name);
    for (unsigned int wait_ms = 0; ; wait_ms += 100U) {
        file = fopen(EXAMPLE_IM_VF_JPEGD_INPUT_FILE, "rb");
        if (file)
            break;
        if (wait_ms == 0)
            IM_LOGI("jpegd: waiting for input file (up to %u ms)",
                    EXAMPLE_IM_VF_JPEGD_WAIT_MS);
        if (wait_ms >= EXAMPLE_IM_VF_JPEGD_WAIT_MS)
            goto out;
        os_msleep(100);
    }
    /* Match local registration: query metadata, then read from offset zero. */
    if (stat(EXAMPLE_IM_VF_JPEGD_INPUT_FILE, &st) != 0)
        goto out;
    if (st.st_size <= 0 || (uint64_t)st.st_size > IM_VF_CFG_JPEGD_MAX_INPUT_SIZE) {
        ret = IM_VF_ERR_INVALID_ARG;
        goto out;
    }
    jpeg_size = (long)st.st_size;

    jpeg = malloc((size_t)jpeg_size);
    if (!jpeg) {
        ret = IM_VF_ERR_NO_MEMORY;
        goto out;
    }
    nread = fread(jpeg, 1, (size_t)jpeg_size, file);
    if (nread != (size_t)jpeg_size) {
        IM_LOGE("jpegd: read %lu/%ld bytes", (unsigned long)nread, jpeg_size);
        ret = IM_VF_ERR_DRIVER;
        goto out;
    }
    ret = fclose(file) == 0 ? IM_VF_OK : IM_VF_ERR_DRIVER;
    file = NULL;
    if (ret != IM_VF_OK)
        goto out;

    IM_LOGI("jpegd: read %ld bytes", jpeg_size);
    ret = im_vf_jpegd_init();
    if (ret != IM_VF_OK)
        goto out;
    initialized = true;

    ret = im_vf_jpegd_get_info(jpeg, (size_t)jpeg_size,
                               EXAMPLE_IM_VF_JPEGD_OUTPUT_FORMAT, &info);
    if (ret != IM_VF_OK)
        goto out;
    if (info.output_size == 0) {
        ret = IM_VF_ERR_NOT_SUPPORTED;
        goto out;
    }

    output = memalign(info.alignment, info.output_size);
    if (!output) {
        ret = IM_VF_ERR_NO_MEMORY;
        goto out;
    }

    image.vaddr[0] = output;
    image.format = EXAMPLE_IM_VF_JPEGD_OUTPUT_FORMAT;
    ret = im_vf_jpegd_decode(jpeg, (size_t)jpeg_size, &image, info.output_size);
    if (ret != IM_VF_OK)
        goto out;
    if (image.width != info.width || image.height != info.height ||
        image.format != EXAMPLE_IM_VF_JPEGD_OUTPUT_FORMAT || image.data_size != info.output_size) {
        ret = IM_VF_ERR_DRIVER;
        goto out;
    }

    int path_len = snprintf(path, sizeof(path), EXAMPLE_IM_VF_JPEGD_OUTPUT_DIR "/jpegd_001_%ux%u.%s",
                            (unsigned int)image.width, (unsigned int)image.height,
                            format_name);
    if (path_len < 0 || (size_t)path_len >= sizeof(path)) {
        ret = IM_VF_ERR_INVALID_ARG;
        goto out;
    }
    file = fopen(path, "wb");
    if (!file) {
        ret = IM_VF_ERR_DRIVER;
        goto out;
    }
    if (fwrite(output, 1, image.data_size, file) != image.data_size) {
        ret = IM_VF_ERR_DRIVER;
        goto out;
    }
    ret = fclose(file) == 0 ? IM_VF_OK : IM_VF_ERR_DRIVER;
    file = NULL;
    if (ret != IM_VF_OK)
        goto out;
    IM_LOGI("jpegd: saved %s (%lu bytes)",
            path, (unsigned long)image.data_size);

out:
    if (file)
        fclose(file);
    if (initialized)
        im_vf_jpegd_deinit();
    free(output);
    free(jpeg);
    return ret;
}

static void example_im_vf_jpegd_thread(void *unused)
{
    int ret;

    (void)unused;
    ret = example_im_vf_jpegd_decode_file();
    if (ret != IM_VF_OK) {
        IM_LOGE("jpegd: FAIL ret=%d", ret);
        goto out;
    }

    IM_LOGI("jpegd: PASS ret=%d", ret);

out:
    os_thread_delete(NULL);
}

int example_im_vf_jpegd_start(void)
{
    if (!os_thread_create("jpegd", 16U * 1024U, example_im_vf_jpegd_thread, NULL))
        return IM_VF_ERR_NO_MEMORY;
    return IM_VF_OK;
}
