#include "im_vf_display_internal.h"

#if IM_VF_DISPLAY_OSD_DRAW_ON_FB
/* Only the full-width NV12 region planner requests this operation. The writer
 * owns the output and IPU has completed before any border is touched. */
static int fill_nv12_output_border(im_vf_image_t *output_image,
    const im_vf_rect_t *render_rect)
{
    size_t top_rows;
    size_t bottom_start;
    size_t bottom_rows;
    int result = im_vf_image_validate(output_image);
    if (result != IM_VF_OK)
        return result;
    if (output_image->format != IM_VF_FMT_NV12 || render_rect->x != 0 ||
        render_rect->y < 0 || render_rect->h <= 0 || render_rect->w <= 0 ||
        (uint32_t)render_rect->w != output_image->width ||
        (uint32_t)render_rect->y + render_rect->h > output_image->height ||
        ((render_rect->y | render_rect->h) & 1U))
        return IM_VF_ERR_INVALID_ARG;
    top_rows = (size_t)render_rect->y;
    bottom_start = top_rows + (size_t)render_rect->h;
    bottom_rows = output_image->height - bottom_start;
    memset(output_image->vaddr[0], 0, top_rows * output_image->stride[0]);
    memset((uint8_t *)output_image->vaddr[0] + bottom_start * output_image->stride[0],
        0, bottom_rows * output_image->stride[0]);
    memset(output_image->vaddr[1], 0x80, top_rows / 2U * output_image->stride[1]);
    memset((uint8_t *)output_image->vaddr[1] + bottom_start / 2U * output_image->stride[1],
        0x80, bottom_rows / 2U * output_image->stride[1]);
    return IM_VF_OK;
}
#endif

int im_vf_display_finish_output(im_vf_frame_t *output_frame,
    const im_vf_rect_t *output_rect, im_vf_display_postprocess_t *postprocess)
{
    if (!output_frame || !output_rect || !postprocess)
        return IM_VF_ERR_INVALID_ARG;
#if IM_VF_DISPLAY_OSD_DRAW_ON_FB
    int result;
    if (postprocess->fill_nv12_border) {
        result = fill_nv12_output_border(&output_frame->image, &postprocess->render_rect);
        if (result != IM_VF_OK)
            return result;
        postprocess->fill_nv12_border = false;
    }
    if (postprocess->draw_osd) {
        result = im_vf_display_osd_render_clipped(postprocess->display_id,
            &output_frame->image, output_rect->x, output_rect->y,
            &postprocess->osd_clip_rect);
        if (result != IM_VF_OK)
            return result;
        postprocess->draw_osd = false;
    }
#endif
    return IM_VF_OK;
}
