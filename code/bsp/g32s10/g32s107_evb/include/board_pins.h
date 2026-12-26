/**
 * @file board_pins.h
 * @brief Board GPIO signal mappings for g32s10/g32s107_evb.
 *
 * These macros describe the selected board GPIO signal mappings. GPIO
 * ownership and electrical configuration are applied by board_pinmux.c.
 */
#ifndef BOARD_G32S107_EVB_PINS_H
#define BOARD_G32S107_EVB_PINS_H

#include "im_config.h"
#include "im_gpio.h"

/* PD04 enables the U8 boost that produces VCC5V from VSYS. VCC5V feeds the
 * audio LDO (U21), the amplifier VDD (through FB2), the LCD MIPI/backlight
 * boost (U17) and the IR-LED connector (CON4), so board_pinmux_init() enables
 * it unconditionally as a board-level rail. */
#define BOARD_VCC5V_PWR_EN       IM_GPIO_SIGNAL(IM_GPIO_PORT_D, 4U, true)

/* Fill lights on the CON4 LED connector: the FPC carries an IR string and a
 * white string, both fed from VCC5V and switched separately by IRLED_EN (PB14)
 * and WLED_EN (PB15), active high (schematic sheet 07_Camera/LED: CON4 pins 4
 * and 6 are the two control nets, pins 1/2 VCC5V, pins 3/5 GND).
 * board_pinmux.c reserves both pads as GPIO outputs low, so both lights stay
 * dark until board_led_set() turns them on. */
#define BOARD_IR_LED_EN          IM_GPIO_SIGNAL(IM_GPIO_PORT_B, 14U, true)
#define BOARD_WHITE_LED_EN       IM_GPIO_SIGNAL(IM_GPIO_PORT_B, 15U, true)

/* Schematic net SPK_EN_PC07: drives the CS8302M class-D amplifier SD pin
 * through R202. The microphone bias is supplied independently of this pin, so
 * it is asserted only while PWMA playback runs (see board_audio.c). */
#define BOARD_AUDIO_POWER_EN     IM_GPIO_SIGNAL(IM_GPIO_PORT_C, 7U, true)

/* microSD card detect on MSC1, active low. */
#define BOARD_MSC_CD             IM_GPIO_SIGNAL(IM_GPIO_PORT_C, 8U, false)

/* Keep the selected DVP sensor in PWDN from pinmux initialization onward.
 * The shared polarity is also applied to the camera port config, so the CIMx
 * PWDN macros below carry it directly instead of a second hardcoded value. */
#if defined(CONFIG_DEVICE_SENSOR_TC6036_DVP)
#define BOARD_CAMERA_PWDN_ACTIVE_LEVEL false
#define BOARD_CAMERA_PWDN_PINMUX_FUNCTION IM_GPIO_FUNCTION_OUTPUT_LOW
#else
#define BOARD_CAMERA_PWDN_ACTIVE_LEVEL true
#define BOARD_CAMERA_PWDN_PINMUX_FUNCTION IM_GPIO_FUNCTION_OUTPUT_HIGH
#endif

/* Camera supplies and controls. CIM1 hosts the GC0308 DVP sensor, CIM0 hosts
 * the SC035HGS MIPI sensor (or a second DVP sensor). */
#define BOARD_CAM_PWR_EN         IM_GPIO_SIGNAL(IM_GPIO_PORT_D, 5U, true)
#define BOARD_CIM1_RST           IM_GPIO_SIGNAL(IM_GPIO_PORT_A, 16U, false)
#define BOARD_CIM1_PWDN          IM_GPIO_SIGNAL(IM_GPIO_PORT_C, 5U, BOARD_CAMERA_PWDN_ACTIVE_LEVEL)
#define BOARD_CIM0_RST           IM_GPIO_SIGNAL(IM_GPIO_PORT_B, 27U, false)
#define BOARD_CIM0_PWDN          IM_GPIO_SIGNAL(IM_GPIO_PORT_B, 26U, BOARD_CAMERA_PWDN_ACTIVE_LEVEL)

/* Ethernet PHY supply switch (Q7, active low) and RESET_N (active low). */
#define BOARD_MAC_PWR_EN         IM_GPIO_SIGNAL(IM_GPIO_PORT_D, 6U, false)
#define BOARD_MAC_RST            IM_GPIO_SIGNAL(IM_GPIO_PORT_D, 7U, false)

/* WiFi/BT module supply switch (Q6, active low). PA19 drives the module CS
 * input through R158 and is left unconfigured here. */
#define BOARD_WIFI_CS            IM_GPIO_SIGNAL(IM_GPIO_PORT_A, 19U, true)
#define BOARD_WIFI_PWR_EN        IM_GPIO_SIGNAL(IM_GPIO_PORT_A, 18U, false)

/* eFuse programming enable, active high. */
#define BOARD_EFUSE_EN           IM_GPIO_SIGNAL(IM_GPIO_PORT_C, 4U, true)

/* LCD backlight/MIPI boost enable (BL_MIPI_PD00), active high. R18 (0R) is
 * fitted between PD00 and this net; the alternate R17 (0R/NC) would instead
 * make PD00 the PWR_SW power-latch gate. */
#define BOARD_LCD_BL             IM_GPIO_SIGNAL(IM_GPIO_PORT_D, 0U, true)

/* LCD_3V3 rail switch (Q4 PMOS, gate driven by BOOT_SEL0_PB06 through R116),
 * active low. Also the BOOT_SEL0 strap: it must stay high until after the boot
 * ROM has sampled the strap, so board_pinmux_init() leaves it high. */
#define BOARD_LCD_PWREN          IM_GPIO_SIGNAL(IM_GPIO_PORT_B, 6U, false)

/* LCD and touch-panel reset, both active low; touch interrupt, active low. */
#define BOARD_LCD_RST            IM_GPIO_SIGNAL(IM_GPIO_PORT_D, 1U, false)
#define BOARD_TP_RST             IM_GPIO_SIGNAL(IM_GPIO_PORT_A, 1U, false)
#define BOARD_TP_INT             IM_GPIO_SIGNAL(IM_GPIO_PORT_A, 0U, false)

#endif /* BOARD_G32S107_EVB_PINS_H */
