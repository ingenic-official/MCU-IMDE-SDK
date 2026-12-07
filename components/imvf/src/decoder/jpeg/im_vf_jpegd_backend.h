#ifndef IM_VF_JPEGD_BACKEND_H
#define IM_VF_JPEGD_BACKEND_H

#include "im_vf_jpegd.h"

/*
 * The service serializes all calls on its one handle. init failure leaves NULL.
 * get_info reports dimensions and requested output requirements without YUV allocation.
 * decode parses THIS input and checks destination capacity/alignment before
 * writing image->format into image->vaddr[0]. Success fills image metadata.
 * The backend finishes all access before returning and never owns or retains
 * the caller's output address.
 */
typedef struct {
    int (*init)(void **decoder_handle);
    int (*get_info)(void *decoder_handle, const void *jpeg, size_t size,
                    im_vf_pixel_format_t format, im_vf_jpegd_info_t *info);
    int (*decode)(void *decoder_handle, const void *jpeg, size_t jpeg_size,
                   im_vf_image_t *image, size_t capacity);
    void (*deinit)(void *decoder_handle);
} im_vf_jpegd_backend_ops_t;

const im_vf_jpegd_backend_ops_t *im_vf_jpegd_backend_get_ops(void);

#endif /* IM_VF_JPEGD_BACKEND_H */
