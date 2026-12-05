/* SPDX-License-Identifier: Apache-2.0 */
#ifndef TINYH264_DECODER_H
#define TINYH264_DECODER_H

#include <stddef.h>
#include <stdint.h>
#include "tinyh264_memory.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct tinyh264_decoder tinyh264_decoder_t;

typedef enum {
    TINYH264_OK = 0,                 /* Input consumed; no picture yet. */
    TINYH264_FRAME_READY = 1,
    TINYH264_ERR_ARGUMENT = -1,
    TINYH264_ERR_NOMEM = -2,
    TINYH264_ERR_BITSTREAM = -3,
    TINYH264_ERR_UNSUPPORTED = -4,
    TINYH264_ERR_LIMIT = -5,
    TINYH264_ERR_STATE = -6          /* Reset or destroy after a decode error. */
} tinyh264_result_t;

typedef struct {
    uint32_t max_width;             /* Maximum visible width. */
    uint32_t max_height;            /* Maximum visible height. */
    uint32_t max_reference_frames;  /* 1..16; not a total heap budget. */
    size_t max_input_size;          /* Maximum bytes supplied per decode call. */
} tinyh264_decoder_config_t;

/* Borrowed 8-bit planar YUV420 (I420: Y, U, V). Plane pointers address the
 * visible, SPS-cropped image. Strides refer to the macroblock-padded backing
 * picture, so copy/render each plane row by row. No RGB conversion is done.
 * Valid until the next decode/reset/destroy on this decoder; never free it.
 */
typedef struct {
    const uint8_t *y;
    const uint8_t *u;
    const uint8_t *v;
    uint32_t width;
    uint32_t height;
    uint32_t stride_y;
    uint32_t stride_u;
    uint32_t stride_v;
    uint32_t coded_width;
    uint32_t coded_height;
    uint32_t is_idr;
    uint32_t error_macroblocks;      /* Nonzero if the decoder concealed data. */
} tinyh264_frame_t;

/* Defaults: 1024x768, one reference frame, 256 KiB per input call. */
void tinyh264_decoder_config_default(tinyh264_decoder_config_t *config);
/* NULL config selects defaults. decoder_out is required; *decoder_out is NULL
 * on failure.
 */
tinyh264_result_t tinyh264_decoder_create(
    const tinyh264_decoder_config_t *config, tinyh264_decoder_t **decoder_out);

/* Input: Annex B with 00 00 01 / 00 00 00 01 start codes and COMPLETE NAL
 * units, optionally multiple pictures. The last NAL ends at size. Network
 * fragments must be assembled by the caller; AVCC/MP4 is not accepted.
 * Input is copied to a reusable PSRAM buffer and is never modified.
 *
 * Returns at the first picture. Advance data by *consumed_out and resubmit the
 * remainder. FRAME_READY can consume zero bytes when outputting a previous
 * picture: process that frame and retry the same remaining input.
 * OK consumes all input and means no frame yet (e.g. SPS/PPS only).
 * NULL data with size=0 is a no-op, not an end-of-stream flush.
 *
 * consumed_out and frame_out are required and cleared on entry. All valid decode
 * calls invalidate the previous frame view. Bad arguments/oversized input
 * leave the decoder usable; other errors release internal buffers and require
 * reset/destroy. Partial NALs cannot be reliably detected as truncation.
 * Task context only; serialize all calls on the same instance.
 */
tinyh264_result_t tinyh264_decoder_decode(
    tinyh264_decoder_t *decoder, const uint8_t *data, size_t size,
    size_t *consumed_out, tinyh264_frame_t *frame_out);

/* Frees pictures, parameter sets and scratch input; recreates decoder state.
 * Configuration is retained. Feed SPS/PPS and an IDR after a successful reset.
 * A failed reset can be retried; destroy is always allowed.
 */
tinyh264_result_t tinyh264_decoder_reset(tinyh264_decoder_t *decoder);
/* NULL is allowed. The caller must clear its handle after destroy. */
void tinyh264_decoder_destroy(tinyh264_decoder_t *decoder);

/* tinyh264_memory_get_stats() reports this core's aggregate decoder + wrapper
 * allocations, including reusable input buffers, not per-instance free PSRAM.
 */
#ifdef __cplusplus
}
#endif
#endif /* TINYH264_DECODER_H */
