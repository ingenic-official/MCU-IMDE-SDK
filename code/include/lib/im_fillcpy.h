/**
 * @file im_fillcpy.h
 * @brief Image layout padding and packing helpers.
 */
#ifndef IM_FILLCPY_H
#define IM_FILLCPY_H

#include <stddef.h>
#include <stdint.h>

#include "im_error.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Hardware-facing padded buffers must start at this address alignment. */
#define IM_FILLCPY_ADDR_ALIGN    256U

/** Image formats supported by the fill and pack helpers. */
typedef enum {
    /** Single-plane luma image. */
    IM_FILLCPY_FORMAT_Y = 0,
    /** Single-plane Bayer raw image. */
    IM_FILLCPY_FORMAT_BAYER,
    /** Semi-planar NV12 image. */
    IM_FILLCPY_FORMAT_NV12,
    /** Packed YUYV image. */
    IM_FILLCPY_FORMAT_YUYV,
} im_fillcpy_format_t;

/**
 * @brief Calculate the capacity required for a padded image buffer.
 *
 * The returned size covers the padded layout described by im_fillcpy(): both
 * dimensions rounded up to the format's MCU grid, plus the chroma plane for
 * NV12. It does not add address-alignment slack. The caller owns allocation
 * and must pass an IM_FILLCPY_ADDR_ALIGN-aligned destination to im_fillcpy().
 *
 * @param width Visible image width in pixels.
 * @param height Visible image height in pixels.
 * @param format Image format.
 * @param padded_size_out Receives the required destination capacity.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_fillcpy_get_padded_size(uint32_t width,
                                        uint32_t height,
                                        im_fillcpy_format_t format,
                                        size_t *padded_size_out);

/**
 * @brief Copy a compact image into a caller-provided padded image buffer.
 * @note Both dimensions are rounded up to the format's MCU grid (8x8 single Y,
 *       16x8 YUYV, 16x16 NV12/Bayer); padding repeats the last visible pixel
 *       and row. For NV12 the chroma plane follows the aligned luma plane at
 *       padded_stride * padded_height, always a multiple of 256.
 *
 * @param width Visible image width in pixels.
 * @param height Visible image height in pixels.
 * @param format Image format.
 * @param src_addr Compact source image buffer. Must not be NULL.
 * @param dst_addr Padded destination image buffer. Must not be NULL and must
 *                 satisfy IM_FILLCPY_ADDR_ALIGN.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM for invalid geometry,
 *         pointers, or destination address alignment; otherwise an error code.
 */
error_code_t im_fillcpy(uint32_t width,
                        uint32_t height,
                        im_fillcpy_format_t format,
                        const void *src_addr,
                        void *dst_addr);

/**
 * @brief Copy a padded image into a compact caller-provided image buffer.
 *
 * @p src_addr must contain the padded layout described by @p width, @p height,
 * and @p format. It is the hardware-facing buffer and must be 256-byte
 * aligned. @p dst_addr receives only the visible image area and does not have
 * an address-alignment requirement.
 *
 * @param width Visible image width in pixels.
 * @param height Visible image height in pixels.
 * @param format Image format.
 * @param src_addr Padded source image buffer. Must not be NULL and must
 *                 satisfy IM_FILLCPY_ADDR_ALIGN.
 * @param dst_addr Compact destination image buffer. Must not be NULL.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM for invalid geometry,
 *         pointers, or source address alignment; otherwise an error code.
 */
error_code_t im_packcpy(uint32_t width,
                        uint32_t height,
                        im_fillcpy_format_t format,
                        const void *src_addr,
                        void *dst_addr);

#ifdef __cplusplus
}
#endif

#endif /* IM_FILLCPY_H */
