/**
 * @file board_lcd.c
 * @brief G32S107 EVB MIPI DSI panel board setup.
 *
 * PD01 resets the panel, PB06 gates the LCD_3V3 rail and PD00 enables the
 * backlight boost (U17). The panel driver owns reset and 3V3 power sequencing;
 * this file binds its pins, registers the DPU framebuffer and exposes the
 * backlight control.
 */
#include "board_lcd.h"

#include "board_pins.h"

#include "fb_dpu.h"
#include "im_config.h"
#include "im_gpio.h"
#include "im_log.h"
#include "im_time.h"

#if defined(CONFIG_DEVICE_LCD_FL7707N)
#include "lcd_fl7707n.h"
#elif defined(CONFIG_DEVICE_LCD_ST7102)
#include "lcd_st7102.h"
#elif defined(CONFIG_DEVICE_LCD_FW070TFT_V40M12)
#include "lcd_fw070tft_v40m12.h"
#else
#include "lcd_tft050_v30a05t.h"
#endif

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

    /* PB06 is also BOOT_SEL0: the boot ROM has already sampled it by the time
     * the application runs, so the panel driver may drive it as LCD_3V3. */
#if defined(CONFIG_DEVICE_LCD_FL7707N)
    ret = lcd_fl7707n_set_pins(&(lcd_fl7707n_pin_config_t){
        .rst = BOARD_LCD_RST, .pwr = BOARD_LCD_PWREN,
    });
    if ((ret != IM_OK) && (ret != IM_ERR_ALREADY_EXISTS)) {
        IM_LOGE("EVB LCD: lcd_fl7707n_set_pins failed ret=%d", (int)ret);
        return ret;
    }
    panel = lcd_fl7707n_get_panel();
#elif defined(CONFIG_DEVICE_LCD_ST7102)
    ret = lcd_st7102_set_pins(&(lcd_st7102_pin_config_t){
        .rst = BOARD_LCD_RST,
        .pwr = BOARD_LCD_PWREN,
    });
    if ((ret != IM_OK) && (ret != IM_ERR_ALREADY_EXISTS)) {
        IM_LOGE("EVB LCD: lcd_st7102_set_pins failed ret=%d", (int)ret);
        return ret;
    }
    panel = lcd_st7102_get_panel();
#elif defined(CONFIG_DEVICE_LCD_FW070TFT_V40M12)
    ret = lcd_fw070tft_v40m12_set_pins(&(lcd_fw070tft_v40m12_pin_config_t){
        .rst = BOARD_LCD_RST,
        .pwr = BOARD_LCD_PWREN,
    });
    if ((ret != IM_OK) && (ret != IM_ERR_ALREADY_EXISTS)) {
        IM_LOGE("EVB LCD: lcd_fw070tft_v40m12_set_pins failed ret=%d", (int)ret);
        return ret;
    }
    panel = lcd_fw070tft_v40m12_get_panel();
#else
    ret = lcd_tft050_v30a05t_set_pins(&(lcd_tft050_v30a05t_pin_config_t){
        .rst = BOARD_LCD_RST,
        .pwr = BOARD_LCD_PWREN,
    });
    if ((ret != IM_OK) && (ret != IM_ERR_ALREADY_EXISTS)) {
        IM_LOGE("EVB LCD: lcd_tft050_v30a05t_set_pins failed ret=%d", (int)ret);
        return ret;
    }
    panel = lcd_tft050_v30a05t_get_panel();
#endif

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
