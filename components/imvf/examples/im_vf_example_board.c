#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <im_config.h>
#include <im_camera_vic.h>
#include <sensor_gc0308.h>
#include <board_camera.h>

#include "im_log.h"
#include "im_vf_example_board.h"

#if defined(CONFIG_DEVICE_LCD_TFT050_V30A05T) && defined(CONFIG_IMVF_ENABLE_DISPLAY)
#include "board_lcd.h"
#include "fb_dpu.h"
#include "lcd_tft050_v30a05t.h"
#endif

void im_vf_example_prepare_sensor(void)
{
#if defined(CONFIG_IMVF_EXAMPLE_CAM_MULTI_STREAM) || \
    defined(CONFIG_IMVF_EXAMPLE_CAM_DUAL_RAW_UVC)
    (void)im_vf_example_camera_register(0U);
#endif
    (void)im_vf_example_camera_register(1U);
}

static error_code_t im_vf_example_prepare_display(void)
{
#if defined(CONFIG_DEVICE_LCD_TFT050_V30A05T) && defined(CONFIG_IMVF_ENABLE_DISPLAY)
    return im_vf_example_lcd_power_on(NULL);
#endif
    return IM_OK;
}

error_code_t im_vf_example_prepare_camera_display(uint32_t camera_id)
{
    error_code_t ret;

    ret = im_vf_example_camera_register(camera_id);
    if (ret != IM_OK) {
        return ret;
    }

    return im_vf_example_prepare_display();
}

int im_vf_example_lcd_power_on(const char *name)
{
    (void)name;
#if defined(CONFIG_DEVICE_LCD_TFT050_V30A05T) && defined(CONFIG_IMVF_ENABLE_DISPLAY)
    static lcd_panel_t panel;
    error_code_t ret;

    /* Select NV12 FB storage; retain the driver's timing and DSI output. */
    panel = *lcd_tft050_v30a05t_get_panel();
    //panel.default_fb_format = FB_PIXEL_FORMAT_NV12;
    ret = fb_dpu_register(&panel);
    if (ret != IM_OK && ret != IM_ERR_ALREADY_REGISTERED) {
        return ret;
    }
    ret = board_lcd_init();
    if (ret != IM_OK) {
        return ret;
    }
    /* PD00 supplies the shared backlight/MIPI boost before DSI starts. */
    return board_lcd_backlight_set(true);
#else
    return 0;
#endif
}

void im_vf_example_lcd_power_off(const char *name)
{
    (void)name;
#if defined(CONFIG_DEVICE_LCD_TFT050_V30A05T) && defined(CONFIG_IMVF_ENABLE_DISPLAY)
    (void)board_lcd_backlight_set(false);
#endif
}

error_code_t im_vf_example_camera_register(uint32_t camera_id)
{
    camera_sensor_ops_t sensor_ops;
    camera_sensor_port_config_t port_config;
    error_code_t ret;

    if (camera_detect(camera_id) != NULL) {
        return IM_OK;
    }
    ret = gc0308_dvp_get_sensor_ops(camera_id, &sensor_ops);
    if (ret != IM_OK) {
        IM_LOGE("imvf example: sensor ops failed camera=%lu ret=%d",
                (unsigned long)camera_id, (int)ret);
        return ret;
    }
    ret = board_camera_gc0308_configure(camera_id, &port_config);
    if (ret != IM_OK) {
        IM_LOGE("imvf example: board camera configure failed ret=%d",
                (int)ret);
        return ret;
    }

    ret = camera_register_device(camera_id, &sensor_ops, &port_config);
    if (ret != IM_OK && ret != IM_ERR_ALREADY_REGISTERED) {
        IM_LOGE("imvf example: camera register failed ret=%d", (int)ret);
        return ret;
    }

    return IM_OK;
}
