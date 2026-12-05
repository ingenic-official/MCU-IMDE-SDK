/**
 * @file board_display.c
 * @brief TFT070 board resources owned by the framebuffer application.
 */
#include "board_display.h"

#include "im_gpio.h"
#include "im_utils.h"
#include "lcd_tft070_v50a03t.h"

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
    IM_GPIO_PINMUX_CONFIG("LCD_D6", IM_GPIO_PORT_A, 0U,
                          IM_GPIO_FUNCTION_0, IM_GPIO_PULL_NONE,
                          IM_GPIO_SLEW_HIGH, IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("LCD_D7", IM_GPIO_PORT_A, 1U,
                          IM_GPIO_FUNCTION_0, IM_GPIO_PULL_NONE,
                          IM_GPIO_SLEW_HIGH, IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("LCD_D8", IM_GPIO_PORT_A, 2U,
                          IM_GPIO_FUNCTION_0, IM_GPIO_PULL_NONE,
                          IM_GPIO_SLEW_HIGH, IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("LCD_D9", IM_GPIO_PORT_A, 3U,
                          IM_GPIO_FUNCTION_0, IM_GPIO_PULL_NONE,
                          IM_GPIO_SLEW_HIGH, IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("LCD_D10", IM_GPIO_PORT_A, 4U,
                          IM_GPIO_FUNCTION_0, IM_GPIO_PULL_NONE,
                          IM_GPIO_SLEW_HIGH, IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("LCD_D11", IM_GPIO_PORT_A, 5U,
                          IM_GPIO_FUNCTION_0, IM_GPIO_PULL_NONE,
                          IM_GPIO_SLEW_HIGH, IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("LCD_D12", IM_GPIO_PORT_A, 6U,
                          IM_GPIO_FUNCTION_0, IM_GPIO_PULL_NONE,
                          IM_GPIO_SLEW_HIGH, IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("LCD_D13", IM_GPIO_PORT_A, 7U,
                          IM_GPIO_FUNCTION_0, IM_GPIO_PULL_NONE,
                          IM_GPIO_SLEW_HIGH, IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("LCD_D14", IM_GPIO_PORT_A, 8U,
                          IM_GPIO_FUNCTION_0, IM_GPIO_PULL_NONE,
                          IM_GPIO_SLEW_HIGH, IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("LCD_D15", IM_GPIO_PORT_A, 9U,
                          IM_GPIO_FUNCTION_0, IM_GPIO_PULL_NONE,
                          IM_GPIO_SLEW_HIGH, IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("LCD_D16", IM_GPIO_PORT_A, 10U,
                          IM_GPIO_FUNCTION_0, IM_GPIO_PULL_NONE,
                          IM_GPIO_SLEW_HIGH, IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("LCD_D17", IM_GPIO_PORT_A, 11U,
                          IM_GPIO_FUNCTION_0, IM_GPIO_PULL_NONE,
                          IM_GPIO_SLEW_HIGH, IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("LCD_D18", IM_GPIO_PORT_A, 12U,
                          IM_GPIO_FUNCTION_0, IM_GPIO_PULL_NONE,
                          IM_GPIO_SLEW_HIGH, IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("LCD_D19", IM_GPIO_PORT_A, 13U,
                          IM_GPIO_FUNCTION_0, IM_GPIO_PULL_NONE,
                          IM_GPIO_SLEW_HIGH, IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("LCD_D20", IM_GPIO_PORT_A, 14U,
                          IM_GPIO_FUNCTION_0, IM_GPIO_PULL_NONE,
                          IM_GPIO_SLEW_HIGH, IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("LCD_D21", IM_GPIO_PORT_A, 15U,
                          IM_GPIO_FUNCTION_0, IM_GPIO_PULL_NONE,
                          IM_GPIO_SLEW_HIGH, IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("LCD_D22", IM_GPIO_PORT_A, 16U,
                          IM_GPIO_FUNCTION_0, IM_GPIO_PULL_NONE,
                          IM_GPIO_SLEW_HIGH, IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("LCD_D23", IM_GPIO_PORT_A, 17U,
                          IM_GPIO_FUNCTION_0, IM_GPIO_PULL_NONE,
                          IM_GPIO_SLEW_HIGH, IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("LCD_PCLK", IM_GPIO_PORT_A, 18U,
                          IM_GPIO_FUNCTION_0, IM_GPIO_PULL_NONE,
                          IM_GPIO_SLEW_HIGH, IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("LCD_VSYNC", IM_GPIO_PORT_A, 19U,
                          IM_GPIO_FUNCTION_0, IM_GPIO_PULL_NONE,
                          IM_GPIO_SLEW_HIGH, IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("LCD_HSYNC", IM_GPIO_PORT_A, 20U,
                          IM_GPIO_FUNCTION_0, IM_GPIO_PULL_NONE,
                          IM_GPIO_SLEW_HIGH, IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("LCD_DE", IM_GPIO_PORT_A, 21U,
                          IM_GPIO_FUNCTION_0, IM_GPIO_PULL_NONE,
                          IM_GPIO_SLEW_HIGH, IM_GPIO_DRIVE_STRENGTH_10MA, false),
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
    ret = lcd_tft070_v50a03t_set_pins(&(lcd_tft070_v50a03t_pin_config_t){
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
    .panel_get = lcd_tft070_v50a03t_get_panel,
    .backlight_set = board_display_backlight_set,
};
