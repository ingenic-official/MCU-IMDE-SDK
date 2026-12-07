#ifndef FACE_DATA_H
#define FACE_DATA_H

#include <stdbool.h>
#include <stddef.h>
#include "im_vf_img_circular_buffer.h"
#include "im_vf.h"

int im_face_data_init(size_t capacity, size_t max_data_size);
void im_face_data_deinit(void);
int im_face_data_service_init(im_vf_graph_t *graph);
void im_face_data_service_deinit(void);
bool im_face_data_read(const im_vf_image_t **frame);
void im_face_data_release(const im_vf_image_t *frame);
void im_face_data_set_enabled(bool enabled);
void im_face_data_reset_seq(void);
void im_face_set_save_pic(void);
void im_face_save_pic(const im_vf_image_t *frame);

#endif

