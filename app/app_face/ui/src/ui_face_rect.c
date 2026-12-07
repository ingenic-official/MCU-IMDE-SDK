#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include "ui_face_rect.h"

#define MAX_BOX_NUM 10

// Global drawing carrier (video_parent is used directly, no extra overlay needed)
static lv_obj_t *video_parent; // Transparent layer passed in from outside
static lv_color_t *canvas_buf; // Uses the video_parent buffer directly
static lv_coord_t video_disp_width;
static lv_coord_t video_disp_height;
static int video_src_width;
static int video_src_height;

// Partial refresh state (face boxes of the previous frame)
static face_lvgl_box_t prev_boxes[MAX_BOX_NUM] = {0};
static uint32_t prev_count = 0;

/**
 * Get the LVGL color value for a color enum
 */
static lv_color_t get_face_color(im_rect_color_t color)
{
    switch (color) {
    case IM_RECT_COLOR_GREEN:
        return lv_color_hex(0x00FF00);
    case IM_RECT_COLOR_RED:
        return lv_color_hex(0xFF0000);
    case IM_RECT_COLOR_WHITE:
        return lv_color_hex(0xFFFFFF);
    default:
        return lv_color_hex(0xFFFFFF);
    }
}

/**
 * Coordinate conversion: video source -> screen
 */
static void convert_coords(int *x, int *y, int *w, int *h)
{
    if (video_src_width == 0 || video_src_height == 0)
        return;

    float scale_x = (float)video_disp_width / video_src_width;
    float scale_y = (float)video_disp_height / video_src_height;

    *x = (int)(*x * scale_x + 0.5f);
    *y = (int)(*y * scale_y + 0.5f);
    *w = (int)(*w * scale_x + 0.5f);
    *h = (int)(*h * scale_y + 0.5f);
}

/**
 * Fill a horizontal run of pixels
 */
static void fill_hline(int y, int x1, int x2, lv_color_t color)
{
    if (y < 0 || y >= video_disp_height)
        return;
    if (x1 < 0)
        x1 = 0;
    if (x2 >= video_disp_width)
        x2 = video_disp_width - 1;
    if (x1 > x2)
        return;

    lv_color_t *line_start = canvas_buf + y * video_disp_width;
    lv_color_t *pixel_start = line_start + x1;
    uint32_t pixel_count = x2 - x1 + 1;

    memset(pixel_start, color.full, pixel_count * sizeof(lv_color_t));
}

/**
 * Draw a rectangle border
 */
static void draw_rect_border(int x, int y, int w, int h, int line_width, lv_color_t color)
{
    int x_end = x + w - 1;
    int y_end = y + h - 1;

    // Draw the top and bottom borders
    for (int i = 0; i < line_width; i++) {
        fill_hline(y + i, x + i, x_end - i, color);
        fill_hline(y_end - i, x + i, x_end - i, color);
    }

    // Draw the left and right borders (skip the parts overlapping the top/bottom)
    int y_start = y + line_width;
    int y_stop = y_end - line_width;
    if (y_start <= y_stop) {
        for (int i = 0; i < line_width; i++) {
            for (int cy = y_start; cy <= y_stop; cy++) {
                fill_hline(cy, x + i, x + i, color);
                fill_hline(cy, x_end - i, x_end - i, color);
            }
        }
    }
}

/**
 * Draw a filled rectangle (corner marker)
 */
static void draw_fill_rect(int x, int y, int w, int h, lv_color_t color)
{
    int x_end = x + w - 1;
    int y_end = y + h - 1;
    if (x > x_end || y > y_end)
        return;

    for (int cy = y; cy <= y_end; cy++) {
        fill_hline(cy, x, x_end, color);
    }
}

/**
 * Draw a single face box
 */
static void draw_face_box(const face_lvgl_box_t *box)
{
    if (!box->is_valid || canvas_buf == NULL)
        return;

    int x = box->x, y = box->y, w = box->width, h = box->height;
    convert_coords(&x, &y, &w, &h);

    lv_color_t color = get_face_color(box->color);
    int line_width = 2;

    draw_rect_border(x, y, w, h, line_width, color);

    const int corner_size = 4;
    switch (box->color) {
    case IM_RECT_COLOR_GREEN:
        draw_fill_rect(x, y, corner_size, corner_size, color);
        break;
    case IM_RECT_COLOR_RED:
        draw_fill_rect(x + w - corner_size, y, corner_size, corner_size, color);
        break;
    case IM_RECT_COLOR_WHITE:
        draw_fill_rect(x, y + h - corner_size, corner_size, corner_size, color);
        break;
    default:
        break;
    }
}

/**
 * Partially clear the face boxes of the previous frame
 */
static void clear_prev_faces()
{
    if (canvas_buf == NULL || prev_count == 0)
        return;

    lv_color_t transparent = lv_color_make(0, 0, 0);

    for (uint32_t i = 0; i < prev_count; i++) {
        if (!prev_boxes[i].is_valid)
            continue;

        int x = prev_boxes[i].x, y = prev_boxes[i].y, w = prev_boxes[i].width, h = prev_boxes[i].height;
        convert_coords(&x, &y, &w, &h);

        const int expand = 5;
        int x1 = x - expand, y1 = y - expand;
        int x2 = x + w - 1 + expand, y2 = y + h - 1 + expand;

        if (x1 < 0)
            x1 = 0;
        if (y1 < 0)
            y1 = 0;
        if (x2 >= video_disp_width)
            x2 = video_disp_width - 1;
        if (y2 >= video_disp_height)
            y2 = video_disp_height - 1;
        if (x1 > x2 || y1 > y2)
            continue;

        for (int cy = y1; cy <= y2; cy++) {
            fill_hline(cy, x1, x2, transparent);
        }
    }
}

/**
 * Refresh face boxes in batch (drawn directly on video_parent)
 */
void face_boxes_refresh(const face_lvgl_box_t *boxes, uint32_t count)
{
    if (canvas_buf == NULL || video_parent == NULL)
        return;
    if (count > MAX_BOX_NUM)
        count = MAX_BOX_NUM;

    // 1. Partially clear the previous frame
    clear_prev_faces();

    // 2. Save the face boxes of the current frame
    prev_count = count;
    if (count > 0 && boxes != NULL) {
        memcpy(prev_boxes, boxes, count * sizeof(face_lvgl_box_t));
    } else {
        memset(prev_boxes, 0, sizeof(prev_boxes));
    }

    // 3. Draw the new boxes
    for (uint32_t i = 0; i < count; i++) {
        draw_face_box(&boxes[i]);
    }

    // 4. Refresh the display (invalidates video_parent directly)
    lv_obj_invalidate(video_parent);
}

/**
 * Initialize the module (video_parent is used directly as the drawing carrier)
 */
void face_box_renderer_init(lv_obj_t *parent, int src_w, int src_h)
{
    // Save the transparent layer passed in from outside
    video_parent = parent;
    video_src_width = src_w;
    video_src_height = src_h;

    // Get the video_parent size (assuming its size is already set correctly)
    video_disp_width = lv_obj_get_width(video_parent);
    video_disp_height = lv_obj_get_height(video_parent);

    // Get the video_parent buffer directly (assuming it is an lv_canvas)
    canvas_buf = (lv_color_t *)lv_canvas_get_buffer(video_parent);

    // Initialize the previous-frame data
    prev_count = 0;
    memset(prev_boxes, 0, sizeof(prev_boxes));
}

/**
 * Destroy the module (video_parent is not deleted, only internal resources are cleared)
 */
void face_box_renderer_deinit(void)
{
    // Do not free video_parent or its buffer (managed by the caller)
    video_parent = NULL;
    canvas_buf = NULL;
    prev_count = 0;
    memset(prev_boxes, 0, sizeof(prev_boxes));
}
