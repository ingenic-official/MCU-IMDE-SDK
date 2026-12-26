/**
 * @file board_pinmux.c
 * @brief Pin mux for the G32S105 EVB.
 */
#include "bsp_pinmux.h"

#include "im_gpio.h"
#include "im_utils.h"

static const im_gpio_pinmux_config_t s_board_pinmux[] = {
    /* Hold the panel and touch in reset; leave LCD_3V3 and the backlight off. */
    IM_GPIO_PINMUX_CONFIG("LCD_RST",
                           IM_GPIO_PORT_A, 2U, IM_GPIO_FUNCTION_OUTPUT_LOW,
                           IM_GPIO_PULL_NONE, IM_GPIO_SLEW_LOW,
                           IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("LCD_PWR",
                           IM_GPIO_PORT_A, 3U, IM_GPIO_FUNCTION_OUTPUT_HIGH,
                           IM_GPIO_PULL_NONE, IM_GPIO_SLEW_LOW,
                           IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("BL_MIPI",
                           IM_GPIO_PORT_A, 4U, IM_GPIO_FUNCTION_OUTPUT_LOW,
                           IM_GPIO_PULL_NONE, IM_GPIO_SLEW_LOW,
                           IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("LCD_TE",
                           IM_GPIO_PORT_A, 11U, IM_GPIO_FUNCTION_INPUT,
                           IM_GPIO_PULL_NONE, IM_GPIO_SLEW_LOW,
                           IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("TP_INT",
                           IM_GPIO_PORT_A, 12U, IM_GPIO_FUNCTION_INPUT,
                           IM_GPIO_PULL_UP, IM_GPIO_SLEW_LOW,
                           IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("TP_RST",
                           IM_GPIO_PORT_A, 13U, IM_GPIO_FUNCTION_OUTPUT_LOW,
                           IM_GPIO_PULL_NONE, IM_GPIO_SLEW_LOW,
                           IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("TP_SDA",
                           IM_GPIO_PORT_A, 14U, IM_GPIO_FUNCTION_3,
                           IM_GPIO_PULL_NONE, IM_GPIO_SLEW_LOW,
                           IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("TP_SCK",
                           IM_GPIO_PORT_A, 15U, IM_GPIO_FUNCTION_3,
                           IM_GPIO_PULL_NONE, IM_GPIO_SLEW_LOW,
                           IM_GPIO_DRIVE_STRENGTH_10MA, false),

    /* PA18 powers the single camera; leave the amplifier and eFuse supply off. */
    IM_GPIO_PINMUX_CONFIG("CAM_PWR",
                           IM_GPIO_PORT_A, 18U, IM_GPIO_FUNCTION_OUTPUT_LOW,
                           IM_GPIO_PULL_NONE, IM_GPIO_SLEW_LOW,
                           IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("SPK_EN",
                           IM_GPIO_PORT_A, 19U, IM_GPIO_FUNCTION_OUTPUT_LOW,
                           IM_GPIO_PULL_NONE, IM_GPIO_SLEW_LOW,
                           IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("EFUSE_EN",
                           IM_GPIO_PORT_A, 21U, IM_GPIO_FUNCTION_OUTPUT_LOW,
                           IM_GPIO_PULL_NONE, IM_GPIO_SLEW_LOW,
                           IM_GPIO_DRIVE_STRENGTH_10MA, false),

    /* SFC NAND uses PB00-PB05. */
    IM_GPIO_PINMUX_CONFIG("SFC_CLK",
                           IM_GPIO_PORT_B, 0U, IM_GPIO_FUNCTION_0,
                           IM_GPIO_PULL_NONE, IM_GPIO_SLEW_LOW,
                           IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("SFC_CE",
                           IM_GPIO_PORT_B, 1U, IM_GPIO_FUNCTION_0,
                           IM_GPIO_PULL_NONE, IM_GPIO_SLEW_LOW,
                           IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("SFC_D0_DT",
                           IM_GPIO_PORT_B, 2U, IM_GPIO_FUNCTION_0,
                           IM_GPIO_PULL_NONE, IM_GPIO_SLEW_LOW,
                           IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("SFC_D1_DR",
                           IM_GPIO_PORT_B, 3U, IM_GPIO_FUNCTION_0,
                           IM_GPIO_PULL_NONE, IM_GPIO_SLEW_LOW,
                           IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("SFC_D2_WP",
                           IM_GPIO_PORT_B, 4U, IM_GPIO_FUNCTION_0,
                           IM_GPIO_PULL_NONE, IM_GPIO_SLEW_LOW,
                           IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("SFC_D3_HOLD",
                           IM_GPIO_PORT_B, 5U, IM_GPIO_FUNCTION_0,
                           IM_GPIO_PULL_NONE, IM_GPIO_SLEW_LOW,
                           IM_GPIO_DRIVE_STRENGTH_10MA, false),

    /* The single MIPI camera uses I2C1; leave its differential RX pads in MIPI mode. */
    IM_GPIO_PINMUX_CONFIG("CIM0_MCLK",
                           IM_GPIO_PORT_B, 20U, IM_GPIO_FUNCTION_0,
                           IM_GPIO_PULL_NONE, IM_GPIO_SLEW_LOW,
                           IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("CIM0_SDA",
                           IM_GPIO_PORT_B, 24U, IM_GPIO_FUNCTION_0,
                           IM_GPIO_PULL_NONE, IM_GPIO_SLEW_LOW,
                           IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("CIM0_SCK",
                           IM_GPIO_PORT_B, 25U, IM_GPIO_FUNCTION_0,
                           IM_GPIO_PULL_NONE, IM_GPIO_SLEW_LOW,
                           IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("CIM0_PD",
                           IM_GPIO_PORT_B, 27U, IM_GPIO_FUNCTION_OUTPUT_LOW,
                           IM_GPIO_PULL_NONE, IM_GPIO_SLEW_LOW,
                           IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("PWMA",
                           IM_GPIO_PORT_C, 15U, IM_GPIO_FUNCTION_2,
                           IM_GPIO_PULL_NONE, IM_GPIO_SLEW_LOW,
                           IM_GPIO_DRIVE_STRENGTH_10MA, false),

    /* Keep the shared Wi-Fi/Ethernet supply off and Wi-Fi CS deasserted at boot. */
    IM_GPIO_PINMUX_CONFIG("WIFI_ETH_PWR",
                           IM_GPIO_PORT_D, 2U, IM_GPIO_FUNCTION_OUTPUT_HIGH,
                           IM_GPIO_PULL_NONE, IM_GPIO_SLEW_LOW,
                           IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("WIFI_CS",
                           IM_GPIO_PORT_D, 1U, IM_GPIO_FUNCTION_OUTPUT_LOW,
                           IM_GPIO_PULL_NONE, IM_GPIO_SLEW_LOW,
                           IM_GPIO_DRIVE_STRENGTH_10MA, false),

    IM_GPIO_PINMUX_CONFIG("UART0_RXD",
                           IM_GPIO_PORT_D, 8U, IM_GPIO_FUNCTION_0,
                           IM_GPIO_PULL_NONE, IM_GPIO_SLEW_LOW,
                           IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("UART0_TXD",
                           IM_GPIO_PORT_D, 9U, IM_GPIO_FUNCTION_0,
                           IM_GPIO_PULL_NONE, IM_GPIO_SLEW_LOW,
                           IM_GPIO_DRIVE_STRENGTH_10MA, false),
};

error_code_t bsp_pinmux_init(void)
{
    return im_gpio_apply_pinmux(s_board_pinmux,
                                IM_ARRAY_SIZE(s_board_pinmux));
}
