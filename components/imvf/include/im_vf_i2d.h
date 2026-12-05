#ifndef IM_VF_I2D_H
#define IM_VF_I2D_H

#include "im_vf_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* I2D/rotator configuration for frames derived immediately after camera capture. */
typedef struct {
    bool enable;                                 /* Process every frame on this stream through I2D. */
    im_vf_rotation_t rotation;                   /* Rotation angle. */
    im_vf_pixel_format_t dst_format;             /* Format conversion target. INVALID means same as source. */
} im_vf_i2d_cfg_t;

/* Parameters for one standalone I2D operation. The graph stage enable flag is not required. */
typedef struct {
    im_vf_rotation_t rotation;                   /* Rotation angle. */
    im_vf_pixel_format_t dst_format;             /* Format conversion target. INVALID means same as source. */
} im_vf_i2d_process_params_t;

/*
 * Acquire one process-level reference to the shared I2D capability.
 * Every successful init must be paired with one deinit by the same caller.
 * The reference must remain held until all that caller's process operations
 * have returned.  A failed final deinit keeps the reference and may be
 * retried; a later caller must not invoke the SDK I2D entry points directly.
 */
int im_vf_i2d_init(void);

/* Synchronous I2D operation. The function serializes the single hardware block internally. */
int im_vf_i2d_process(const im_vf_image_t *src, im_vf_image_t *dst,
                      const im_vf_i2d_process_params_t *params);

/* Release one process-level reference to the shared I2D capability. */
int im_vf_i2d_deinit(void);

#ifdef __cplusplus
}
#endif

#endif /* IM_VF_I2D_H */
