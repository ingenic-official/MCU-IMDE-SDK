#ifndef FACE_REG_BATCH_LOCAL_H
#define FACE_REG_BATCH_LOCAL_H

#include <stdbool.h>
#include <stdint.h>
#include "face_types.h"

image_type_t im_face_reg_batch_local_detect_image_type(const char *path);

int im_face_reg_batch_local_start(void);
int im_face_reg_batch_local_stop(void);
int im_face_reg_batch_local_submit_dir(const char *dir_path, uint32_t group_id);
bool im_face_reg_batch_local_is_running(void);

#endif
