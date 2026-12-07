/**
 * @file board_led.c
 * @brief G32S107 EVB fill light board setup.
 *
 * The IR and white LED strings on CON4 are switched by IRLED_EN (PB14) and
 * WLED_EN (PB15), both active high. board_pinmux.c already reserves the pads
 * and configures them as GPIO outputs low, so this file only drives them.
 */
#include "board_led.h"

#include "board_pins.h"

#include "im_gpio.h"
#include "im_log.h"
#include "im_utils.h"

/* Indexed by board_led_t. */
static const im_gpio_signal_t s_leds[] = {
    [BOARD_LED_IR] = BOARD_IR_LED_EN,
    [BOARD_LED_WHITE] = BOARD_WHITE_LED_EN,
};

static const char *const s_led_names[] = {
    [BOARD_LED_IR] = "IR",
    [BOARD_LED_WHITE] = "white",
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
        IM_LOGE("EVB LED: %s %s failed ret=%d", s_led_names[led], on ? "on" : "off", (int)ret);
        return ret;
    }

    IM_LOGI("EVB LED: %s %s", s_led_names[led], on ? "on" : "off");
    return IM_OK;
}
