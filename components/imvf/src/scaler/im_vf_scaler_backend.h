#ifndef IM_VF_SCALER_BACKEND_H
#define IM_VF_SCALER_BACKEND_H

#include "im_vf_scaler.h"

typedef struct {
    int (*init)(void **context_out);
    int (*process)(void *context,
                   const im_vf_image_t *src,
                   im_vf_image_t *dst);
    int (*deinit)(void *context);
} im_vf_scaler_backend_ops_t;

const im_vf_scaler_backend_ops_t *im_vf_scaler_backend_get_ops(void);

#endif /* IM_VF_SCALER_BACKEND_H */
