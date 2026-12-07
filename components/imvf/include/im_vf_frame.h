#ifndef IM_VF_FRAME_H
#define IM_VF_FRAME_H

#include "im_vf_types.h"

#ifdef __cplusplus
extern "C" {
#endif

struct im_vf_frame;

/* Owner callbacks used by frame retain/release. */
typedef struct {
    int (*retain)(struct im_vf_frame *frame);     /* Optional owner callback invoked when ref count increases from user code. */
    int (*release)(struct im_vf_frame *frame);    /* Owner callback invoked when final reference is released. */
} im_vf_frame_owner_ops_t;

/* Stable frame descriptor visible to SDK users and business modules. */
typedef struct im_vf_frame {
    uint32_t magic;                              /* Internal guard used to catch invalid frame pointers. */
    im_vf_image_t image;                        /* Image metadata and pixel addresses. */
    uint8_t stream_id;                           /* Logical graph stream id. */
    uint8_t camera_id;                           /* Camera source id. */
    im_vf_frame_type_t frame_type;               /* Producing stage: raw, I2D, scaled, or display. */
    volatile int ref_cnt;                        /* Shared reference count protected by owner lock or graph lock. */
    const im_vf_frame_owner_ops_t *owner_ops;    /* Owner callbacks for final release. */
    void *owner;                                 /* Pool, camera context, or module that owns the memory. */
    void *priv;                                  /* Driver/private pointer. Business code should not depend on it. */
} im_vf_frame_t;

uint32_t im_vf_img_calc_size(im_vf_pixel_format_t fmt, uint32_t width,
                               uint32_t height, uint32_t stride0);
uint32_t im_vf_img_default_stride(im_vf_pixel_format_t fmt, uint32_t width);
int im_vf_frame_init(im_vf_frame_t *frame);
int im_vf_frame_retain(im_vf_frame_t *frame);
int im_vf_frame_release(im_vf_frame_t *frame);
int im_vf_img_copy_payload(const im_vf_image_t *src, void *dst,
                             uint32_t dst_size);
/* Validate visible pixels and independently addressed planes. Allocation
 * capacity for each external plane remains the producer's responsibility. */
int im_vf_image_validate(const im_vf_image_t *image);
int im_vf_image_copy(const im_vf_image_t *src, im_vf_image_t *dst);
const char *im_vf_format_name(im_vf_pixel_format_t fmt);
const char *im_vf_frame_type_name(im_vf_frame_type_t type);

#ifdef __cplusplus
}
#endif

#endif /* IM_VF_FRAME_H */
