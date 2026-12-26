/**
 * @file board_pins.h
 * @brief Board GPIO signal mappings for g32s10/g32s105_evb.
 *
 * These macros describe the selected board GPIO signal mappings. GPIO
 * ownership and electrical configuration are applied by board_pinmux.c.
 */
#ifndef BOARD_G32S105_EVB_PINS_H
#define BOARD_G32S105_EVB_PINS_H

#include "im_gpio.h"

/* PA19 enables the CS8302M amplifier; PC15 carries PWMA playback. */
#define BOARD_AUDIO_POWER_EN     IM_GPIO_SIGNAL(IM_GPIO_PORT_A, 19U, true)

/* The SC035 driver drives PB27 low then high; CON1 RST uses unpopulated R39. */
#define BOARD_CAM_PWR_EN         IM_GPIO_SIGNAL(IM_GPIO_PORT_A, 18U, true)
#define BOARD_CIM0_RST           IM_GPIO_SIGNAL(IM_GPIO_PORT_INVALID, 0U, false)
#define BOARD_CIM0_PWDN          IM_GPIO_SIGNAL(IM_GPIO_PORT_B, 27U, true)

/* eFuse programming enable, active high; leave disabled at initialization. */
#define BOARD_EFUSE_EN           IM_GPIO_SIGNAL(IM_GPIO_PORT_A, 21U, true)

/* LCD backlight enable, active high. */
#define BOARD_LCD_BL             IM_GPIO_SIGNAL(IM_GPIO_PORT_A, 4U, true)

/* LCD_3V3 uses an active-low PMOS switch and supplies both panel and touch. */
#define BOARD_LCD_PWREN          IM_GPIO_SIGNAL(IM_GPIO_PORT_A, 3U, false)

/* LCD and touch-panel reset, both active low; touch interrupt, active low. */
#define BOARD_LCD_RST            IM_GPIO_SIGNAL(IM_GPIO_PORT_A, 2U, false)
#define BOARD_TP_RST             IM_GPIO_SIGNAL(IM_GPIO_PORT_A, 13U, false)
#define BOARD_TP_INT             IM_GPIO_SIGNAL(IM_GPIO_PORT_A, 12U, false)

/* Q1 switches the shared Wi-Fi/Ethernet supply; SKW6621 CS is active high. */
#define BOARD_WIFI_PWR_EN        IM_GPIO_SIGNAL(IM_GPIO_PORT_D, 2U, false)
#define BOARD_WIFI_CS            IM_GPIO_SIGNAL(IM_GPIO_PORT_D, 1U, true)

/* The TF socket grounds CD on insertion, also switching Q3 on in hardware. */
#define BOARD_MSC_CD             IM_GPIO_SIGNAL(IM_GPIO_PORT_A, 20U, false)

#endif /* BOARD_G32S105_EVB_PINS_H */
