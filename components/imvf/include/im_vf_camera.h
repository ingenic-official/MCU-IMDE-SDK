#ifndef IM_VF_CAMERA_H
#define IM_VF_CAMERA_H

#include "im_vf_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Camera information normalized for IMVF.
 *
 * The layout follows the new camera middleware status semantics.  The legacy
 * SDK backend only fills paddr/mapped_mem when its public camera_info fields
 * contain usable values; otherwise they remain zero/NULL.
 */
typedef struct {
    uint32_t width;
    uint32_t height;
    im_vf_pixel_format_t pixel_format;
    uint32_t line_length;
    uint32_t frame_size;
    uint32_t frame_align_size;
    uint32_t uv_data_offset;
    uint32_t frame_count;
    uintptr_t paddr;
    void *mapped_mem;
} im_vf_camera_info_t;

/* Camera stream configuration owned by the graph. */
typedef struct {
    uint8_t camera_id;                           /* Camera index used by driver camera_detect/open code. */
    bool enable;                                 /* Whether this camera participates in the graph. */
    uint16_t expect_width;                       /* Reserved; current SDKs keep the sensor-selected size. */
    uint16_t expect_height;                      /* Reserved; current SDKs keep the sensor-selected size. */
    im_vf_pixel_format_t expect_format;          /* New SDK requests it; legacy SDK validates it. */
    uint8_t fps;                                 /* Optional camera FPS request; zero means use sensor default. */
    uint8_t thread_stack_kb;                     /* Capture thread stack in KB. Zero selects default. */
} im_vf_camera_cfg_t;

void *im_vf_camera_get_handle(im_vf_graph_t *graph, uint8_t camera_id);

/* Synchronous controls for an already opened Camera. The caller must keep
 * the handle alive until each call returns; do not overlap Graph cleanup.
 * Values/units follow the SDK and sensor without conversion or clamping.
 * Runtime setters do not change Graph configuration or coordinate with AE.
 * Returns OK, INVALID_ARG, or DRIVER (original SDK error is logged).
 * Camera-disabled builds return NOT_SUPPORTED. Getter outputs are valid only
 * on success. The FPS getter reads sensor configuration, not measured FPS. */
int im_vf_camera_set_fps(void *camera_handle, uint32_t fps);
int im_vf_camera_get_fps(void *camera_handle, uint32_t *fps_out);
int im_vf_camera_set_gain(void *camera_handle, uint32_t gain);
int im_vf_camera_get_gain(void *camera_handle, uint32_t *gain_out);
int im_vf_camera_set_exposure(void *camera_handle, uint32_t exposure);
int im_vf_camera_get_exposure(void *camera_handle, uint32_t *exposure_out);

int im_vf_camera_query_info(im_vf_graph_t *graph, uint8_t camera_id,
                            im_vf_camera_info_t *info_out);
/* Legacy compatibility: returns the old SDK camera_info pointer when available. */
const void *im_vf_camera_get_info(im_vf_graph_t *graph, uint8_t camera_id);

#ifdef __cplusplus
}
#endif

#endif /* IM_VF_CAMERA_H */
