/**
 * @file lv_port_indev.c
 * @brief LVGL 8.x touch input port: turns input events into LVGL coordinates.
 */
#include <stdbool.h>

#include "lv_port_indev.h"

#include "im_log.h"
#include "im_touch.h"
#include "lv_port_touch.h"

#include "lvgl.h"

static im_input_handle_t *s_input_handle;
static bool s_last_pressed;
static lv_point_t s_last_point;

static void lv_port_touch_read(lv_indev_drv_t *drv, lv_indev_data_t *data)
{
    im_input_event_t event;

    (void)drv;

    /*
     * The touch driver samples much faster than LVGL reads (GT9xx reports
     * every 10 ms, the indev read timer runs every 30 ms). Consume the whole
     * FIFO and keep only the newest position; reading one event per call lets
     * the read cursor fall behind the finger by the FIFO depth, which makes a
     * drag lag by hundreds of milliseconds and keep moving after release.
     */
    while (im_input_read(s_input_handle, &event, 0U) == IM_OK) {
        if (im_touch_event_is_release(&event)) {
            s_last_pressed = false;
        } else {
            s_last_pressed = true;
            s_last_point.x = (lv_coord_t)event.pos.x;
            s_last_point.y = (lv_coord_t)event.pos.y;
        }
    }

    if (s_last_pressed) {
        data->state = LV_INDEV_STATE_PRESSED;
        data->point = s_last_point;
    } else {
        data->state = LV_INDEV_STATE_RELEASED;
    }
}

error_code_t lv_port_indev_init(const touch_panel_t *panel,
                                const touch_panel_config_t *config)
{
    static lv_indev_drv_t indev_drv;

    s_last_pressed = false;
    s_last_point.x = 0;
    s_last_point.y = 0;

    s_input_handle = lv_port_touch_init(panel, config);
    if (s_input_handle == NULL) {
        IM_LOGE("LVGL 8 indev: touch init failed");
        return IM_ERR_NOT_FOUND;
    }

    lv_indev_drv_init(&indev_drv);
    indev_drv.type = LV_INDEV_TYPE_POINTER;
    indev_drv.read_cb = lv_port_touch_read;

    lv_indev_drv_register(&indev_drv);

    return IM_OK;
}
