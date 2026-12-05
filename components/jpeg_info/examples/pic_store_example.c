/**
 * pic_store_example.c - Store one JPEG through im_pic_store.
 *
 * Reads jpeg_info_test.jpg from the SD card, queues it with
 * im_pic_store_save_async(), and waits for the store queue to drain.  Files
 * land under
 * <mount>/im_pic_store/example/<YYYYMMDD>/<HH>/jpeg/<bucket>/pic_NNN.jpg.
 *
 * Depends on CONFIG_PIC_STORE.
 *
 * Note: the device cannot see the source tree, so copy the input JPEG to the
 * SD card root beforehand (see PIC_STORE_EXAMPLE_JPEG_PATH).
 * im_pic_store is a global singleton - do not run this while a business module
 * (app_multi_obj / app_ivs_face) has already initialized it.
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "im_log.h"
#include "im_pic_store.h"

/* microSD card on MSC1 partition 0 (G32S107 EVB). */
#define PIC_STORE_EXAMPLE_SD_MOUNT_POINT "/mscblk1p0"

/* Source JPEG: copy your test image here on the SD card root. */
#define PIC_STORE_EXAMPLE_JPEG_PATH \
    PIC_STORE_EXAMPLE_SD_MOUNT_POINT "/jpeg_info_test.jpg"

/* Store root: files land under
 * <base>/<YYYYMMDD>/<HH>/<jpeg|nv12>/<bucket>/pic_NNN.<ext>. */
#define PIC_STORE_EXAMPLE_BASE_PATH \
    PIC_STORE_EXAMPLE_SD_MOUNT_POINT "/im_pic_store/example"

/* The store does not read the RTC; the application supplies the capture time. */
#define PIC_STORE_EXAMPLE_DATE 20261022U
#define PIC_STORE_EXAMPLE_HOUR 12U

/* Read a whole file, returning a malloc'd buffer (caller frees) and its size,
 * or NULL on failure. */
static uint8_t *pic_store_example_read_file(const char *path,
                                            uint32_t *size_out)
{
    FILE *file;
    uint8_t *buf;
    long size;

    file = fopen(path, "rb");
    if (file == NULL) {
        IM_LOGE("pic_store_example: open %s failed", path);
        return NULL;
    }
    if (fseek(file, 0, SEEK_END) != 0 || (size = ftell(file)) <= 0) {
        IM_LOGE("pic_store_example: size %s failed", path);
        fclose(file);
        return NULL;
    }
    rewind(file);

    buf = (uint8_t *)malloc((size_t)size);
    if (buf == NULL) {
        IM_LOGE("pic_store_example: alloc %ld failed", size);
        fclose(file);
        return NULL;
    }
    if (fread(buf, 1, (size_t)size, file) != (size_t)size) {
        IM_LOGE("pic_store_example: read %s failed", path);
        free(buf);
        fclose(file);
        return NULL;
    }
    fclose(file);

    *size_out = (uint32_t)size;
    return buf;
}

int pic_store_example(void)
{
    uint8_t *jpeg_buf = NULL;
    uint32_t jpeg_size = 0;
    im_pic_store_task_t task;
    int ret = -1;

    /* 1. Read the source JPEG. */
    jpeg_buf = pic_store_example_read_file(PIC_STORE_EXAMPLE_JPEG_PATH,
                                           &jpeg_size);
    if (jpeg_buf == NULL) {
        goto out;
    }
    IM_LOGI("pic_store_example: source jpeg %u bytes",
            (unsigned int)jpeg_size);

    /* 2. Queue the JPEG for storage. */
    if (im_pic_store_init() < 0) {
        IM_LOGE("pic_store_example: store init failed");
        goto out;
    }

    memset(&task, 0, sizeof(task));
    task.base_path = PIC_STORE_EXAMPLE_BASE_PATH;
    task.head.type = IM_PIC_STORE_TYPE_JPEG;
    task.head.timestamp_us = 0;
    task.head.frame_id = 1;
    task.datetime.date = PIC_STORE_EXAMPLE_DATE;
    task.datetime.hour = PIC_STORE_EXAMPLE_HOUR;
    task.data = jpeg_buf;
    task.size = jpeg_size;

    ret = im_pic_store_save_async(&task);
    if (ret < 0) {
        IM_LOGE("pic_store_example: save_async failed %d", ret);
        im_pic_store_uninit();
        goto out;
    }

    /* 3. Wait until the image has been written, then release the store. */
    if (im_pic_store_flush(2000) < 0) {
        IM_LOGE("pic_store_example: flush timeout");
        im_pic_store_uninit();
        ret = -1;
        goto out;
    }
    im_pic_store_uninit();

    IM_LOGI("pic_store_example: stored %u bytes under %s",
            (unsigned int)jpeg_size, PIC_STORE_EXAMPLE_BASE_PATH);
    ret = 0;

out:
    free(jpeg_buf);
    return ret;
}
