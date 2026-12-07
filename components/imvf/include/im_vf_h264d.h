#ifndef IM_VF_H264D_H
#define IM_VF_H264D_H

#include "im_vf_h264.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct im_vf_h264d im_vf_h264d_t;

typedef struct {
    uint32_t max_width;
    uint32_t max_height;
    uint32_t max_reference_frames;
    size_t max_input_size;
} im_vf_h264d_config_t;

#define IM_VF_H264D_CONFIG_DEFAULT {1024U, 768U, 1U, 256U * 1024U}

/* One instance per Annex B stream. NULL config uses IM_VF_H264D_CONFIG_DEFAULT.
 * decoder_out is required and receives NULL on failure.
 * Task context only; serialize calls on the same instance, including destroy.
 */
int im_vf_h264d_create(const im_vf_h264d_config_t *config,
                      im_vf_h264d_t **decoder_out);

/* Decode complete Annex B NAL units, possibly multiple frames; no MP4/fragments.
 * Only frame->data/size are used. On success they advance to the remaining input;
 * other frame fields are unchanged. Copy an encoder frame descriptor before use.
 * image_out->vaddr[0] supplies caller-owned output storage. Before EACH call,
 * set image_out->data_size to its capacity; afterwards it reports output bytes.
 * Output is tightly packed I420; size it for the configured maximum dimensions.
 * Input and output storage must not overlap. IMVF never retains the output.
 *
 * All arguments and a nonempty output buffer are required. Output metadata is
 * cleared on entry, preserving vaddr[0]. On success, nonzero data_size indicates
 * one ready frame; zero means headers/no output. Input may advance without a
 * frame, or stay unchanged with a ready frame: process it, then retry the input.
 * An input with size zero is a no-op, not an end-of-stream flush.
 *
 * The output remains valid after subsequent decode/reset/destroy calls.
 * On failure frame is unchanged, but stream state may have advanced; reset or destroy
 * before restarting from SPS/PPS/IDR. Insufficient capacity returns NO_MEMORY.
 */
int im_vf_h264d_decode(im_vf_h264d_t *decoder, im_vf_h264_frame_t *frame,
                      im_vf_image_t *image_out);

/* Keep configuration, discard stream state. Feed SPS/PPS/IDR after reset. */
int im_vf_h264d_reset(im_vf_h264d_t *decoder);

/* NULL is allowed. Caller-owned output remains valid after destroy. */
void im_vf_h264d_destroy(im_vf_h264d_t *decoder);

#ifdef __cplusplus
}
#endif

#endif /* IM_VF_H264D_H */
