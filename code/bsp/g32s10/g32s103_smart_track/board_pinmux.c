/**
 * @file board_pinmux.c
 * @brief Pin mux for the G32S103 smart track board (G32S103CZQ7, QFN68).
 *
 * Net names follow schematic G32S103_PD_GIMBAL_V1_0_20261014A. Pads that no
 * peripheral uses are left at their reset default; the SoC pin descriptor for
 * this package is tools/imde/pinmux/g32s10/g32s103-qfn68.impx.
 */
#include "bsp_pinmux.h"

#include "board_adc.h"

#include "im_config.h"
#include "im_gpio.h"
#include "im_utils.h"

#define BSP_PINMUX_CHIP "g32s103"
#define BSP_PINMUX_PACKAGE "qfn68"

static const im_gpio_pinmux_config_t s_board_pinmux[] = {
    /* CAM_PWR enables the U8 ETA5055 LDO (VCC_2V8) for the camera FPC. The
     * enable input is pulled down on the board, so start with the rail off
     * and let board_camera_power_enable() turn it on. */
    IM_GPIO_PINMUX_CONFIG("CAM_PWR",
                           IM_GPIO_PORT_A, 0U, IM_GPIO_FUNCTION_OUTPUT_LOW,
                           IM_GPIO_PULL_NONE, IM_GPIO_SLEW_LOW,
                           IM_GPIO_DRIVE_STRENGTH_10MA, false),
    /* Sensor power-down, active high with a 100K board pull-down. Hold the
     * sensor off until the camera driver probes it. */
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

    /* ZB25VQ128DSJG 16 Mbit SPI NOR on the SFC pads. Keep the boot pad
     * pull-ups; BOOT_SEL1 (PB07) must stay low to boot from SFC. */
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
    /* BOOT_SEL1 has no fitted board pull resistor (R1 100K/NC); select SFC
     * boot with the internal pull-down. */
    IM_GPIO_PINMUX_CONFIG("BOOT_SEL1",
                           IM_GPIO_PORT_B, 7U, IM_GPIO_FUNCTION_INPUT,
                           IM_GPIO_PULL_DOWN, IM_GPIO_SLEW_LOW,
                           IM_GPIO_DRIVE_STRENGTH_10MA, false),

    /* BSP owns the motor pads. Without a motor backend, keep reset defaults. */
#if defined(CONFIG_MIDDLEWARE_STEP_MOTOR_BACKEND_PWM)
    IM_GPIO_PINMUX_CONFIG("MOTOR_A",
                           IM_GPIO_PORT_B, 19U, IM_GPIO_FUNCTION_2,
                           IM_GPIO_PULL_NONE, IM_GPIO_SLEW_LOW,
                           IM_GPIO_DRIVE_STRENGTH_30MA, false),
    IM_GPIO_PINMUX_CONFIG("MOTOR_B",
                           IM_GPIO_PORT_B, 18U, IM_GPIO_FUNCTION_2,
                           IM_GPIO_PULL_NONE, IM_GPIO_SLEW_LOW,
                           IM_GPIO_DRIVE_STRENGTH_30MA, false),
    IM_GPIO_PINMUX_CONFIG("MOTOR_C",
                           IM_GPIO_PORT_B, 17U, IM_GPIO_FUNCTION_2,
                           IM_GPIO_PULL_NONE, IM_GPIO_SLEW_LOW,
                           IM_GPIO_DRIVE_STRENGTH_30MA, false),
    IM_GPIO_PINMUX_CONFIG("MOTOR_D",
                           IM_GPIO_PORT_B, 16U, IM_GPIO_FUNCTION_2,
                           IM_GPIO_PULL_NONE, IM_GPIO_SLEW_LOW,
                           IM_GPIO_DRIVE_STRENGTH_30MA, false),
#elif defined(CONFIG_MIDDLEWARE_STEP_MOTOR_BACKEND_GPIO)
    /* Start GPIO half-step mode with all windings off. */
    IM_GPIO_PINMUX_CONFIG("MOTOR_A",
                           IM_GPIO_PORT_B, 19U, IM_GPIO_FUNCTION_OUTPUT_LOW,
                           IM_GPIO_PULL_NONE, IM_GPIO_SLEW_LOW,
                           IM_GPIO_DRIVE_STRENGTH_30MA, false),
    IM_GPIO_PINMUX_CONFIG("MOTOR_B",
                           IM_GPIO_PORT_B, 18U, IM_GPIO_FUNCTION_OUTPUT_LOW,
                           IM_GPIO_PULL_NONE, IM_GPIO_SLEW_LOW,
                           IM_GPIO_DRIVE_STRENGTH_30MA, false),
    IM_GPIO_PINMUX_CONFIG("MOTOR_C",
                           IM_GPIO_PORT_B, 17U, IM_GPIO_FUNCTION_OUTPUT_LOW,
                           IM_GPIO_PULL_NONE, IM_GPIO_SLEW_LOW,
                           IM_GPIO_DRIVE_STRENGTH_30MA, false),
    IM_GPIO_PINMUX_CONFIG("MOTOR_D",
                           IM_GPIO_PORT_B, 16U, IM_GPIO_FUNCTION_OUTPUT_LOW,
                           IM_GPIO_PULL_NONE, IM_GPIO_SLEW_LOW,
                           IM_GPIO_DRIVE_STRENGTH_30MA, false),
#endif
    /* VSYS_CTL latches the Q1 PMOS on as soon as firmware runs; without this
     * output the board powers down when the user releases the button. */
    IM_GPIO_PINMUX_CONFIG("VSYS_CTL",
                           IM_GPIO_PORT_B, 21U, IM_GPIO_FUNCTION_OUTPUT_HIGH,
                           IM_GPIO_PULL_NONE, IM_GPIO_SLEW_LOW,
                           IM_GPIO_DRIVE_STRENGTH_10MA, false),
    /* Power switch state through D6, pulled up by R20 47K; active low. */
    IM_GPIO_PINMUX_CONFIG("SW_CHECK",
                           IM_GPIO_PORT_B, 22U, IM_GPIO_FUNCTION_INPUT,
                           IM_GPIO_PULL_NONE, IM_GPIO_SLEW_LOW,
                           IM_GPIO_DRIVE_STRENGTH_10MA, false),
    /* Camera SCCB is hardware I2C1; 4.7K pull-ups to VCC_2V8 are on the FPC
     * side, so do not enable internal pull-ups. */
    IM_GPIO_PINMUX_CONFIG("CIM1_SDA",
                           IM_GPIO_PORT_B, 24U, IM_GPIO_FUNCTION_0,
                           IM_GPIO_PULL_NONE, IM_GPIO_SLEW_LOW,
                           IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("CIM1_SCK",
                           IM_GPIO_PORT_B, 25U, IM_GPIO_FUNCTION_0,
                           IM_GPIO_PULL_NONE, IM_GPIO_SLEW_LOW,
                           IM_GPIO_DRIVE_STRENGTH_10MA, false),

    /* Front-panel LEDs, active high. They stay dark until board_led_set(). */
    IM_GPIO_PINMUX_CONFIG("FACE_CHECK",
                           IM_GPIO_PORT_C, 0U, IM_GPIO_FUNCTION_OUTPUT_LOW,
                           IM_GPIO_PULL_NONE, IM_GPIO_SLEW_LOW,
                           IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("BAT_UV",
                           IM_GPIO_PORT_C, 1U, IM_GPIO_FUNCTION_OUTPUT_LOW,
                           IM_GPIO_PULL_NONE, IM_GPIO_SLEW_LOW,
                           IM_GPIO_DRIVE_STRENGTH_10MA, false),
    /* ADC15 samples VSYS through the R16/R19 1:2 divider. */
    IM_GPIO_PINMUX_CONFIG("ADC_BAT",
                           IM_GPIO_PORT_C, 15U, IM_GPIO_FUNCTION_0,
                           IM_GPIO_PULL_NONE, IM_GPIO_SLEW_LOW,
                           IM_GPIO_DRIVE_STRENGTH_10MA, false),

    /* Debug console on UART0; the reset default for these pads is JTAG
     * (TMS/TCK), so select function 0 explicitly. */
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
    error_code_t ret;

    ret = im_gpio_apply_pinmux(s_board_pinmux,
                               IM_ARRAY_SIZE(s_board_pinmux));
    if (ret != IM_OK) {
        return ret;
    }

    /* core_v1 has no separate board bring-up hook, so the ADC1 module clock is
     * opened here: the SPL leaves the SADC1 gate closed and both the shell ADC
     * command and the battery monitor need a running ADC. The call is
     * idempotent and a failure is retried by the battery monitor; a clock
     * fault must not abort boot. */
    (void)board_adc_clock_enable();

    return IM_OK;
}
