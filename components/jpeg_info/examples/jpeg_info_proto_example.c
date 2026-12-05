/**
 * jpeg_info_proto_example.c - Attach JPEG info (APP15) to a JPEG.
 *
 * Reads jpeg_info_test.jpg from the SD card, builds JPEG info (one text item +
 * one detection box), inserts it as an APP15 segment, and writes the result
 * back to the card as jpeg_info_out.jpg.
 *
 * Depends on CONFIG_JPEG_INFO_PROTO.
 *
 * Note: the device cannot see the source tree, so copy the input JPEG to the
 * SD card root beforehand (see JPEG_INFO_PROTO_EXAMPLE_JPEG_PATH).
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "im_jpeg_info_proto.h"
#include "im_log.h"

/* microSD card on MSC1 partition 0 (G32S107 EVB). */
#define JPEG_INFO_PROTO_EXAMPLE_SD_MOUNT_POINT "/mscblk1p0"

/* Source JPEG: copy your test image here on the SD card root. */
#define JPEG_INFO_PROTO_EXAMPLE_JPEG_PATH \
    JPEG_INFO_PROTO_EXAMPLE_SD_MOUNT_POINT "/jpeg_info_test.jpg"

/* Annotated output JPEG: written to the SD card root. */
#define JPEG_INFO_PROTO_EXAMPLE_OUT_PATH \
    JPEG_INFO_PROTO_EXAMPLE_SD_MOUNT_POINT "/jpeg_info_out.jpg"

/* Image size recorded in the JPEG info; must match the source JPEG. */
#define JPEG_INFO_PROTO_EXAMPLE_IMAGE_WIDTH  640U
#define JPEG_INFO_PROTO_EXAMPLE_IMAGE_HEIGHT 480U

/* APP15 overhead on top of the source JPEG. */
#define JPEG_INFO_PROTO_EXAMPLE_OUT_EXTRA 1024U

#define JPEG_INFO_PROTO_EXAMPLE_APP_NAME "example"

static const char kExampleText[] = "example snapshot";
static const char kExampleBoxText[] = "person";

/* Read a whole file, returning a malloc'd buffer (caller frees) and its size,
 * or NULL on failure. */
static uint8_t *jpeg_info_proto_example_read_file(const char *path, uint32_t *size_out)
{
    FILE *file;
    uint8_t *buf;
    long size;

    file = fopen(path, "rb");
    if (file == NULL) {
        IM_LOGE("jpeg_info_proto_example: open %s failed", path);
        return NULL;
    }
    if (fseek(file, 0, SEEK_END) != 0 || (size = ftell(file)) <= 0) {
        IM_LOGE("jpeg_info_proto_example: size %s failed", path);
        fclose(file);
        return NULL;
    }
    rewind(file);

    buf = (uint8_t *)malloc((size_t)size);
    if (buf == NULL) {
        IM_LOGE("jpeg_info_proto_example: alloc %ld failed", size);
        fclose(file);
        return NULL;
    }
    if (fread(buf, 1, (size_t)size, file) != (size_t)size) {
        IM_LOGE("jpeg_info_proto_example: read %s failed", path);
        free(buf);
        fclose(file);
        return NULL;
    }
    fclose(file);

    *size_out = (uint32_t)size;
    return buf;
}

/* Write a whole file, returning 0 on success. */
static int jpeg_info_proto_example_write_file(const char *path,
                                        const uint8_t *data,
                                        uint32_t size)
{
    FILE *file;
    int ret = 0;

    file = fopen(path, "wb");
    if (file == NULL) {
        IM_LOGE("jpeg_info_proto_example: open %s failed", path);
        return -1;
    }
    if (fwrite(data, 1, (size_t)size, file) != (size_t)size) {
        IM_LOGE("jpeg_info_proto_example: write %s failed", path);
        ret = -1;
    }
    if (fclose(file) != 0) {
        IM_LOGE("jpeg_info_proto_example: close %s failed", path);
        ret = -1;
    }

    return ret;
}

int jpeg_info_proto_example(void)
{
    uint8_t *jpeg_buf = NULL;
    uint8_t *jpeg_with_info = NULL;
    uint32_t jpeg_size = 0;
    im_jpeg_info_tlv_item_t tlvs[2];
    im_jpeg_info_t info;
    size_t app15_size = 0;
    int ret = -1;

    /* 1. Read the source JPEG. */
    jpeg_buf = jpeg_info_proto_example_read_file(JPEG_INFO_PROTO_EXAMPLE_JPEG_PATH,
                                           &jpeg_size);
    if (jpeg_buf == NULL) {
        goto out;
    }
    IM_LOGI("jpeg_info_proto_example: source jpeg %u bytes",
            (unsigned int)jpeg_size);

    /* 2. Build JPEG info: one text item plus one detection box. */
    tlvs[0].item_type = IM_JPEG_INFO_ITEM_TEXT;
    tlvs[0].data.text.text = kExampleText;
    tlvs[0].data.text.text_len = (uint16_t)strlen(kExampleText);

    tlvs[1].item_type = IM_JPEG_INFO_ITEM_BOX;
    tlvs[1].data.box.box_id = 1;
    tlvs[1].data.box.box_color = IM_JPEG_INFO_BOX_COLOR_RED;
    /* Dummy box, not a real detection result - just placeholder coordinates. */
    tlvs[1].data.box.bbox.x = 197;
    tlvs[1].data.box.bbox.y = 175;
    tlvs[1].data.box.bbox.w = 70;
    tlvs[1].data.box.bbox.h = 70;
    tlvs[1].data.box.text = kExampleBoxText;
    tlvs[1].data.box.text_len = (uint16_t)strlen(kExampleBoxText);

    memset(&info, 0, sizeof(info));
    info.app_name = JPEG_INFO_PROTO_EXAMPLE_APP_NAME;
    info.timestamp_us = 0;
    info.frame_id = 1;
    info.image_width = JPEG_INFO_PROTO_EXAMPLE_IMAGE_WIDTH;
    info.image_height = JPEG_INFO_PROTO_EXAMPLE_IMAGE_HEIGHT;
    info.tlvs = tlvs;
    info.tlv_count = 2;

    /* 3. Insert the info as an APP15 segment. */
    jpeg_with_info = (uint8_t *)malloc(jpeg_size + JPEG_INFO_PROTO_EXAMPLE_OUT_EXTRA);
    if (jpeg_with_info == NULL) {
        IM_LOGE("jpeg_info_proto_example: alloc failed");
        goto out;
    }
    ret = im_jpeg_info_append_to_jpeg(jpeg_buf,
                                      jpeg_size,
                                      &info,
                                      jpeg_with_info,
                                      jpeg_size + JPEG_INFO_PROTO_EXAMPLE_OUT_EXTRA,
                                      &app15_size);
    if (ret < 0) {
        IM_LOGE("jpeg_info_proto_example: append jpeg info failed %d", ret);
        goto out;
    }
    IM_LOGI("jpeg_info_proto_example: jpeg %u -> with app15 %u bytes",
            (unsigned int)jpeg_size, (unsigned int)app15_size);

    /* 4. Write the annotated JPEG next to the source image. */
    if (jpeg_info_proto_example_write_file(JPEG_INFO_PROTO_EXAMPLE_OUT_PATH,
                                     jpeg_with_info,
                                     (uint32_t)app15_size) < 0) {
        ret = -1;
        goto out;
    }
    IM_LOGI("jpeg_info_proto_example: wrote %s",
            JPEG_INFO_PROTO_EXAMPLE_OUT_PATH);
    ret = 0;

out:
    free(jpeg_buf);
    free(jpeg_with_info);
    return ret;
}
