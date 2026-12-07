#ifndef IM_VF_JPEGE_H
#define IM_VF_JPEGE_H

#include <stdint.h>

#include "im_vf_config.h"
#include "im_vf_frame.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * The hardware uses a quantization parameter.  Lower values normally keep
 * more image detail.  The valid hardware range is 0..98; zero selects the
 * IMVF default.
 */
typedef struct {
    uint8_t qp;
} im_vf_jpege_encode_cfg_t;

/* The output storage is owned by the caller and is never freed by IMVF. */
typedef struct {
    void *data;
    uint32_t capacity;
    uint32_t size;
} im_vf_jpege_output_t;

/* Acquire one reference to the shared JPEG encoder service. */
int im_vf_jpege_init(void);

/* Encode one frame synchronously.  All hardware access is serialized. */
int im_vf_jpege_encode_frame(const im_vf_image_t *src,
                            const im_vf_jpege_encode_cfg_t *cfg,
                            im_vf_jpege_output_t *output);

/* Release one reference to the shared JPEG encoder service. */
int im_vf_jpege_deinit(void);

#ifdef __cplusplus
}
#endif

#endif /* IM_VF_JPEGE_H */
