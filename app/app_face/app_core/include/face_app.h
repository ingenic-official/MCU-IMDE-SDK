#ifndef FACE_APP_H
#define FACE_APP_H

#include <stdbool.h>
#include "face_types.h"

int im_face_app_start(void);
int im_face_app_stop(void);
bool im_face_app_ready(void);

void im_face_app_set_mode(im_face_mode mode);
im_face_mode im_face_app_get_mode(void);

void im_face_app_clear_boxes(void);
int im_face_app_get_reg_count(void);
void im_face_app_display_source_apply(void);
void im_face_app_set_display_source(int display_source);
int im_face_app_get_display_source(void);
void im_face_app_set_live_provider(im_face_live_provider_t provider);
im_face_live_provider_t im_face_app_get_live_provider(void);

#endif
