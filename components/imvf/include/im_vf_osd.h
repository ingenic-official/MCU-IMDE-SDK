#ifndef IM_VF_OSD_H
#define IM_VF_OSD_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "im_vf_frame.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    IM_VF_OSD_COLOR_RED = 0,
    IM_VF_OSD_COLOR_GREEN,
    IM_VF_OSD_COLOR_BLUE,
    IM_VF_OSD_COLOR_YELLOW,
    IM_VF_OSD_COLOR_CYAN,
    IM_VF_OSD_COLOR_COUNT,
} im_vf_osd_color_t;

typedef struct {
    int x;
    int y;
    int width;
    int height;
    im_vf_osd_color_t color;
    bool valid;
} im_vf_osd_box_t;

/* Synchronous, allocation-free drawing; no OSD/Graph initialization required.
 * Supports NV12/NV21/GREY/RGB565/ARGB8888/YUYV. RGB565 uses native 16-bit R5G6B5;
 * ARGB8888 uses native 0xAARRGGBB (BGRA bytes on this little-endian SoC), A=FF.
 * YUV/GREY retain the existing OSD palette. No alpha blending is performed.
 *
 * Coordinates are local image pixels, with width/height defining a half-open
 * rectangle. The clipped rectangle is outlined inward. valid=false entries
 * and wholly off-screen boxes are skipped. Valid boxes need positive sizes.
 * Line width is clamped to 1..8 (zero selects 1); later boxes overwrite earlier
 * ones. NV12/NV21 require even image dimensions; chroma covers shared 2x2 cells.
 *
 * A zero stride selects the packed default. For NV12/NV21, a NULL UV address
 * derives UV immediately after stride[0]*height bytes; otherwise planes and
 * strides are independent. data_size, when nonzero, bounds the total payload;
 * each supplied plane's capacity remains the caller's responsibility.
 *
 * The caller owns exclusive write access and all DMA/cache synchronization.
 * No image address is retained. Different images may be drawn concurrently.
 * Empty lists are a no-op on a non-NULL image. Invalid list arguments fail
 * before drawing any pixels. */
int im_vf_osd_draw_box(im_vf_image_t *image,
                       const im_vf_osd_box_t *box,
                       uint8_t line_width);
int im_vf_osd_draw_boxes(im_vf_image_t *image,
                         const im_vf_osd_box_t *boxes,
                         size_t box_count,
                         uint8_t line_width);

/* Acquire/release one reference to the OSD state for display_id. Graph init
 * acquires a reference for each enabled OSD display; Graph deinit releases it.
 * Standalone display users can pair these directly. Last release frees the
 * source lists. Identical display ids share the same source namespace.
 * Zero max_boxes_per_display selects 10; it cannot exceed the build limit
 * IM_VF_CFG_OSD_MAX_UPDATE_BOXES. Sum of source capacities cannot exceed this
 * display limit. Registration allocates box metadata only. */
int im_vf_display_osd_init(uint8_t display_id, size_t max_boxes_per_display);
int im_vf_display_osd_deinit(uint8_t display_id);

/* Sources are ids in [0, IM_VF_CFG_OSD_MAX_SOURCES). Registering again clears
 * that source. Updates copy the array and return IM_VF_OK, never a box count.
 * Oversized updates fail without replacing the previous list. NULL/0 clears.
 *
 * Submitted coordinates are display pixels: callers map algorithm rotation,
 * scale and crop before updating. The existing display path applies its local
 * buffer origin. The complete frame's box lists are snapshotted under lock,
 * then drawn unlocked in ascending source_id order.
 * Display OSD normally runs on owned output before FB submit, above composed
 * UI, using the latest list at that time. A private build macro can restore
 * pre-compose drawing; see the component example README. Lists have no frame ID.
 * Updates do not trigger refresh: they appear on the next display render;
 * independent refresh uses im_vf_display_request_refresh() when configured. */
int im_vf_display_osd_register_source(uint8_t display_id,
                                      uint8_t source_id,
                                      size_t box_capacity,
                                      uint8_t line_width);
int im_vf_display_osd_update(uint8_t display_id,
                             uint8_t source_id,
                             const im_vf_osd_box_t *boxes,
                             size_t count);
int im_vf_display_osd_set_enable(uint8_t display_id,
                                 uint8_t source_id,
                                 bool enable);
int im_vf_display_osd_clear(uint8_t display_id,
                            uint8_t source_id);

#ifdef __cplusplus
}
#endif

#endif /* IM_VF_OSD_H */
