#ifndef IM_VF_H264E_H
#define IM_VF_H264E_H

#include "im_vf_h264.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct im_vf_h264e im_vf_h264e_handle_t;

typedef enum {
    IM_VF_H264_ENTROPY_CAVLC = 0,
    IM_VF_H264_ENTROPY_CABAC,
} im_vf_h264_entropy_mode_t;

/* Single-thread, 8-bit, Main-profile CQP: normal I/P, low-memory all-I. */
typedef struct {
    uint32_t width;
    uint32_t height;
    im_vf_pixel_format_t format; /* I420 or NV12; explicit planes and strides. */
    float fps;                 /* Frames/s, rounded to 0.001; e.g. 10.0f, 29.97f. */
    uint8_t qp;                 /* 1..51. */
    im_vf_h264_entropy_mode_t entropy_mode;
    uint32_t gop;               /* Keyframe interval; 1: all-I; >1: I/P. */
                               /* 0: default (normal 30, low-memory 1). */
} im_vf_h264e_cfg_t;

/*
 * Create a normal encoder; the caller supplies images to encode_frame.
 * Initialize *encoder to NULL before either open call. When H.264 SW is disabled,
 * both open calls and encode_frame return IM_VF_ERR_NOT_SUPPORTED without
 * modifying outputs; close is a no-op.
 */
int im_vf_h264e_open(const im_vf_h264e_cfg_t *cfg, im_vf_h264e_handle_t **encoder);

/* Create a low-memory encoder: NV12, all-I (gop 0 or 1), non-NULL image required.
 * Returns writable input owned by the encoder until close. Keep its planes and
 * strides unchanged, never free them, and refill only between encode calls.
 */
int im_vf_h264e_open_low_memory(const im_vf_h264e_cfg_t *cfg,
                               im_vf_h264e_handle_t **encoder,
                               im_vf_image_t *image);

/*
 * Encode synchronously. Normal input is copied internally; low-memory input
 * must be the buffer returned by open_low_memory and is borrowed directly.
 * data_size covers all planes, including row padding. Each successful call
 * returns one encoded frame.
 * PTS starts at 0 and advances per accepted frame at the rounded fps.
 * Serialize all calls and frame consumption on the same encoder. Frame data
 * remains valid until its next encode/close; copy it for longer retention.
 */
int im_vf_h264e_encode_frame(im_vf_h264e_handle_t *encoder,
                             const im_vf_image_t *image,
                             im_vf_h264_frame_t *h264_frame);

/* Close releases resources. Passing NULL is harmless. */
void im_vf_h264e_close(im_vf_h264e_handle_t *encoder);

#ifdef __cplusplus
}
#endif

#endif /* IM_VF_H264E_H */
