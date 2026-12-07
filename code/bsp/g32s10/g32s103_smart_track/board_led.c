/**
 * @file board_led.c
 * @brief G32S103 smart track front-panel LED setup.
 *
 * board_pinmux.c already reserves FACE_CHECK_PC00 and BAT_UV_PC01 as GPIO
 * outputs low, so this file only drives them.
 */
#include "board_led.h"

#include "board_pins.h"

#include "im_gpio.h"
#include "im_log.h"
#include "im_utils.h"

/* Indexed by board_led_t. */
static const im_gpio_signal_t s_leds[] = {
    [BOARD_LED_FACE_CHECK] = BOARD_FACE_CHECK_LED_EN,
    [BOARD_LED_BAT_UV] = BOARD_BAT_UV_LED_EN,
};

static const char *const s_led_names[] = {
    [BOARD_LED_FACE_CHECK] = "face-check",
    [BOARD_LED_BAT_UV] = "battery-uv",
};

error_code_t board_led_set(board_led_t led, bool on)
{
    error_code_t ret;

    if ((uint32_t)led >= IM_ARRAY_SIZE(s_leds)) {
        return IM_ERR_INVALID_PARAM;
    }

    ret = on ? im_gpio_signal_enable(&s_leds[led])
             : im_gpio_signal_disable(&s_leds[led]);
    if (ret != IM_OK) {
        IM_LOGE("smart_track LED: %s %s failed ret=%d", s_led_names[led],
                on ? "on" : "off", (int)ret);
        return ret;
    }

    IM_LOGD("smart_track LED: %s %s", s_led_names[led], on ? "on" : "off");
    return IM_OK;
}
