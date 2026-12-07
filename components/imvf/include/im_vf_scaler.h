#ifndef IM_VF_SCALER_H
#define IM_VF_SCALER_H

#include "im_vf_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Hardware scaler configuration. Scaling is explicit, crop is handled by display src_rect. */
typedef struct {
    bool enable;                                 /* Process every frame on this stream through the scaler. */
    im_vf_frame_type_t input_type;               /* RAW or I2D input. I2D requires i2d.enable. */
    im_vf_size_t dst_size;                       /* Scaler output size. Both fields must be non-zero when enabled. */
} im_vf_scaler_cfg_t;

/* Acquire one process-level reference to the shared scaler capability. */
int im_vf_scaler_init(void);

/* Synchronous scaler operation. The destination frame supplies its size and format. */
int im_vf_scaler_process(const im_vf_image_t *src, im_vf_image_t *dst);

/* Release one process-level reference to the shared scaler capability. */
int im_vf_scaler_deinit(void);

#ifdef __cplusplus
}
#endif

#endif /* IM_VF_SCALER_H */
