#ifndef __IM_JPEG_INFO_PROTO_H__
#define __IM_JPEG_INFO_PROTO_H__

#include <stddef.h>
#include <stdint.h>

#if defined(__GNUC__)
#define IM_JPEG_INFO_PACKED __attribute__((packed))
#else
#define IM_JPEG_INFO_PACKED
#endif

#define IM_JPEG_INFO_MAGIC      0x494A4D49UL
#define IM_JPEG_INFO_MAGIC_STR  "IMJI"

#define IM_JPEG_INFO_MAKE_VERSION(major, minor) \
    ((uint16_t)((((uint16_t)(major)) << 8) | ((uint16_t)(minor))))
#define IM_JPEG_INFO_VERSION_1_0 IM_JPEG_INFO_MAKE_VERSION(1, 0)

#define IM_JPEG_INFO_APP15_PAYLOAD_MAX 65533U
#define IM_JPEG_INFO_APP15_SEGMENT_SIZE(payload_size) (4U + (size_t)(payload_size))
#define IM_JPEG_INFO_APP_NAME_LEN 16U

enum {
    IM_JPEG_INFO_ITEM_TEXT = 0,
    IM_JPEG_INFO_ITEM_BOX  = 1,
};

/**
 * @brief JPEG info box color.
 *
 * This value is written into box_color; JPEG info parsers use it to pick the
 * color of the box they draw.
 */
typedef enum {
    IM_JPEG_INFO_BOX_COLOR_RED    = 1,
    IM_JPEG_INFO_BOX_COLOR_ORANGE = 2,
    IM_JPEG_INFO_BOX_COLOR_YELLOW = 3,
    IM_JPEG_INFO_BOX_COLOR_GREEN  = 4,
    IM_JPEG_INFO_BOX_COLOR_CYAN   = 5,
    IM_JPEG_INFO_BOX_COLOR_BLUE   = 6,
    IM_JPEG_INFO_BOX_COLOR_PURPLE = 7,
} im_jpeg_info_box_color_t;

/**
 * @brief Fixed layout of the JPEG info header.
 */
typedef struct IM_JPEG_INFO_PACKED {
    uint32_t magic;
    uint16_t version;
    uint16_t header_len;
    char app_name[IM_JPEG_INFO_APP_NAME_LEN];
    uint16_t tlv_count;
    uint16_t reserved0;
    uint64_t timestamp_us;
    uint32_t frame_id;
    uint16_t image_width;
    uint16_t image_height;
    uint32_t custom_payload_size;
    uint8_t reserved[8];
} im_jpeg_info_hdr_t;

/**
 * @brief Fixed layout of the JPEG info TLV header.
 */
typedef struct IM_JPEG_INFO_PACKED {
    uint8_t item_type;
    uint8_t reserved0;
    uint16_t reserved1;
    uint32_t len;
} im_jpeg_info_tlv_t;

/**
 * @brief Bounding box of a JPEG info box, in image pixel coordinates.
 */
typedef struct {
    int16_t x;
    int16_t y;
    int16_t w;
    int16_t h;
} im_jpeg_info_rect_t;

/**
 * @brief Fixed layout of the JPEG info box value.
 */
typedef struct IM_JPEG_INFO_PACKED {
    uint16_t box_id;
    uint16_t box_color;
    im_jpeg_info_rect_t bbox;
    uint16_t text_len;
} im_jpeg_info_box_value_t;

typedef struct {
    uint8_t item_type; /* IM_JPEG_INFO_ITEM_xxx */
    union {
        struct {
            const char *text;
            uint16_t text_len;
        } text;
        struct {
            uint16_t box_id;
            uint16_t box_color;
            im_jpeg_info_rect_t bbox;
            const char *text;
            uint16_t text_len;
        } box;
    } data;
} im_jpeg_info_tlv_item_t;

typedef struct {
    const char *app_name;
    uint64_t timestamp_us;
    uint32_t frame_id;
    uint16_t image_width;
    uint16_t image_height;
    const im_jpeg_info_tlv_item_t *tlvs;
    uint16_t tlv_count;
} im_jpeg_info_t;

/**
 * @brief Compute the APP15 custom payload size.
 *
 * @param info JPEG info descriptor.
 *
 * @return Payload size, or 0 on failure.
 */
size_t im_jpeg_info_get_payload_size(const im_jpeg_info_t *info);

/**
 * @brief Compute the JPEG size after the APP15 segment is inserted.
 *
 * @param info JPEG info descriptor.
 *
 * @return JPEG size after insertion, or 0 on failure.
 */
size_t im_jpeg_info_get_app15_size(const im_jpeg_info_t *info);

/**
 * @brief Compute the JPEG size after the JPEG info is inserted.
 *
 * @param jpeg_size Original JPEG size.
 * @param info JPEG info descriptor.
 *
 * @return JPEG size after insertion, or 0 on failure.
 */
size_t im_jpeg_info_get_jpeg_size_with_info(size_t jpeg_size, const im_jpeg_info_t *info);

/**
 * @brief Build the APP15 payload.
 *
 * @param info JPEG info descriptor.
 * @param payload_buf Output buffer for the payload.
 * @param payload_cap Capacity of the payload buffer.
 * @param payload_size_out Receives the actual payload size.
 *
 * @return 0 on success, negative on failure.
 */
int im_jpeg_info_build_payload(const im_jpeg_info_t *info,
                               void *payload_buf,
                               size_t payload_cap,
                               size_t *payload_size_out);

/**
 * @brief Insert the APP15 payload into JPEG data.
 *
 * @param jpeg_data Original JPEG data.
 * @param jpeg_size Original JPEG size.
 * @param payload APP15 payload.
 * @param payload_size Payload size.
 * @param jpeg_out Output JPEG buffer.
 * @param jpeg_out_cap Capacity of the output JPEG buffer.
 * @param jpeg_out_size Receives the actual output JPEG size.
 *
 * @return 0 on success, negative on failure.
 */
int im_jpeg_info_insert_app15(const void *jpeg_data,
                              size_t jpeg_size,
                              const void *payload,
                              size_t payload_size,
                              void *jpeg_out,
                              size_t jpeg_out_cap,
                              size_t *jpeg_out_size);

/**
 * @brief Append JPEG info to JPEG data.
 *
 * @param jpeg_data Original JPEG data.
 * @param jpeg_size Original JPEG size.
 * @param info JPEG info descriptor.
 * @param jpeg_out Output JPEG buffer.
 * @param jpeg_out_cap Capacity of the output JPEG buffer.
 * @param jpeg_out_size Receives the actual output JPEG size.
 *
 * @return 0 on success, negative on failure.
 */
int im_jpeg_info_append_to_jpeg(const void *jpeg_data,
                                size_t jpeg_size,
                                const im_jpeg_info_t *info,
                                void *jpeg_out,
                                size_t jpeg_out_cap,
                                size_t *jpeg_out_size);

#endif /* __IM_JPEG_INFO_PROTO_H__ */
