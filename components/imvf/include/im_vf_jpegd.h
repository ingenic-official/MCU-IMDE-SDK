#ifndef IM_VF_JPEGD_H
#define IM_VF_JPEGD_H

#include "im_vf_types.h"

/* JPEG decode limits; shared YUV workspace and caller-owned output. */
#ifndef IM_VF_CFG_JPEGD_MAX_INPUT_SIZE
#define IM_VF_CFG_JPEGD_MAX_INPUT_SIZE (4U * 1024U * 1024U)
#endif
#ifndef IM_VF_CFG_JPEGD_MAX_WIDTH
#define IM_VF_CFG_JPEGD_MAX_WIDTH 4096U
#endif
#ifndef IM_VF_CFG_JPEGD_MAX_HEIGHT
#define IM_VF_CFG_JPEGD_MAX_HEIGHT 4096U
#endif
#ifndef IM_VF_CFG_JPEGD_MAX_PIXELS
#define IM_VF_CFG_JPEGD_MAX_PIXELS (1280U * 720U)
#endif

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint32_t width;
    uint32_t height;
    im_vf_pixel_format_t format;
    /* Both are zero when this backend cannot produce the requested output. */
    size_t output_size;
    size_t alignment;
} im_vf_jpegd_info_t;

/* Successful init calls must be paired with deinit. All users share one decoder. */
int im_vf_jpegd_init(void);

/*
 * Query JPEG dimensions and storage requirements for the requested format.
 * Formats: NV12, NV21, YUYV, I420, RGB888, RGB565, ARGB8888.
 * Header queries may succeed for unsupported JPEGs; check output_size/alignment.
 * No YUV workspace is allocated here. decode parses its own input independently.
 */
int im_vf_jpegd_get_info(const void *jpeg, size_t size,
                        im_vf_pixel_format_t format, im_vf_jpegd_info_t *info);

/*
 * Decode synchronously into image->vaddr[0], with at least capacity bytes.
 * capacity is the buffer size; image->data_size reports the output payload size.
 * Set image->format to the format used in get_info; it may change on each call.
 * Query the required size/alignment first. Too little capacity returns NO_MEMORY;
 * an invalid address/alignment returns INVALID_ARG.
 * Success fills image with contiguous, tightly packed output metadata.
 * I420 has Y/U/V planes in vaddr[0..2], stride[0] = width,
 * stride[1] = stride[2] = width / 2.
 * YUYV stores Y0/U0/Y1/V0. RGB565 stores native-endian R5/G6/B5 words.
 * ARGB8888 stores native-endian 0xFFRRGGBB words (BGRA bytes on little endian).
 * vaddr[0] and format are preserved on failure; other fields are cleared and
 * pixels may be partially modified.
 * IMVF never allocates, frees, retains, or stores the caller's output address.
 * Serialize calls that reuse the same destination. Keep that storage alive and
 * unchanged until every consumer (including an async algorithm) has finished.
 */
int im_vf_jpegd_decode(const void *jpeg, size_t size,
                      im_vf_image_t *image, size_t capacity);

/* Drop one service user. Caller-owned output remains valid after deinit. */
int im_vf_jpegd_deinit(void);

#ifdef __cplusplus
}
#endif

#endif /* IM_VF_JPEGD_H */
