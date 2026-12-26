#ifndef IM_VF_EXAMPLE_H
#define IM_VF_EXAMPLE_H

#include "im_vf_capability.h"
#include "im_vf_osd.h"

#ifdef __cplusplus
extern "C" {
#endif

int example_im_vf_cam_i2d_display_start(void);
void example_im_vf_cam_i2d_display_stop(void);

int example_im_vf_cam_i2d_lvgl_start(void);
void example_im_vf_cam_i2d_lvgl_stop(void);
int example_im_vf_external_i2d_lvgl_start(void);
void example_im_vf_external_i2d_lvgl_stop(void);
int example_im_vf_image_lvgl_start(void);
void example_im_vf_image_lvgl_stop(void);
int example_im_vf_provider_lvgl_start(void);
void example_im_vf_provider_lvgl_stop(void);
int example_im_vf_lvgl_display_start(void);
void example_im_vf_lvgl_display_stop(void);
int example_im_vf_external_i2d_lvgl_copy_start(void);
void example_im_vf_external_i2d_lvgl_copy_stop(void);
int example_im_vf_external_i2d_lvgl_cached_start(void);
void example_im_vf_external_i2d_lvgl_cached_stop(void);
int example_im_vf_h264_i2d_lvgl_start(void);
void example_im_vf_h264_i2d_lvgl_stop(void);
int example_im_vf_h264e_encode_normal_start(void);
int example_im_vf_h264e_i_encode_optimize_start(void);

int example_im_vf_jpegd_start(void);

int example_im_vf_cam_raw_start(void);
void example_im_vf_cam_raw_stop(void);

int example_im_vf_external_input_start(void);

int example_im_vf_cam_i2d_start(void);
void example_im_vf_cam_i2d_stop(void);

int example_im_vf_cam_multi_stream_start(void);
void example_im_vf_cam_multi_stream_stop(void);

int example_im_vf_cam_scaler_display_start(void);
void example_im_vf_cam_scaler_display_stop(void);

int example_im_vf_cam_i2d_ipu_display_start(void);
void example_im_vf_cam_i2d_ipu_display_stop(void);

int example_im_vf_cam_i2d_ipu_ui_overlay_start(void);
void example_im_vf_cam_i2d_ipu_ui_overlay_stop(void);

int example_im_vf_cam_i2d_display_jpege_start(void);
void example_im_vf_cam_i2d_display_jpege_stop(void);
void example_im_vf_cam_i2d_display_jpege_deinit(void);
int example_im_vf_cam_i2d_display_jpege_update_boxes(
    const im_vf_osd_box_t *boxes, size_t count);

int example_im_vf_h264_decode_start(void);

int example_im_vf_cam_jpege_start(void);
void example_im_vf_cam_jpege_stop(void);

int example_im_vf_cam_dual_raw_uvc_start(void);
void example_im_vf_cam_dual_raw_uvc_stop(void);
int example_im_vf_cam_dual_raw_uvc_set_night(bool enable);
int example_im_vf_cam_dual_raw_uvc_set_source(uint8_t camera_id);

#ifdef __cplusplus
}
#endif

#endif /* IM_VF_EXAMPLE_H */
