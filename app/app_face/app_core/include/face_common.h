#ifndef FACE_COMMON_H
#define FACE_COMMON_H

#include "im_vf_img_circular_buffer.h"
#include "ivs_common.h"
#include "ivs_inf_faceCap.h"

typedef enum {
    IM_FACE_CLASS_FACE = 0, /* Face */
    IM_FACE_CLASS_HEAD = 1, /* Head */
} im_face_class_type_t;

/* Convert im_vf_image_t to the algorithm input IVSFrame; caller sets sensor_index by RGB/IR. */
void im_face_img_convert_ivs(const im_vf_image_t *frame, IVSFrame *sframe);

/* Select the box with the largest show_box area. */
int im_face_select_max_box(const facecap_param_output_t *result,
                           const int *indices,
                           int count);

#endif
