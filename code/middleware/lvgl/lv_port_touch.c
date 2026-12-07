/**
 * @file lv_port_touch.c
 * @brief LVGL touch bring-up shared by the 8.x and 9.x ports.
 */
#include "lv_port_touch.h"

#include "im_log.h"

im_input_handle_t *lv_port_touch_init(const touch_panel_t *panel,
                                      const touch_panel_config_t *config)
{
    im_input_handle_t *handle;

    if ((panel == NULL) || (panel->ops == NULL) ||
        (panel->ops->init == NULL) || (config == NULL)) {
        IM_LOGE("LVGL touch: invalid panel or config");
        return NULL;
    }

    if (panel->ops->init(panel, config) != IM_OK) {
        IM_LOGE("LVGL touch: panel init failed");
        return NULL;
    }

    handle = im_input_open(config->input_name);
    if (handle == NULL) {
        IM_LOGE("LVGL touch: input open failed");
        return NULL;
    }

    return handle;
}
