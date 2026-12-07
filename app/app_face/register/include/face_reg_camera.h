#ifndef FACE_REG_CAMERA_H
#define FACE_REG_CAMERA_H

#include <stdbool.h>
#include "ivs_common.h"
#include "face_common.h"

int im_face_reg_camera_begin(void);
int im_face_reg_camera_cancel(void);
bool im_face_reg_camera_active(void);
int im_face_reg_camera_handle_frame(const im_vf_image_t *frame);

#endif
