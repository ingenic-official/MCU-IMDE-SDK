#ifndef FACE_DISPLAY_H
#define FACE_DISPLAY_H

#include <stdbool.h>
#include <stddef.h>
#include "im_vf_osd.h"

#define FACE_OSD_BUSINESS_RGB 0U
#define FACE_OSD_BUSINESS_IR  1U

int im_face_display_init(void);
void im_face_display_deinit(void);

int im_face_display_set_source(int display_source);

int im_face_display_update_boxes(int display_source,
                                 const im_vf_osd_box_t *boxes,
                                 size_t count);
void im_face_display_clear_boxes(int display_source);
void im_face_display_clear_all_boxes(void);

/**
 * Show or hide the face boxes on the LCD without stopping detection.
 * @param visible false hides the boxes, true draws them again.
 */
void im_face_display_set_boxes_visible(bool visible);

bool im_face_display_is_target_visible(int display_source,
                                       int x, int y, int w, int h);

#endif

