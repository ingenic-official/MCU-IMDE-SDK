#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "im_log.h"
#include "im_jpeg_info_proto.h"

/* JPEG marker bytes.
 * APP15 is reserved here for custom jpeg info payload.
 * SOI marks the start of image.
 * SOS marks the start of scan and is the insertion point for APP15.
 */
#define IM_JPEG_INFO_APP15_MARKER_0    0xFF
#define IM_JPEG_INFO_APP15_MARKER_1    0xEF
#define IM_JPEG_INFO_JPEG_SOI_0        0xFF
#define IM_JPEG_INFO_JPEG_SOI_1        0xD8
#define IM_JPEG_INFO_JPEG_SOS          0xDA

static void im_jpeg_info_put_le16(uint8_t *dst, uint16_t value)
{
    dst[0] = (uint8_t)(value & 0xFF);
    dst[1] = (uint8_t)((value >> 8) & 0xFF);
}

static void im_jpeg_info_put_le32(uint8_t *dst, uint32_t value)
{
    dst[0] = (uint8_t)(value & 0xFF);
    dst[1] = (uint8_t)((value >> 8) & 0xFF);
    dst[2] = (uint8_t)((value >> 16) & 0xFF);
    dst[3] = (uint8_t)((value >> 24) & 0xFF);
}

static void im_jpeg_info_put_le64(uint8_t *dst, uint64_t value)
{
    im_jpeg_info_put_le32(dst, (uint32_t)(value & 0xFFFFFFFFULL));
    im_jpeg_info_put_le32(dst + 4, (uint32_t)((value >> 32) & 0xFFFFFFFFULL));
}

static uint16_t im_jpeg_info_get_be16(const uint8_t *src)
{
    return (uint16_t)(((uint16_t)src[0] << 8) | src[1]);
}

static void im_jpeg_info_put_be16(uint8_t *dst, uint16_t value)
{
    dst[0] = (uint8_t)((value >> 8) & 0xFF);
    dst[1] = (uint8_t)(value & 0xFF);
}

static size_t im_jpeg_info_get_tlv_size(uint32_t value_len)
{
    return sizeof(im_jpeg_info_tlv_t) + (size_t)value_len;
}

static size_t im_jpeg_info_get_text_value_size(uint16_t text_len)
{
    return (size_t)text_len;
}

static size_t im_jpeg_info_get_box_value_size(uint16_t text_len)
{
    return sizeof(im_jpeg_info_box_value_t) + (size_t)text_len;
}

static int im_jpeg_info_validate_custom_tlv(const im_jpeg_info_tlv_item_t *item)
{
    if (!item) {
        return -1;
    }

    if (item->item_type != IM_JPEG_INFO_ITEM_TEXT && item->item_type != IM_JPEG_INFO_ITEM_BOX) {
        IM_LOGE("IMJI item type invalid: %u", item->item_type);
        return -1;
    }

    if (item->item_type == IM_JPEG_INFO_ITEM_TEXT) {
        if (item->data.text.text_len > 0 && !item->data.text.text) {
            IM_LOGE("IMJI text item missing value");
            return -1;
        }
        return 0;
    }

    if (item->data.box.text_len > 0 && !item->data.box.text) {
        IM_LOGE("IMJI box item missing text");
        return -1;
    }

    if (item->data.box.box_id == 0) {
        IM_LOGE("IMJI box item box_id invalid");
        return -1;
    }

    return 0;
}

static int im_jpeg_info_validate_info(const im_jpeg_info_t *info)
{
    size_t app_name_len;
    uint16_t i;

    if (!info) {
        return -1;
    }

    if (!info->app_name) {
        IM_LOGE("IMJI app_name is required");
        return -1;
    }

    app_name_len = strnlen(info->app_name, IM_JPEG_INFO_APP_NAME_LEN);
    if (app_name_len == 0 || app_name_len >= IM_JPEG_INFO_APP_NAME_LEN) {
        IM_LOGE("IMJI app_name invalid");
        return -1;
    }

    if (info->tlv_count == UINT16_MAX) {
        IM_LOGE("IMJI tlv_count too large");
        return -1;
    }

    if (info->image_width == 0 || info->image_height == 0) {
        IM_LOGE("IMJI image size invalid: %u x %u",
                     info->image_width, info->image_height);
        return -1;
    }

    if (info->tlv_count > 0 && !info->tlvs) {
        IM_LOGE("IMJI tlvs missing");
        return -1;
    }

    for (i = 0; i < info->tlv_count; ++i) {
        if (im_jpeg_info_validate_custom_tlv(&info->tlvs[i]) < 0) {
            return -1;
        }
    }

    return 0;
}

size_t im_jpeg_info_get_payload_size(const im_jpeg_info_t *info)
{
    size_t payload_size = sizeof(im_jpeg_info_hdr_t);
    uint16_t i;

    if (im_jpeg_info_validate_info(info) < 0) {
        return 0;
    }

    for (i = 0; i < info->tlv_count; ++i) {
        size_t value_size;
        size_t tlv_size;

        if (info->tlvs[i].item_type == IM_JPEG_INFO_ITEM_BOX) {
            value_size = im_jpeg_info_get_box_value_size(info->tlvs[i].data.box.text_len);
        } else {
            value_size = im_jpeg_info_get_text_value_size(info->tlvs[i].data.text.text_len);
        }

        tlv_size = im_jpeg_info_get_tlv_size((uint32_t)value_size);

        if (tlv_size > IM_JPEG_INFO_APP15_PAYLOAD_MAX - payload_size) {
            return 0;
        }
        payload_size += tlv_size;
    }

    if (payload_size > IM_JPEG_INFO_APP15_PAYLOAD_MAX) {
        return 0;
    }

    return payload_size;
}

size_t im_jpeg_info_get_app15_size(const im_jpeg_info_t *info)
{
    size_t payload_size = im_jpeg_info_get_payload_size(info);

    if (payload_size == 0) {
        return 0;
    }

    return IM_JPEG_INFO_APP15_SEGMENT_SIZE(payload_size);
}

size_t im_jpeg_info_get_jpeg_size_with_info(size_t jpeg_size, const im_jpeg_info_t *info)
{
    size_t app15_size = im_jpeg_info_get_app15_size(info);

    if (app15_size == 0) {
        return 0;
    }

    return jpeg_size + app15_size;
}

static uint8_t *im_jpeg_info_write_box_value(uint8_t *dst, const im_jpeg_info_tlv_item_t *item)
{
    im_jpeg_info_put_le16(dst, item->data.box.box_id);
    im_jpeg_info_put_le16(dst + 2, item->data.box.box_color);
    im_jpeg_info_put_le16(dst + 4, (uint16_t)item->data.box.bbox.x);
    im_jpeg_info_put_le16(dst + 6, (uint16_t)item->data.box.bbox.y);
    im_jpeg_info_put_le16(dst + 8, (uint16_t)item->data.box.bbox.w);
    im_jpeg_info_put_le16(dst + 10, (uint16_t)item->data.box.bbox.h);
    im_jpeg_info_put_le16(dst + 12, item->data.box.text_len);

    if (item->data.box.text_len > 0) {
        memcpy(dst + sizeof(im_jpeg_info_box_value_t), item->data.box.text, item->data.box.text_len);
    }

    return dst + im_jpeg_info_get_box_value_size(item->data.box.text_len);
}

static uint8_t *im_jpeg_info_write_text_value(uint8_t *dst, const im_jpeg_info_tlv_item_t *item)
{
    if (item->data.text.text_len > 0) {
        memcpy(dst, item->data.text.text, item->data.text.text_len);
    }
    return dst + item->data.text.text_len;
}

static uint8_t *im_jpeg_info_write_tlv_header(uint8_t *dst, uint8_t item_type, uint32_t len)
{
    dst[0] = item_type;
    dst[1] = 0;
    im_jpeg_info_put_le16(dst + 2, 0);
    im_jpeg_info_put_le32(dst + 4, len);
    return dst + sizeof(im_jpeg_info_tlv_t);
}

int im_jpeg_info_build_payload(const im_jpeg_info_t *info, void *payload_buf,
                               size_t payload_cap, size_t *payload_size_out)
{
    size_t total_size;
    size_t custom_payload_size;
    uint16_t i;
    uint8_t *cursor;
    uint8_t *base = (uint8_t *)payload_buf;

    if (!payload_buf || !payload_size_out) {
        return -1;
    }

    total_size = im_jpeg_info_get_payload_size(info);
    if (total_size == 0 || payload_cap < total_size) {
        IM_LOGE("IMJI payload buffer too small: cap=%u need=%u",
                     (unsigned int)payload_cap, (unsigned int)total_size);
        return -1;
    }

    memset(base, 0, total_size);

    /* header */
    im_jpeg_info_put_le32(base, IM_JPEG_INFO_MAGIC);
    im_jpeg_info_put_le16(base + 4, IM_JPEG_INFO_VERSION_1_0);
    im_jpeg_info_put_le16(base + 6, (uint16_t)sizeof(im_jpeg_info_hdr_t));
    memcpy(base + 8, info->app_name, strlen(info->app_name));
    im_jpeg_info_put_le16(base + 24, info->tlv_count);
    /* bytes [26, 27] are reserved and remain zero */
    im_jpeg_info_put_le64(base + 28, info->timestamp_us);
    im_jpeg_info_put_le32(base + 36, info->frame_id);
    im_jpeg_info_put_le16(base + 40, info->image_width);
    im_jpeg_info_put_le16(base + 42, info->image_height);

    custom_payload_size = total_size - sizeof(im_jpeg_info_hdr_t);
    im_jpeg_info_put_le32(base + 44, (uint32_t)custom_payload_size);
    /* bytes [48, 55] are reserved and remain zero */

    cursor = base + sizeof(im_jpeg_info_hdr_t);

    for (i = 0; i < info->tlv_count; ++i) {
        const im_jpeg_info_tlv_item_t *item = &info->tlvs[i];
        size_t value_size;

        if (item->item_type == IM_JPEG_INFO_ITEM_BOX) {
            value_size = im_jpeg_info_get_box_value_size(item->data.box.text_len);
        } else {
            value_size = im_jpeg_info_get_text_value_size(item->data.text.text_len);
        }

        cursor = im_jpeg_info_write_tlv_header(cursor, item->item_type, (uint32_t)value_size);
        if (item->item_type == IM_JPEG_INFO_ITEM_BOX) {
            cursor = im_jpeg_info_write_box_value(cursor, item);
        } else {
            cursor = im_jpeg_info_write_text_value(cursor, item);
        }
    }

    *payload_size_out = total_size;
    return 0;
}

static int im_jpeg_info_find_insert_offset(const uint8_t *jpeg, size_t jpeg_size, size_t *offset_out)
{
    size_t pos = 2;

    if (!jpeg || !offset_out || jpeg_size < 4 ||
        jpeg[0] != IM_JPEG_INFO_JPEG_SOI_0 || jpeg[1] != IM_JPEG_INFO_JPEG_SOI_1) {
        return -1;
    }

    while (pos + 1 < jpeg_size) {
        size_t marker_pos = pos;
        uint8_t marker;
        uint16_t segment_len;

        if (jpeg[pos] != 0xFF) {
            return -1;
        }

        do {
            pos++;
            if (pos >= jpeg_size) {
                return -1;
            }
        } while (jpeg[pos] == 0xFF);

        marker = jpeg[pos++];

        if (marker == 0x00) {
            return -1;
        }

        if (marker == IM_JPEG_INFO_JPEG_SOS) {
            *offset_out = marker_pos;
            return 0;
        }

        if (marker == 0xD8 || marker == 0xD9 || marker == 0x01 ||
            (marker >= 0xD0 && marker <= 0xD7)) {
            continue;
        }

        if (pos + 1 >= jpeg_size) {
            return -1;
        }

        segment_len = im_jpeg_info_get_be16(jpeg + pos);
        if (segment_len < 2 || pos + segment_len > jpeg_size) {
            return -1;
        }
        pos += segment_len;
    }

    return -1;
}

static void im_jpeg_info_write_app15_segment(uint8_t *dst, const void *payload, size_t payload_size)
{
    dst[0] = IM_JPEG_INFO_APP15_MARKER_0;
    dst[1] = IM_JPEG_INFO_APP15_MARKER_1;
    im_jpeg_info_put_be16(dst + 2, (uint16_t)(payload_size + 2));
    memcpy(dst + 4, payload, payload_size);
}

int im_jpeg_info_insert_app15(const void *jpeg_data, size_t jpeg_size, const void *payload,
                              size_t payload_size, void *jpeg_out, size_t jpeg_out_cap, size_t *jpeg_out_size)
{
    const uint8_t *src = (const uint8_t *)jpeg_data;
    uint8_t *dst = (uint8_t *)jpeg_out;
    size_t insert_offset = 0;
    size_t segment_size;

    if (!jpeg_data || !payload || !jpeg_out || !jpeg_out_size ||
        payload_size == 0 || payload_size > IM_JPEG_INFO_APP15_PAYLOAD_MAX) {
        return -1;
    }

    segment_size = IM_JPEG_INFO_APP15_SEGMENT_SIZE(payload_size);
    if (jpeg_out_cap < jpeg_size + segment_size) {
        IM_LOGE("IMJI output buffer too small: cap=%u need=%u",
                     (unsigned int)jpeg_out_cap,
                     (unsigned int)(jpeg_size + segment_size));
        return -1;
    }

    if (im_jpeg_info_find_insert_offset(src, jpeg_size, &insert_offset) < 0) {
        IM_LOGE("IMJI failed to locate JPEG SOS marker");
        return -1;
    }

    if (dst == src) {
        memmove(dst + insert_offset + segment_size, dst + insert_offset, jpeg_size - insert_offset);
        im_jpeg_info_write_app15_segment(dst + insert_offset, payload, payload_size);
    } else {
        memcpy(dst, src, insert_offset);
        im_jpeg_info_write_app15_segment(dst + insert_offset, payload, payload_size);
        memcpy(dst + insert_offset + segment_size, src + insert_offset, jpeg_size - insert_offset);
    }

    *jpeg_out_size = jpeg_size + segment_size;
    return 0;
}

int im_jpeg_info_append_to_jpeg(const void *jpeg_data, size_t jpeg_size, const im_jpeg_info_t *info,
                                void *jpeg_out, size_t jpeg_out_cap, size_t *jpeg_out_size)
{
    uint8_t *payload = NULL;
    size_t payload_size = 0;
    int ret = -1;

    payload_size = im_jpeg_info_get_payload_size(info);
    if (payload_size == 0) {
        return -1;
    }

    payload = (uint8_t *)malloc(payload_size);
    if (!payload) {
        IM_LOGE("IMJI payload alloc failed, size=%u",
                     (unsigned int)payload_size);
        return -1;
    }

    if (im_jpeg_info_build_payload(info, payload, payload_size, &payload_size) < 0) {
        goto out;
    }

    ret = im_jpeg_info_insert_app15(jpeg_data, jpeg_size, payload, payload_size,
                                    jpeg_out, jpeg_out_cap, jpeg_out_size);

out:
    free(payload);
    return ret;
}
