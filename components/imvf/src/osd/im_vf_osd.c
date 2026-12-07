#include "im_vf_internal.h"
#include "osd/im_vf_osd_draw_box.h"

typedef struct {
    im_vf_osd_box_t *boxes;
    size_t capacity;
    size_t count;
    uint8_t line_width;
    bool registered;
    bool enabled;
} im_vf_osd_source_t;

typedef struct {
    im_vf_osd_source_t sources[IM_VF_CFG_OSD_MAX_SOURCES];
    uint16_t references;
    uint8_t max_boxes;
    size_t allocated_boxes;
} im_vf_osd_display_t;

static DEFINE_MUTEX(g_im_vf_osd_lock);
static im_vf_osd_display_t g_im_vf_osd_displays[IM_VF_CFG_MAX_DISPLAYS];

static uint8_t im_vf_osd_capacity(size_t requested)
{
    if (requested == 0U) {
        requested = 10U;
    }
    if (requested > IM_VF_CFG_OSD_MAX_UPDATE_BOXES) {
        requested = IM_VF_CFG_OSD_MAX_UPDATE_BOXES;
    }
    return (uint8_t)requested;
}

int im_vf_display_osd_init(uint8_t display_id, size_t max_boxes)
{
    im_vf_osd_display_t *display;
    uint8_t capacity;

    if (display_id >= IM_VF_CFG_MAX_DISPLAYS ||
        max_boxes > IM_VF_CFG_OSD_MAX_UPDATE_BOXES) {
        return IM_VF_ERR_INVALID_ARG;
    }
    capacity = im_vf_osd_capacity(max_boxes);

    os_mutex_lock(&g_im_vf_osd_lock);
    display = &g_im_vf_osd_displays[display_id];
    if (display->references == UINT16_MAX) {
        os_mutex_unlock(&g_im_vf_osd_lock);
        return IM_VF_ERR_BUSY;
    }
    if (display->references == 0U) {
        display->max_boxes = capacity;
    } else if (capacity > display->max_boxes) {
        display->max_boxes = capacity;
    }
    display->references++;
    os_mutex_unlock(&g_im_vf_osd_lock);
    return IM_VF_OK;
}

int im_vf_display_osd_deinit(uint8_t display_id)
{
    im_vf_osd_display_t *display;
    uint8_t i;

    if (display_id >= IM_VF_CFG_MAX_DISPLAYS) {
        return IM_VF_ERR_INVALID_ARG;
    }

    os_mutex_lock(&g_im_vf_osd_lock);
    display = &g_im_vf_osd_displays[display_id];
    if (display->references == 0U) {
        os_mutex_unlock(&g_im_vf_osd_lock);
        return IM_VF_ERR_BAD_STATE;
    }
    display->references--;
    if (display->references == 0U) {
        for (i = 0U; i < IM_VF_CFG_OSD_MAX_SOURCES; i++) {
            if (display->sources[i].boxes != NULL) {
                im_vf_free(display->sources[i].boxes);
            }
        }
        memset(display, 0, sizeof(*display));
    }
    os_mutex_unlock(&g_im_vf_osd_lock);
    return IM_VF_OK;
}

int im_vf_display_osd_register_source(uint8_t display_id,
                                     uint8_t source_id,
                                     size_t box_capacity,
                                     uint8_t line_width)
{
    im_vf_osd_display_t *display;
    im_vf_osd_source_t *source;
    im_vf_osd_box_t *boxes;
    size_t old_capacity;

    if (display_id >= IM_VF_CFG_MAX_DISPLAYS ||
        source_id >= IM_VF_CFG_OSD_MAX_SOURCES || box_capacity == 0U ||
        box_capacity > IM_VF_CFG_OSD_MAX_UPDATE_BOXES) {
        return IM_VF_ERR_INVALID_ARG;
    }

    os_mutex_lock(&g_im_vf_osd_lock);
    display = &g_im_vf_osd_displays[display_id];
    if (display->references == 0U) {
        os_mutex_unlock(&g_im_vf_osd_lock);
        return IM_VF_ERR_BAD_STATE;
    }
    if (box_capacity > display->max_boxes) {
        os_mutex_unlock(&g_im_vf_osd_lock);
        return IM_VF_ERR_INVALID_ARG;
    }
    source = &display->sources[source_id];
    old_capacity = source->capacity;
    if (box_capacity > display->max_boxes -
        (display->allocated_boxes - old_capacity)) {
        os_mutex_unlock(&g_im_vf_osd_lock);
        return IM_VF_ERR_NO_MEMORY;
    }
    boxes = (im_vf_osd_box_t *)im_vf_alloc(
        box_capacity * sizeof(*boxes));
    if (boxes == NULL) {
        os_mutex_unlock(&g_im_vf_osd_lock);
        return IM_VF_ERR_NO_MEMORY;
    }
    memset(boxes, 0, box_capacity * sizeof(*boxes));
    if (source->boxes != NULL) {
        im_vf_free(source->boxes);
    }
    source->boxes = boxes;
    source->capacity = box_capacity;
    source->count = 0U;
    source->line_width = line_width == 0U ? 1U :
        (line_width > 8U ? 8U : line_width);
    source->registered = true;
    source->enabled = true;
    display->allocated_boxes = display->allocated_boxes - old_capacity +
        box_capacity;
    os_mutex_unlock(&g_im_vf_osd_lock);
    return IM_VF_OK;
}

int im_vf_display_osd_update(uint8_t display_id,
                             uint8_t source_id,
                             const im_vf_osd_box_t *boxes,
                             size_t count)
{
    im_vf_osd_display_t *display;
    im_vf_osd_source_t *source;
    size_t i;
    size_t stored = 0U;

    if (display_id >= IM_VF_CFG_MAX_DISPLAYS ||
        source_id >= IM_VF_CFG_OSD_MAX_SOURCES ||
        (count != 0U && boxes == NULL)) {
        return IM_VF_ERR_INVALID_ARG;
    }
    os_mutex_lock(&g_im_vf_osd_lock);
    display = &g_im_vf_osd_displays[display_id];
    source = &display->sources[source_id];
    if (display->references == 0U || !source->registered) {
        os_mutex_unlock(&g_im_vf_osd_lock);
        return IM_VF_ERR_BAD_STATE;
    }
    if (count > source->capacity) {
        os_mutex_unlock(&g_im_vf_osd_lock);
        return IM_VF_ERR_INVALID_ARG;
    }
    for (i = 0U; i < count; i++) {
        if (boxes[i].valid &&
            ((unsigned int)boxes[i].color >= IM_VF_OSD_COLOR_COUNT ||
             boxes[i].width <= 0 || boxes[i].height <= 0)) {
            os_mutex_unlock(&g_im_vf_osd_lock);
            return IM_VF_ERR_INVALID_ARG;
        }
    }
    for (i = 0U; i < count; i++) {
        if (boxes[i].valid) {
            source->boxes[stored++] = boxes[i];
        }
    }
    if (stored < source->capacity) {
        memset(source->boxes + stored, 0,
               (source->capacity - stored) * sizeof(*source->boxes));
    }
    source->count = stored;
    os_mutex_unlock(&g_im_vf_osd_lock);
    return IM_VF_OK;
}

int im_vf_display_osd_set_enable(uint8_t display_id,
                                 uint8_t source_id,
                                 bool enable)
{
    im_vf_osd_display_t *display;

    if (display_id >= IM_VF_CFG_MAX_DISPLAYS ||
        source_id >= IM_VF_CFG_OSD_MAX_SOURCES) {
        return IM_VF_ERR_INVALID_ARG;
    }
    os_mutex_lock(&g_im_vf_osd_lock);
    display = &g_im_vf_osd_displays[display_id];
    if (display->references == 0U ||
        !display->sources[source_id].registered) {
        os_mutex_unlock(&g_im_vf_osd_lock);
        return IM_VF_ERR_BAD_STATE;
    }
    display->sources[source_id].enabled = enable;
    os_mutex_unlock(&g_im_vf_osd_lock);
    return IM_VF_OK;
}

int im_vf_display_osd_clear(uint8_t display_id, uint8_t source_id)
{
    return im_vf_display_osd_update(display_id, source_id, NULL, 0U);
}

bool im_vf_display_osd_has_content(uint8_t display_id)
{
    const im_vf_osd_display_t *display;
    uint8_t i;
    bool found = false;

    if (display_id >= IM_VF_CFG_MAX_DISPLAYS) {
        return false;
    }
    os_mutex_lock(&g_im_vf_osd_lock);
    display = &g_im_vf_osd_displays[display_id];
    for (i = 0U; i < IM_VF_CFG_OSD_MAX_SOURCES; i++) {
        const im_vf_osd_source_t *source = &display->sources[i];
        if (source->registered && source->enabled && source->count != 0U) {
            found = true;
            break;
        }
    }
    os_mutex_unlock(&g_im_vf_osd_lock);
    return found;
}

int im_vf_display_osd_render(uint8_t display_id,
                             im_vf_image_t *image,
                             int origin_x,
                             int origin_y)
{
    return im_vf_display_osd_render_clipped(display_id, image, origin_x, origin_y, NULL);
}

int im_vf_display_osd_render_clipped(uint8_t display_id, im_vf_image_t *image,
    int origin_x, int origin_y, const im_vf_rect_t *clip_rect)
{
    im_vf_osd_render_item_t items[IM_VF_CFG_OSD_MAX_UPDATE_BOXES];
    size_t item_count = 0U;
    uint8_t i;

    if (display_id >= IM_VF_CFG_MAX_DISPLAYS || image == NULL) {
        return IM_VF_ERR_INVALID_ARG;
    }
    os_mutex_lock(&g_im_vf_osd_lock);
    if (g_im_vf_osd_displays[display_id].references == 0U) {
        os_mutex_unlock(&g_im_vf_osd_lock);
        return IM_VF_ERR_BAD_STATE;
    }
    for (i = 0U; i < IM_VF_CFG_OSD_MAX_SOURCES; i++) {
        const im_vf_osd_source_t *source = &g_im_vf_osd_displays[display_id].sources[i];
        size_t j;

        if (!source->registered || !source->enabled || source->count == 0U) {
            continue;
        }
        for (j = 0U; j < source->count; j++) {
            if (item_count >= IM_VF_CFG_OSD_MAX_UPDATE_BOXES) {
                os_mutex_unlock(&g_im_vf_osd_lock);
                return IM_VF_ERR_BAD_STATE;
            }
            items[item_count].box = source->boxes[j];
            items[item_count].line_width = source->line_width;
            item_count++;
        }
    }
    os_mutex_unlock(&g_im_vf_osd_lock);
    return im_vf_osd_render_items_clipped(image, items, item_count,
        origin_x, origin_y, clip_rect);
}
