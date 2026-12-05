/**
 * @file board_power.c
 * @brief G32S103 smart track board soft power latch and power-switch input.
 *
 * VSYS_CTL_PB21 is muxed as a GPIO output high by board_pinmux.c, so the
 * latch is already held by the time the application runs. The switch input
 * is a plain GPIO read.
 */
#include "board_power.h"

#include "board_pins.h"

#include "im_gpio.h"
#include "im_log.h"

static const im_gpio_signal_t s_power_hold = BOARD_POWER_HOLD;
static const im_gpio_signal_t s_power_switch = BOARD_POWER_SWITCH;

error_code_t board_power_hold_enable(void)
{
    error_code_t ret = im_gpio_signal_enable(&s_power_hold);

    if (ret != IM_OK) {
        IM_LOGE("smart_track power: hold enable failed ret=%d", (int)ret);
    }
    return ret;
}

error_code_t board_power_hold_disable(void)
{
    error_code_t ret = im_gpio_signal_disable(&s_power_hold);

    if (ret != IM_OK) {
        IM_LOGE("smart_track power: hold disable failed ret=%d", (int)ret);
    }
    return ret;
}

error_code_t board_power_switch_pressed(bool *pressed_out)
{
    error_code_t ret;

    if (pressed_out == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    ret = im_gpio_signal_is_active(&s_power_switch, pressed_out);
    if (ret != IM_OK) {
        IM_LOGE("smart_track power: switch read failed ret=%d", (int)ret);
    }
    return ret;
}
