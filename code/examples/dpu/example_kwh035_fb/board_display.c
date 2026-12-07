/**
 * @file board_display.c
 * @brief KWH035 board resources owned by the framebuffer application.
 */
#include <stdbool.h>

#include "board_display.h"
#include "im_gpio.h"
#include "im_utils.h"
#include "lcd_kwh035.h"

static const im_gpio_signal_t s_backlight =
    IM_GPIO_SIGNAL(IM_GPIO_PORT_B, 15U, true);
static bool s_initialized;

static const im_gpio_pinmux_config_t s_pinmux[] = {
    IM_GPIO_PINMUX_CONFIG("UART0_RXD", IM_GPIO_PORT_D, 8U,
                          IM_GPIO_FUNCTION_0, IM_GPIO_PULL_NONE,
                          IM_GPIO_SLEW_LOW, IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("UART0_TXD", IM_GPIO_PORT_D, 9U,
                          IM_GPIO_FUNCTION_0, IM_GPIO_PULL_NONE,
                          IM_GPIO_SLEW_LOW, IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("LCD_PWR", IM_GPIO_PORT_C, 2U,
                          IM_GPIO_FUNCTION_OUTPUT_LOW, IM_GPIO_PULL_NONE,
                          IM_GPIO_SLEW_LOW, IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("LCD_RST", IM_GPIO_PORT_B, 14U,
                          IM_GPIO_FUNCTION_OUTPUT_LOW, IM_GPIO_PULL_NONE,
                          IM_GPIO_SLEW_LOW, IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("LCD_BL", IM_GPIO_PORT_B, 15U,
                          IM_GPIO_FUNCTION_OUTPUT_LOW, IM_GPIO_PULL_NONE,
                          IM_GPIO_SLEW_LOW, IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("LCD_CS", IM_GPIO_PORT_A, 18U,
                          IM_GPIO_FUNCTION_OUTPUT_HIGH, IM_GPIO_PULL_NONE,
                          IM_GPIO_SLEW_LOW, IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("LCD_D6", IM_GPIO_PORT_A, 0U,
                          IM_GPIO_FUNCTION_0, IM_GPIO_PULL_NONE,
                          IM_GPIO_SLEW_HIGH, IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("LCD_D7", IM_GPIO_PORT_A, 1U,
                          IM_GPIO_FUNCTION_0, IM_GPIO_PULL_NONE,
                          IM_GPIO_SLEW_HIGH, IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("LCD_DC", IM_GPIO_PORT_A, 19U,
                          IM_GPIO_FUNCTION_0, IM_GPIO_PULL_NONE,
                          IM_GPIO_SLEW_HIGH, IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("LCD_WR", IM_GPIO_PORT_A, 20U,
                          IM_GPIO_FUNCTION_0, IM_GPIO_PULL_NONE,
                          IM_GPIO_SLEW_HIGH, IM_GPIO_DRIVE_STRENGTH_10MA, false),
#ifdef CONFIG_DEVICE_LCD_KWH035_USE_TE
    IM_GPIO_PINMUX_CONFIG("LCD_TE", IM_GPIO_PORT_A, 21U,
                          IM_GPIO_FUNCTION_2, IM_GPIO_PULL_NONE,
                          IM_GPIO_SLEW_HIGH, IM_GPIO_DRIVE_STRENGTH_10MA, false),
#endif
};

static error_code_t board_display_init(void)
{
    error_code_t ret;

    if (s_initialized) {
        return IM_OK;
    }
    ret = im_gpio_apply_pinmux(s_pinmux, IM_ARRAY_SIZE(s_pinmux));
    if (ret != IM_OK) {
        return ret;
    }
    ret = lcd_kwh035_set_pins(&(lcd_kwh035_pin_config_t){
        .cs = IM_GPIO_SIGNAL(IM_GPIO_PORT_A, 18U, false),
        .rst = IM_GPIO_SIGNAL(IM_GPIO_PORT_B, 14U, false),
        .pwr = IM_GPIO_SIGNAL(IM_GPIO_PORT_C, 2U, false),
    });
    if (ret != IM_OK) {
        return ret;
    }

    s_initialized = true;
    return IM_OK;
}

static error_code_t board_display_backlight_set(bool enabled)
{
    return enabled ? im_gpio_signal_enable(&s_backlight)
                   : im_gpio_signal_disable(&s_backlight);
}

const board_display_config_t board_display_config = {
    .init = board_display_init,
    .panel_get = lcd_kwh035_get_panel,
    .backlight_set = board_display_backlight_set,
};
