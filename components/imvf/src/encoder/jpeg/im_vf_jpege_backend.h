#ifndef IM_VF_JPEGE_BACKEND_H
#define IM_VF_JPEGE_BACKEND_H

#include <stdbool.h>
#include <stdint.h>

#include "im_vf_frame.h"

typedef struct {
    im_vf_pixel_format_t format;
    uint16_t width;
    uint16_t height;
    uint32_t stride[3];
    void *vaddr[3];
    uint32_t data_size;
    void *jpeg_data;
    uint32_t jpeg_capacity;
} im_vf_jpege_backend_frame_t;

int im_vf_jpege_backend_init(void);
void im_vf_jpege_backend_deinit(void);
int im_vf_jpege_backend_encode(const im_vf_jpege_backend_frame_t *frame,
                              uint8_t qp,
                              uint32_t *jpeg_size);

/* New SDK requires IMVF to normalize DMA addresses before encoding. */
bool im_vf_jpege_backend_requires_dma_alignment(void);

#endif /* IM_VF_JPEGE_BACKEND_H */
