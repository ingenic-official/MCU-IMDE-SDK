#include <string.h>
#include "os/mutex.h"
#include "face_display.h"
#include "face_internal.h"
#include "im_vf_osd.h"

static DEFINE_MUTEX(g_face_display_lock);
static bool g_face_display_inited;
static bool g_face_display_boxes_hidden;
static int g_face_display_source = IM_FACE_DISPLAY_SOURCE_DEFAULT;

static uint8_t im_face_display_to_business(int display_source)
{
    return (display_source == IM_FACE_DISPLAY_SOURCE_IR) ?
           FACE_OSD_BUSINESS_IR : FACE_OSD_BUSINESS_RGB;
}

/* Only the box source that is currently displayed stays enabled; hidden boxes keep the
 * sources disabled so the overlays are not rendered, while their content keeps updating. */
static void im_face_display_set_business_state(int display_source)
{
    bool show_ir = (display_source == IM_FACE_DISPLAY_SOURCE_IR) &&
                   !g_face_display_boxes_hidden;
    bool show_rgb = !show_ir && !g_face_display_boxes_hidden;

    im_vf_display_osd_set_enable(FACE_VF_DISPLAY_LCD0, FACE_OSD_BUSINESS_RGB, show_rgb);
    im_vf_display_osd_set_enable(FACE_VF_DISPLAY_LCD0, FACE_OSD_BUSINESS_IR, show_ir);
    if (!show_rgb) {
        im_vf_display_osd_clear(FACE_VF_DISPLAY_LCD0, FACE_OSD_BUSINESS_RGB);
    }
    if (!show_ir) {
        im_vf_display_osd_clear(FACE_VF_DISPLAY_LCD0, FACE_OSD_BUSINESS_IR);
    }
}

static void im_face_display_adjust_box_above_h(im_vf_osd_box_t *box, int h)
{
    int truncated_height;
    float ratio;

    if (!box || !box->valid || box->height <= 0) {
        return;
    }

    if (box->y >= h) {
        return;
    }

    truncated_height = h - box->y;
    ratio = (float)truncated_height / box->height;
    if (ratio >= (1.0f / 3.0f)) {
        box->valid = false;
        return;
    }

    box->y = h;
    box->height -= truncated_height;
    if (box->height <= 0) {
        box->valid = false;
        box->height = 0;
    }
}

static void im_face_display_map_box(const im_vf_osd_box_t *src,
                                    im_vf_osd_box_t *dst)
{
    if (!src || !dst) {
        return;
    }

    dst->x = FACE_VIDEO_DST_X + (src->x - FACE_VIDEO_SRC_X) * FACE_VIDEO_DST_W / FACE_VIDEO_SRC_W;
    dst->y = FACE_VIDEO_DST_Y + (src->y - FACE_VIDEO_SRC_Y) * FACE_VIDEO_DST_H / FACE_VIDEO_SRC_H;
    dst->width = src->width * FACE_VIDEO_DST_W / FACE_VIDEO_SRC_W;
    dst->height = src->height * FACE_VIDEO_DST_H / FACE_VIDEO_SRC_H;
    dst->color = src->color;
    dst->valid = src->valid &&
                    dst->width > 0 && dst->height > 0 &&
                    dst->x + dst->width > 0 &&
                    dst->y + dst->height > 0 &&
                    dst->x < FACE_LCD_WIDTH &&
                    dst->y < FACE_LCD_HEIGHT;
}

int im_face_display_init(void)
{
    os_mutex_lock(&g_face_display_lock);
    if (g_face_display_inited) {
        os_mutex_unlock(&g_face_display_lock);
        return 0;
    }

    if (im_vf_display_osd_register_source(FACE_VF_DISPLAY_LCD0, FACE_OSD_BUSINESS_RGB,
                                    IM_FACE_REC_MAX_FACE_NUM,
                                    IM_FACE_REC_DRAW_LINE_WIDTH) < 0) {
        os_mutex_unlock(&g_face_display_lock);
        return -1;
    }
    if (im_vf_display_osd_register_source(FACE_VF_DISPLAY_LCD0, FACE_OSD_BUSINESS_IR,
                                    IM_FACE_REC_MAX_FACE_NUM,
                                    IM_FACE_REC_DRAW_LINE_WIDTH) < 0) {
        os_mutex_unlock(&g_face_display_lock);
        return -1;
    }

    g_face_display_inited = true;
    im_face_display_set_business_state(g_face_display_source);
    os_mutex_unlock(&g_face_display_lock);
    return 0;
}

void im_face_display_deinit(void)
{
    os_mutex_lock(&g_face_display_lock);
    if (!g_face_display_inited) {
        os_mutex_unlock(&g_face_display_lock);
        return;
    }

    im_vf_display_osd_clear(FACE_VF_DISPLAY_LCD0, FACE_OSD_BUSINESS_RGB);
    im_vf_display_osd_clear(FACE_VF_DISPLAY_LCD0, FACE_OSD_BUSINESS_IR);
    im_vf_display_osd_set_enable(FACE_VF_DISPLAY_LCD0, FACE_OSD_BUSINESS_RGB, false);
    im_vf_display_osd_set_enable(FACE_VF_DISPLAY_LCD0, FACE_OSD_BUSINESS_IR, false);
    g_face_display_boxes_hidden = false;
    g_face_display_inited = false;
    os_mutex_unlock(&g_face_display_lock);
}

int im_face_display_set_source(int display_source)
{
    if (display_source != IM_FACE_DISPLAY_SOURCE_RGB &&
        display_source != IM_FACE_DISPLAY_SOURCE_IR) {
        return -1;
    }

    os_mutex_lock(&g_face_display_lock);
    g_face_display_source = display_source;
    if (g_face_display_inited) {
        im_face_display_set_business_state(display_source);
    }
    os_mutex_unlock(&g_face_display_lock);
    return 0;
}

int im_face_display_update_boxes(int display_source,
                                 const im_vf_osd_box_t *boxes,
                                 size_t count)
{
    im_vf_osd_box_t osd_boxes[IM_FACE_REC_MAX_FACE_NUM];
    size_t i;
    size_t valid_count = 0;
    uint8_t business;
    int ret;

    if (display_source != IM_FACE_DISPLAY_SOURCE_RGB &&
        display_source != IM_FACE_DISPLAY_SOURCE_IR) {
        return -1;
    }

    business = im_face_display_to_business(display_source);
    if (boxes == NULL || count == 0) {
        os_mutex_lock(&g_face_display_lock);
        im_vf_display_osd_clear(FACE_VF_DISPLAY_LCD0, business);
        os_mutex_unlock(&g_face_display_lock);
        return 0;
    }

    if (count > IM_FACE_REC_MAX_FACE_NUM) {
        count = IM_FACE_REC_MAX_FACE_NUM;
    }

    for (i = 0; i < count; i++) {
        im_vf_osd_box_t clipped = boxes[i];
        im_vf_osd_box_t mapped;

        if (!clipped.valid) {
            continue;
        }

        im_face_display_adjust_box_above_h(&clipped, FACE_STATUS_BAR_HEIGHT);
        if (!clipped.valid) {
            continue;
        }

        memset(&mapped, 0, sizeof(mapped));
        im_face_display_map_box(&clipped, &mapped);
        if (!mapped.valid) {
            continue;
        }

        osd_boxes[valid_count].x = mapped.x;
        osd_boxes[valid_count].y = mapped.y;
        osd_boxes[valid_count].width = mapped.width;
        osd_boxes[valid_count].height = mapped.height;
        osd_boxes[valid_count].color = mapped.color;
        osd_boxes[valid_count].valid = true;
        valid_count++;
    }

    if (valid_count == 0) {
        os_mutex_lock(&g_face_display_lock);
        im_vf_display_osd_clear(FACE_VF_DISPLAY_LCD0, business);
        os_mutex_unlock(&g_face_display_lock);
        return 0;
    }

    os_mutex_lock(&g_face_display_lock);
    if (display_source != g_face_display_source) {
        im_vf_display_osd_clear(FACE_VF_DISPLAY_LCD0, business);
        os_mutex_unlock(&g_face_display_lock);
        return 0;
    }
    ret = im_vf_display_osd_update(FACE_VF_DISPLAY_LCD0, business, osd_boxes, valid_count);
    os_mutex_unlock(&g_face_display_lock);
    return ret;
}

void im_face_display_clear_boxes(int display_source)
{
    uint8_t business;

    if (display_source != IM_FACE_DISPLAY_SOURCE_RGB &&
        display_source != IM_FACE_DISPLAY_SOURCE_IR) {
        return;
    }

    business = im_face_display_to_business(display_source);
    os_mutex_lock(&g_face_display_lock);
    im_vf_display_osd_clear(FACE_VF_DISPLAY_LCD0, business);
    os_mutex_unlock(&g_face_display_lock);
}

void im_face_display_clear_all_boxes(void)
{
    os_mutex_lock(&g_face_display_lock);
    im_vf_display_osd_clear(FACE_VF_DISPLAY_LCD0, FACE_OSD_BUSINESS_RGB);
    im_vf_display_osd_clear(FACE_VF_DISPLAY_LCD0, FACE_OSD_BUSINESS_IR);
    os_mutex_unlock(&g_face_display_lock);
}

/**
 * Show or hide the face boxes on the LCD without touching detection.
 *
 * The boxes are OSD overlays drawn on the display output, so suppressing them keeps the
 * algorithm and the picture capture running; only the LCD drawing stops. Hiding clears the
 * boxes already on screen so the page that opens next does not inherit them.
 * @param visible false hides the boxes, true draws them again for the active display source.
 */
void im_face_display_set_boxes_visible(bool visible)
{
    os_mutex_lock(&g_face_display_lock);
    g_face_display_boxes_hidden = !visible;
    if (g_face_display_inited) {
        im_face_display_set_business_state(g_face_display_source);
    }
    os_mutex_unlock(&g_face_display_lock);
}

bool im_face_display_is_target_visible(int display_source,
                                       int x, int y, int w, int h)
{
    im_vf_osd_box_t box = {
        .x = x,
        .y = y,
        .width = w,
        .height = h,
        .color = IM_VF_OSD_COLOR_YELLOW,
        .valid = true,
    };
    im_vf_osd_box_t mapped;

    if (display_source != IM_FACE_DISPLAY_SOURCE_RGB &&
        display_source != IM_FACE_DISPLAY_SOURCE_IR) {
        return false;
    }

    im_face_display_adjust_box_above_h(&box, FACE_STATUS_BAR_HEIGHT);
    if (!box.valid) {
        return false;
    }

    memset(&mapped, 0, sizeof(mapped));
    im_face_display_map_box(&box, &mapped);
    return mapped.valid;
}

