#ifndef IM_VF_H264D_BACKEND_H
#define IM_VF_H264D_BACKEND_H

#include "im_vf_h264d.h"

/* Each handle owns one stream. The service validates/clears output arguments.
 * Decode copies a picture into caller storage before returning; native frame
 * pointers and caller output addresses must not be retained by the backend.
 */
typedef struct {
    int (*create)(const im_vf_h264d_config_t *config, void **handle_out);
    int (*decode)(void *handle, const void *data, size_t size,
                   im_vf_image_t *image_out, size_t capacity,
                   size_t *consumed_out);
    int (*reset)(void *handle);
    void (*destroy)(void *handle);
} im_vf_h264d_backend_ops_t;

const im_vf_h264d_backend_ops_t *im_vf_h264d_backend_get_ops(void);

#endif /* IM_VF_H264D_BACKEND_H */
