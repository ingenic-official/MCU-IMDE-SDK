/**
 * @file main.c
 * @brief fb 中间件点屏示例：点亮 KWH035 屏并循环刷四色。
 */

#include <stdint.h>

#include "board_pins.h"
#include "fb.h"
#include "fb_dpu.h"
#include "im_error.h"
#include "im_gpio.h"
#include "im_log.h"
#include "im_time.h"
#include "lcd_kwh035.h"

#define FB_EXAMPLE_WIDTH   320U
#define FB_EXAMPLE_HEIGHT  480U

/* 颜色切换间隔：1 秒。 */
#define FB_EXAMPLE_SCENE_INTERVAL_MS   (1U * 1000U)

/* 参与循环的颜色数量（白/蓝）。 */
#define FB_EXAMPLE_COLOR_COUNT         2U

/* 外部分层显存：ARGB8888，共 width*height 个像素，由本示例自己提供。 */
static uint32_t s_layer_buffer[FB_EXAMPLE_WIDTH * FB_EXAMPLE_HEIGHT];

/* 白蓝刷新。 */
static uint32_t fb_example_scene_color(uint32_t scene_index)
{
    switch (scene_index) {
    case 0U:
        return 0xFFFFFFFFU;
    case 1U:
        return 0xFF0000FFU;
    default:
        return 0xFFFFFFFFU;
    }
}

static void fb_example_fill(uint32_t color)
{
    uint32_t i;
    const uint32_t pixel_count = FB_EXAMPLE_WIDTH * FB_EXAMPLE_HEIGHT;

    for (i = 0U; i < pixel_count; i++) {
        s_layer_buffer[i] = color;
    }
}

int main(void)
{
    const lcd_kwh035_pin_config_t kwh035_pins = {
        .cs  = BOARD_LCD_CS,
        .rst = BOARD_LCD_RST,
        .pwr = BOARD_LCD_PWREN,
    };
    fb_handle_t *fb_handle = NULL;
    fb_layer_config_t layer;
    error_code_t ret;
    uint32_t scene_index = 0U;
    uint32_t last_scene_ms;

    ret = lcd_kwh035_set_pins(&kwh035_pins);
    if (ret != IM_OK) {
        IM_LOGE("fb example: lcd_kwh035_set_pins failed ret=%d", (int)ret);
        return (int)ret;
    }

    ret = fb_dpu_register(lcd_kwh035_get_panel());
    if (ret != IM_OK) {
        IM_LOGE("fb example: fb_dpu_register failed ret=%d", (int)ret);
        return (int)ret;
    }

    ret = fb_open("fb0", &fb_handle);
    if (ret != IM_OK) {
        IM_LOGE("fb example: fb_open failed ret=%d", (int)ret);
        return (int)ret;
    }

    layer.source           = FB_LAYER_SOURCE_MEMORY;
    layer.format           = FB_PIXEL_FORMAT_ARGB8888;
    layer.width            = FB_EXAMPLE_WIDTH;
    layer.height           = FB_EXAMPLE_HEIGHT;
    layer.xpos             = 0U;
    layer.ypos             = 0U;
    layer.rgb.addr         = s_layer_buffer;
    layer.rgb.stride_bytes = FB_EXAMPLE_WIDTH * 4U;
    layer.y.addr           = NULL;
    layer.y.stride_bytes   = 0U;
    layer.uv.addr          = NULL;
    layer.uv.stride_bytes  = 0U;

    ret = fb_set_config(fb_handle, &layer);
    if (ret != IM_OK) {
        IM_LOGE("fb example: fb_set_config failed ret=%d", (int)ret);
        return (int)ret;
    }

    ret = fb_enable_config(fb_handle);
    if (ret != IM_OK) {
        IM_LOGE("fb example: fb_enable_config failed ret=%d", (int)ret);
        return (int)ret;
    }

    ret = fb_enable(fb_handle);
    if (ret != IM_OK) {
        IM_LOGE("fb example: fb_enable failed ret=%d", (int)ret);
        return (int)ret;
    }

    ret = im_gpio_signal_enable(&(im_gpio_signal_t)BOARD_LCD_BL);
    if (ret != IM_OK) {
        IM_LOGE("fb example: enable BOARD_LCD_BL failed ret=%d", (int)ret);
        return (int)ret;
    }

    IM_LOGI("fb example: 点屏成功，开始循环刷色");

    last_scene_ms = sys_time_get_ms();
    for (;;) {
        uint32_t elapsed_ms = sys_time_get_ms() - last_scene_ms;

        if (elapsed_ms >= FB_EXAMPLE_SCENE_INTERVAL_MS) {
            scene_index = (scene_index + 1U) % FB_EXAMPLE_COLOR_COUNT;
            last_scene_ms = sys_time_get_ms();
            IM_LOGI("fb example: scene=%u", (unsigned int)scene_index);
        }

        fb_example_fill(fb_example_scene_color(scene_index));

        /* 提交显示：frame_index 传 0 表示使用外部分层。 */
        ret = fb_pan_display(fb_handle, 0U);
        if (ret != IM_OK) {
            IM_LOGE("fb example: fb_pan_display failed ret=%d", (int)ret);
            break;
        }
    }

    IM_LOGE("fb example: 异常退出 ret=%d", (int)ret);
    return (int)ret;
}
