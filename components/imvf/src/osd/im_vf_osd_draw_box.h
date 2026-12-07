#ifndef IM_VF_OSD_DRAW_BOX_H
#define IM_VF_OSD_DRAW_BOX_H

#include "im_vf_osd.h"

typedef struct {
    im_vf_osd_box_t box;
    uint8_t line_width;
} im_vf_osd_render_item_t;

int im_vf_osd_render_items(im_vf_image_t *image,
                           const im_vf_osd_render_item_t *items,
                           size_t item_count,
                           int origin_x,
                           int origin_y);

int im_vf_osd_render_items_clipped(im_vf_image_t *image,
    const im_vf_osd_render_item_t *items, size_t item_count,
    int origin_x, int origin_y, const im_vf_rect_t *clip_rect);

#endif /* IM_VF_OSD_DRAW_BOX_H */
