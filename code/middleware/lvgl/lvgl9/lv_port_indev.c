/**
 * @file lv_port_indev.c
 * @brief LVGL 9.x touch input port: turns input events into LVGL coordinates.
 */
#include "lv_port_indev.h"

#include "im_log.h"
#include "im_touch.h"
#include "lv_port_touch.h"

#include "lvgl.h"

static im_input_handle_t *s_input_handle;

static void lv_port_touch_read(lv_indev_t *indev, lv_indev_data_t *data)
{
    im_input_event_t event;

    (void)indev;

    if (im_input_read(s_input_handle, &event, 0U) != IM_OK) {
        return;
    }

    if (im_touch_event_is_release(&event)) {
        data->state = LV_INDEV_STATE_RELEASED;
    } else {
        data->state = LV_INDEV_STATE_PRESSED;
        data->point.x = event.pos.x;
        data->point.y = event.pos.y;
    }
}

error_code_t lv_port_indev_init(const touch_panel_t *panel,
                                const touch_panel_config_t *config)
{
    lv_indev_t *indev;

    s_input_handle = lv_port_touch_init(panel, config);
    if (s_input_handle == NULL) {
        IM_LOGE("LVGL 9 indev: touch init failed");
        return IM_ERR_NOT_FOUND;
    }

    indev = lv_indev_create();
    if (indev == NULL) {
        IM_LOGE("LVGL 9 indev: create failed");
        return IM_ERR_NO_MEMORY;
    }

    lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(indev, lv_port_touch_read);
    lv_indev_set_display(indev, lv_display_get_default());

    return IM_OK;
}
