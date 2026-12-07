/**
 * @file board_display.c
 * @brief TFT050 board resources owned by the framebuffer application.
 */
#include "board_display.h"

#include "im_gpio.h"
#include "im_utils.h"
#include "lcd_fw050tft_v30a21c.h"

static const im_gpio_signal_t s_backlight =
    IM_GPIO_SIGNAL(IM_GPIO_PORT_D, 0U, true);

static const im_gpio_pinmux_config_t s_pinmux[] = {
    IM_GPIO_PINMUX_CONFIG("UART0_RXD", IM_GPIO_PORT_D, 8U,
                          IM_GPIO_FUNCTION_0, IM_GPIO_PULL_NONE,
                          IM_GPIO_SLEW_LOW, IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("UART0_TXD", IM_GPIO_PORT_D, 9U,
                          IM_GPIO_FUNCTION_0, IM_GPIO_PULL_NONE,
                          IM_GPIO_SLEW_LOW, IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("VCC5V_PWR", IM_GPIO_PORT_D, 4U,
                          IM_GPIO_FUNCTION_OUTPUT_HIGH, IM_GPIO_PULL_NONE,
                          IM_GPIO_SLEW_LOW, IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("LCD_3V3", IM_GPIO_PORT_B, 6U,
                          IM_GPIO_FUNCTION_OUTPUT_HIGH, IM_GPIO_PULL_NONE,
                          IM_GPIO_SLEW_LOW, IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("LCD_RST", IM_GPIO_PORT_D, 1U,
                          IM_GPIO_FUNCTION_OUTPUT_LOW, IM_GPIO_PULL_NONE,
                          IM_GPIO_SLEW_LOW, IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("LCD_BL", IM_GPIO_PORT_D, 0U,
                          IM_GPIO_FUNCTION_OUTPUT_LOW, IM_GPIO_PULL_NONE,
                          IM_GPIO_SLEW_LOW, IM_GPIO_DRIVE_STRENGTH_10MA, false),
};
static error_code_t board_display_init(void)
{
    static bool initialized;
    error_code_t ret;

    if (initialized) {
        return IM_OK;
    }

    ret = im_gpio_apply_pinmux(s_pinmux, IM_ARRAY_SIZE(s_pinmux));
    if (ret != IM_OK) {
        return ret;
    }

    ret = lcd_fw050tft_v30a21c_set_pins(&(lcd_fw050tft_v30a21c_pin_config_t){
        .rst = IM_GPIO_SIGNAL(IM_GPIO_PORT_D, 1U, false),
        .pwr = IM_GPIO_SIGNAL(IM_GPIO_PORT_B, 6U, false),
    });
    if (ret != IM_OK) {
        return ret;
    }

    initialized = true;
    return IM_OK;
}

static error_code_t board_display_backlight_set(bool enabled)
{
    return enabled ? im_gpio_signal_enable(&s_backlight)
                   : im_gpio_signal_disable(&s_backlight);
}

const board_display_config_t board_display_config = {
    .init = board_display_init,
    .panel_get = lcd_fw050tft_v30a21c_get_panel,
    .backlight_set = board_display_backlight_set,
};
