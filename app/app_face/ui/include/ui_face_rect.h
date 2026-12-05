#ifndef UI_FACE_RECT_H
#define UI_FACE_RECT_H

#include "lvgl.h"

// Face state definition (can be extended as needed)
typedef enum {
    IM_RECT_COLOR_RED,
    IM_RECT_COLOR_GREEN,
    IM_RECT_COLOR_WHITE,
} im_rect_color_t;

// Face box data structure
typedef struct {
    int x;                 // Top-left x in video source coordinates
    int y;                 // Top-left y in video source coordinates
    int width;             // Face box width (video source coordinates)
    int height;            // Face box height (video source coordinates)
    im_rect_color_t color; // Color
    bool is_valid;         // Whether the box is valid
} face_lvgl_box_t;

/**
 * Initialize the face box drawing module
 * @param parent Transparent layer already created (such as lv_canvas)
 * @param src_w Video source width
 * @param src_h Video source height
 */
void face_box_renderer_init(lv_obj_t *parent, int src_w, int src_h);

/**
 * Refresh face boxes in batch
 * @param boxes Face box array (video source coordinates)
 * @param count Number of face boxes
 */
void face_boxes_refresh(const face_lvgl_box_t *boxes, uint32_t count);

/**
 * Destroy the module (the parent passed in is not affected)
 */
void face_box_renderer_deinit(void);

#endif // UI_FACE_RECT_H
