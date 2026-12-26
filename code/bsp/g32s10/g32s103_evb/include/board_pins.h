/**
 * @file board_pins.h
 * @brief GPIO signal mappings for the G32S103 EVB V1.0.
 *
 * These macros describe the selected board GPIO signal mappings. GPIO
 * ownership and electrical configuration are applied by board_pinmux.c.
 */
#ifndef BOARD_G32S103_EVB_PINS_H
#define BOARD_G32S103_EVB_PINS_H

#include "im_config.h"
#include "im_gpio.h"

/* CON1 (CIM1/DVP) has separate reset and power-down controls. */
#define BOARD_CIM1_RST           IM_GPIO_SIGNAL(IM_GPIO_PORT_A, 0U, false)
#define BOARD_CIM1_PWDN          IM_GPIO_SIGNAL(IM_GPIO_PORT_A, 1U, true)

/* CON2 (CIM0/MIPI) exposes PB21 as PWDN (SC035HGS XSHUTDN).
 * Its RST contact has an optional link (R34) to PB21, not a separate GPIO. */
#define BOARD_CIM0_PWDN          IM_GPIO_SIGNAL(IM_GPIO_PORT_B, 21U, true)

/* Both camera connectors share the rail switch and I2C1 on PB24/PB25. */
#define BOARD_CAM_PWR_EN         IM_GPIO_SIGNAL(IM_GPIO_PORT_B, 22U, true)

/* PC01 drives the CS8302M amplifier shutdown pin; PC15 carries PWMA. */
#define BOARD_AUDIO_POWER_EN     IM_GPIO_SIGNAL(IM_GPIO_PORT_C, 1U, true)

#endif /* BOARD_G32S103_EVB_PINS_H */
