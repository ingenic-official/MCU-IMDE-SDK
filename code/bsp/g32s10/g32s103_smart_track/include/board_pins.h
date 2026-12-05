/**
 * @file board_pins.h
 * @brief Board GPIO signal mappings for g32s10/g32s103_smart_track.
 *
 * G32S103_PD_GIMBAL V1.0: QFN68 G32S103CZQ7, 8-bit DVP camera on CIM1,
 * a ULN2802-driven 4-phase step motor on PWM0-PWM3, a 16 Mbit SPI NOR boot
 * flash, a single-cell battery and a soft power latch.
 *
 * These macros describe the selected board GPIO signal mappings. GPIO
 * ownership and electrical configuration are applied by board_pinmux.c.
 */
#ifndef BOARD_G32S103_SMART_TRACK_PINS_H
#define BOARD_G32S103_SMART_TRACK_PINS_H

#include "im_gpio.h"

/* CAM_PWR_PA00 enables the U8 ETA5055 LDO that produces VCC_2V8 for the
 * camera FPC. The enable input has a 100K pull-down, so the rail stays off
 * until the camera driver enables it (board_camera.c). */
#define BOARD_CAM_PWR_EN         IM_GPIO_SIGNAL(IM_GPIO_PORT_A, 0U, true)

/* CIM1_PD is the sensor power-down input on FPC pin 20. It is active high
 * and has a 100K pull-down on the board; board_pinmux.c drives it high at
 * boot so the sensor stays quiet until the camera driver releases it. */
#define BOARD_CIM1_PWDN          IM_GPIO_SIGNAL(IM_GPIO_PORT_A, 1U, true)

/* VSYS_CTL_PB21 drives Q2, which pulls the Q1 PMOS gate low and latches
 * VSYS on after the user releases the power button. The pad must be driven
 * high as early as possible; board_pinmux.c does so at boot and
 * board_power_hold_enable() can re-assert it later. */
#define BOARD_POWER_HOLD         IM_GPIO_SIGNAL(IM_GPIO_PORT_B, 21U, true)

/* SW_CHECK_PB22 reads the power switch through D6; R20 (47K) pulls it up to
 * VCC_3V3, so the signal is active low while the button is pressed. */
#define BOARD_POWER_SWITCH       IM_GPIO_SIGNAL(IM_GPIO_PORT_B, 22U, false)

/* Front-panel LEDs, both driven through 1K resistors and active high:
 * FACE_CHECK_PC00 is the green LED, BAT_UV_PC01 the red battery-UV LED.
 * The charger status LEDs (BAT_CHG/BAT_FULL) are wired to the charger and
 * are not controlled by the SoC. */
#define BOARD_FACE_CHECK_LED_EN  IM_GPIO_SIGNAL(IM_GPIO_PORT_C, 0U, true)
#define BOARD_BAT_UV_LED_EN      IM_GPIO_SIGNAL(IM_GPIO_PORT_C, 1U, true)

/* Battery voltage sense: VSYS is divided by R16/R19 (both 1M/1%) before
 * ADC_BAT_PC15, so the pin sees half the battery voltage. The pad is ADC1
 * channel 7; the shell names that global channel ADC15. */
#define BOARD_BAT_ADC_INSTANCE   1U  /* im_adc_instance_t: IM_ADC_INSTANCE_1 */
#define BOARD_BAT_ADC_CHANNEL    7U
#define BOARD_BAT_ADC_DIV_NUM    1U
#define BOARD_BAT_ADC_DIV_DEN    2U

#endif /* BOARD_G32S103_SMART_TRACK_PINS_H */
