#ifndef IM_VF_CAMERA_BACKEND_H
#define IM_VF_CAMERA_BACKEND_H

#include <stdint.h>

#include "im_vf_camera.h"
#include "im_camera_vic.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    IM_VF_CAMERA_WAIT_OK = 0,
    IM_VF_CAMERA_WAIT_STREAM_OFF,
    IM_VF_CAMERA_WAIT_DMA_ERROR,
    IM_VF_CAMERA_WAIT_TIMEOUT,
    IM_VF_CAMERA_WAIT_NOT_READY,
    IM_VF_CAMERA_WAIT_DRIVER_ERROR,
} im_vf_camera_wait_error_t;

typedef struct {
    int (*open)(uint8_t camera_id,
                const im_vf_camera_cfg_t *cfg,
                void **device_out,
                im_vf_camera_info_t *info_out);

    int (*set_format)(void *device,
                      im_vf_pixel_format_t format,
                      im_vf_camera_info_t *info_out);

    int (*set_fps)(void *device, uint32_t fps);
    int (*start)(void *device);
    /* Returns an SDK error_code_t, unlike the IMVF results of other ops.
     * frame_out is valid only on IM_OK. Return its vaddr with put_frame(). */
    error_code_t (*wait_frame)(void *device,
                               camera_frame_info_t *frame_out,
                               uint32_t timeout_ms);
    int (*put_frame)(void *device, void *buffer);
    im_vf_camera_wait_error_t (*get_frame_error)(void *device);
    int (*recover)(void *device, im_vf_camera_wait_error_t error);
    int (*get_info)(void *device, im_vf_camera_info_t *info_out);
    int (*stop)(void *device);
    int (*close)(void *device);

    /* Legacy compatibility only. New middleware backend returns NULL. */
    const void *(*get_legacy_info)(void *device);
} im_vf_camera_backend_ops_t;

const im_vf_camera_backend_ops_t *im_vf_camera_backend_get_ops(void);

#ifdef __cplusplus
}
#endif

#endif /* IM_VF_CAMERA_BACKEND_H */
