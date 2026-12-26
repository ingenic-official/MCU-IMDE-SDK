/**
 * @file board_pinmux.c
 * @brief Board pinmux for the G32S103 EVB V1.0.
 */

#include "bsp_pinmux.h"

#include "im_config.h"
#include "im_gpio.h"
#include "im_utils.h"

#define BSP_PINMUX_CHIP "g32s103"
#define BSP_PINMUX_PACKAGE "qfn68"

static const im_gpio_pinmux_config_t s_board_pinmux[] = {
    /* CON1: CIM1 DVP. Hold reset and power-down asserted at startup. */
    IM_GPIO_PINMUX_CONFIG("CIM1_RST",
                           IM_GPIO_PORT_A, 0U, IM_GPIO_FUNCTION_OUTPUT_LOW,
                           IM_GPIO_PULL_NONE, IM_GPIO_SLEW_LOW,
                           IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("CIM1_PWDN",
                           IM_GPIO_PORT_A, 1U, IM_GPIO_FUNCTION_OUTPUT_HIGH,
                           IM_GPIO_PULL_NONE, IM_GPIO_SLEW_LOW,
                           IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("CIM1_D0",
                           IM_GPIO_PORT_A, 2U, IM_GPIO_FUNCTION_3,
                           IM_GPIO_PULL_NONE, IM_GPIO_SLEW_LOW,
                           IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("CIM1_D1",
                           IM_GPIO_PORT_A, 3U, IM_GPIO_FUNCTION_3,
                           IM_GPIO_PULL_NONE, IM_GPIO_SLEW_LOW,
                           IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("CIM1_D2",
                           IM_GPIO_PORT_A, 4U, IM_GPIO_FUNCTION_3,
                           IM_GPIO_PULL_NONE, IM_GPIO_SLEW_LOW,
                           IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("CIM1_D3",
                           IM_GPIO_PORT_A, 5U, IM_GPIO_FUNCTION_3,
                           IM_GPIO_PULL_NONE, IM_GPIO_SLEW_LOW,
                           IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("CIM1_D4",
                           IM_GPIO_PORT_A, 6U, IM_GPIO_FUNCTION_3,
                           IM_GPIO_PULL_NONE, IM_GPIO_SLEW_LOW,
                           IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("CIM1_D5",
                           IM_GPIO_PORT_A, 7U, IM_GPIO_FUNCTION_3,
                           IM_GPIO_PULL_NONE, IM_GPIO_SLEW_LOW,
                           IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("CIM1_D6",
                           IM_GPIO_PORT_A, 8U, IM_GPIO_FUNCTION_3,
                           IM_GPIO_PULL_NONE, IM_GPIO_SLEW_LOW,
                           IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("CIM1_D7",
                           IM_GPIO_PORT_A, 9U, IM_GPIO_FUNCTION_3,
                           IM_GPIO_PULL_NONE, IM_GPIO_SLEW_LOW,
                           IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("CIM1_MCLK",
                           IM_GPIO_PORT_A, 10U, IM_GPIO_FUNCTION_3,
                           IM_GPIO_PULL_NONE, IM_GPIO_SLEW_LOW,
                           IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("CIM1_PCLK",
                           IM_GPIO_PORT_A, 11U, IM_GPIO_FUNCTION_3,
                           IM_GPIO_PULL_NONE, IM_GPIO_SLEW_LOW,
                           IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("CIM1_HSYNC",
                           IM_GPIO_PORT_A, 12U, IM_GPIO_FUNCTION_3,
                           IM_GPIO_PULL_NONE, IM_GPIO_SLEW_LOW,
                           IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("CIM1_VSYNC",
                           IM_GPIO_PORT_A, 13U, IM_GPIO_FUNCTION_3,
                           IM_GPIO_PULL_NONE, IM_GPIO_SLEW_LOW,
                           IM_GPIO_DRIVE_STRENGTH_10MA, false),

    /* On-board SPI NAND. */
    IM_GPIO_PINMUX_CONFIG("SFC_CLK",
                           IM_GPIO_PORT_B, 0U, IM_GPIO_FUNCTION_0,
                           IM_GPIO_PULL_UP, IM_GPIO_SLEW_LOW,
                           IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("SFC_CE",
                           IM_GPIO_PORT_B, 1U, IM_GPIO_FUNCTION_0,
                           IM_GPIO_PULL_UP, IM_GPIO_SLEW_LOW,
                           IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("SFC_D0_DT",
                           IM_GPIO_PORT_B, 2U, IM_GPIO_FUNCTION_0,
                           IM_GPIO_PULL_UP, IM_GPIO_SLEW_LOW,
                           IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("SFC_D1_DR",
                           IM_GPIO_PORT_B, 3U, IM_GPIO_FUNCTION_0,
                           IM_GPIO_PULL_UP, IM_GPIO_SLEW_LOW,
                           IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("SFC_D2_WP",
                           IM_GPIO_PORT_B, 4U, IM_GPIO_FUNCTION_0,
                           IM_GPIO_PULL_UP, IM_GPIO_SLEW_LOW,
                           IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("SFC_D3_HOLD",
                           IM_GPIO_PORT_B, 5U, IM_GPIO_FUNCTION_0,
                           IM_GPIO_PULL_UP, IM_GPIO_SLEW_LOW,
                           IM_GPIO_DRIVE_STRENGTH_10MA, false),

    /* CON2: CIM0 MIPI. Leave its differential RX pads in MIPI mode. */
    IM_GPIO_PINMUX_CONFIG("CIM0_MCLK",
                           IM_GPIO_PORT_B, 20U, IM_GPIO_FUNCTION_0,
                           IM_GPIO_PULL_NONE, IM_GPIO_SLEW_LOW,
                           IM_GPIO_DRIVE_STRENGTH_10MA, false),
    /* PB21 is the CON2 PWDN/XSHUTDN line. */
    IM_GPIO_PINMUX_CONFIG("CIM0_PWDN",
                           IM_GPIO_PORT_B, 21U, IM_GPIO_FUNCTION_OUTPUT_HIGH,
                           IM_GPIO_PULL_NONE, IM_GPIO_SLEW_LOW,
                           IM_GPIO_DRIVE_STRENGTH_10MA, false),

    /* Both cameras share CAM_PWR and I2C1. Leave the rail off at startup. */
    IM_GPIO_PINMUX_CONFIG("CAM_PWR",
                           IM_GPIO_PORT_B, 22U, IM_GPIO_FUNCTION_OUTPUT_LOW,
                           IM_GPIO_PULL_NONE, IM_GPIO_SLEW_LOW,
                           IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("I2C1_SDA",
                           IM_GPIO_PORT_B, 24U, IM_GPIO_FUNCTION_0,
                           IM_GPIO_PULL_NONE, IM_GPIO_SLEW_LOW,
                           IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("I2C1_SCK",
                           IM_GPIO_PORT_B, 25U, IM_GPIO_FUNCTION_0,
                           IM_GPIO_PULL_NONE, IM_GPIO_SLEW_LOW,
                           IM_GPIO_DRIVE_STRENGTH_10MA, false),

    /* PC01 gates the speaker amplifier; PC15 carries PWMA. */
    IM_GPIO_PINMUX_CONFIG("SPK_EN",
                           IM_GPIO_PORT_C, 1U, IM_GPIO_FUNCTION_OUTPUT_LOW,
                           IM_GPIO_PULL_NONE, IM_GPIO_SLEW_LOW,
                           IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("PWMA",
                           IM_GPIO_PORT_C, 15U, IM_GPIO_FUNCTION_2,
                           IM_GPIO_PULL_NONE, IM_GPIO_SLEW_LOW,
                           IM_GPIO_DRIVE_STRENGTH_10MA, false),

    /* UART0 debug console. */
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
