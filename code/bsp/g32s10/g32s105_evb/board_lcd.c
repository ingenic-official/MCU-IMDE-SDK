/**
 * @file board_lcd.c
 * @brief G32S105 EVB MIPI DSI panel board setup.
 *
 * PA02 resets the panel, PA03 gates the LCD_3V3 rail and PA04 enables the
 * backlight boost. The panel driver owns reset and 3V3 power sequencing;
 * this file binds its pins, registers the DPU framebuffer and exposes the
 * backlight control.
 */
#include "board_lcd.h"

#include "board_pins.h"

#include "fb_dpu.h"
#include "im_gpio.h"
#include "im_log.h"
#include "im_time.h"

#include "lcd_fw070tft_v40m12.h"

#define BOARD_LCD_BACKLIGHT_SETTLE_MS 5U

static const im_gpio_signal_t s_lcd_backlight = BOARD_LCD_BL;
static bool s_lcd_initialized;

error_code_t board_lcd_init(void)
{
    const lcd_panel_t *panel;
    error_code_t ret;

    if (s_lcd_initialized) {
        return IM_OK;
    }

    /* The panel driver owns PA03 power and PA02 reset sequencing. */
    ret = lcd_fw070tft_v40m12_set_pins(&(lcd_fw070tft_v40m12_pin_config_t){
        .rst = BOARD_LCD_RST,
        .pwr = BOARD_LCD_PWREN,
    });
    if ((ret != IM_OK) && (ret != IM_ERR_ALREADY_EXISTS)) {
        IM_LOGE("EVB LCD: lcd_fw070tft_v40m12_set_pins failed ret=%d", (int)ret);
        return ret;
    }
    panel = lcd_fw070tft_v40m12_get_panel();

    IM_LOGI("EVB LCD: panel %s", panel->name);

    ret = fb_dpu_register(panel);
    if ((ret != IM_OK) && (ret != IM_ERR_ALREADY_REGISTERED)) {
        IM_LOGE("EVB LCD: fb_dpu_register failed ret=%d", (int)ret);
        return ret;
    }

    s_lcd_initialized = true;
    return IM_OK;
}

error_code_t board_lcd_backlight_set(bool on)
{
    error_code_t ret;

    ret = on ? im_gpio_signal_enable(&s_lcd_backlight)
             : im_gpio_signal_disable(&s_lcd_backlight);
    if (ret != IM_OK) {
        IM_LOGE("EVB LCD: backlight %s failed ret=%d", on ? "on" : "off", (int)ret);
        return ret;
    }

    sys_time_delay_ms(BOARD_LCD_BACKLIGHT_SETTLE_MS);
    return IM_OK;
}
