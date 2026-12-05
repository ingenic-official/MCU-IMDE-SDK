#include "im_vf_internal.h"

int im_vf_osd_draw_box(im_vf_image_t *image,
                       const im_vf_osd_box_t *box,
                       uint8_t line_width)
{
    (void)image;
    (void)box;
    (void)line_width;
    return IM_VF_ERR_NOT_SUPPORTED;
}

int im_vf_osd_draw_boxes(im_vf_image_t *image,
                         const im_vf_osd_box_t *boxes,
                         size_t box_count,
                         uint8_t line_width)
{
    (void)image;
    (void)boxes;
    (void)box_count;
    (void)line_width;
    return IM_VF_ERR_NOT_SUPPORTED;
}

int im_vf_display_osd_init(uint8_t display_id, size_t max_boxes)
{
    (void)display_id;
    (void)max_boxes;
    return IM_VF_ERR_NOT_SUPPORTED;
}

int im_vf_display_osd_deinit(uint8_t display_id)
{
    (void)display_id;
    return IM_VF_ERR_NOT_SUPPORTED;
}

int im_vf_display_osd_register_source(uint8_t display_id,
                                      uint8_t source_id,
                                      size_t box_capacity,
                                      uint8_t line_width)
{
    (void)display_id;
    (void)source_id;
    (void)box_capacity;
    (void)line_width;
    return IM_VF_ERR_NOT_SUPPORTED;
}

int im_vf_display_osd_update(uint8_t display_id,
                             uint8_t source_id,
                             const im_vf_osd_box_t *boxes,
                             size_t count)
{
    (void)display_id;
    (void)source_id;
    (void)boxes;
    (void)count;
    return IM_VF_ERR_NOT_SUPPORTED;
}

int im_vf_display_osd_set_enable(uint8_t display_id,
                                 uint8_t source_id,
                                 bool enable)
{
    (void)display_id;
    (void)source_id;
    (void)enable;
    return IM_VF_ERR_NOT_SUPPORTED;
}

int im_vf_display_osd_clear(uint8_t display_id, uint8_t source_id)
{
    (void)display_id;
    (void)source_id;
    return IM_VF_ERR_NOT_SUPPORTED;
}

bool im_vf_display_osd_has_content(uint8_t display_id)
{
    (void)display_id;
    return false;
}

int im_vf_display_osd_render_clipped(uint8_t display_id, im_vf_image_t *image,
    int origin_x, int origin_y, const im_vf_rect_t *clip_rect)
{
    (void)clip_rect;
    return im_vf_display_osd_render(display_id, image, origin_x, origin_y);
}

int im_vf_display_osd_render(uint8_t display_id, im_vf_image_t *image,
                             int origin_x, int origin_y)
{
    (void)display_id;
    (void)image;
    (void)origin_x;
    (void)origin_y;
    return IM_VF_ERR_NOT_SUPPORTED;
}
