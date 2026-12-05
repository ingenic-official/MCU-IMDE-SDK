#ifndef DRIVERS_G32S10_MSC_PINMUX_H
#define DRIVERS_G32S10_MSC_PINMUX_H

#include <stdint.h>
#include "hal_gpio.h"

#define MSC_BUS_DATA_PIN_MAX 8U

typedef struct {
    hal_gpio_init_t clk;
    hal_gpio_init_t cmd;
    hal_gpio_init_t data[MSC_BUS_DATA_PIN_MAX];
    uint8_t data_count;
} msc_bus_pins_t;

#define MSC_PIN(port_, pin_, function_) { \
    .gpiox = (port_), .pin_mask = GPIO_PIN_##pin_, .mode = (function_), \
    .pull = HAL_GPIO_PULL_NONE, .speed = HAL_GPIO_SPEED_HIGH, \
    .drive_strength = HAL_GPIO_DRIVE_STRENGTH_20MA, .schmitt = false }

static const msc_bus_pins_t g32s10_msc0_pb0_pins = {
    .clk = MSC_PIN(GPIOB, 4, HAL_GPIO_FUNCTION_1),
    .cmd = MSC_PIN(GPIOB, 2, HAL_GPIO_FUNCTION_1),
    .data = {
        MSC_PIN(GPIOB, 3, HAL_GPIO_FUNCTION_1),
        MSC_PIN(GPIOB, 1, HAL_GPIO_FUNCTION_1),
        MSC_PIN(GPIOB, 5, HAL_GPIO_FUNCTION_1),
        MSC_PIN(GPIOB, 0, HAL_GPIO_FUNCTION_1),
    },
    .data_count = 4U,
};

static const msc_bus_pins_t g32s10_msc0_pb1_pins = {
    .clk = MSC_PIN(GPIOB, 8, HAL_GPIO_FUNCTION_0),
    .cmd = MSC_PIN(GPIOB, 9, HAL_GPIO_FUNCTION_0),
    .data = {
        MSC_PIN(GPIOB, 10, HAL_GPIO_FUNCTION_0),
        MSC_PIN(GPIOB, 11, HAL_GPIO_FUNCTION_0),
        MSC_PIN(GPIOB, 12, HAL_GPIO_FUNCTION_0),
        MSC_PIN(GPIOB, 13, HAL_GPIO_FUNCTION_0),
    },
    .data_count = 4U,
};

static const msc_bus_pins_t g32s10_msc1_pa_pins = {
    .clk = MSC_PIN(GPIOA, 23, HAL_GPIO_FUNCTION_1),
    .cmd = MSC_PIN(GPIOA, 24, HAL_GPIO_FUNCTION_1),
    .data = {
        MSC_PIN(GPIOA, 25, HAL_GPIO_FUNCTION_1),
        MSC_PIN(GPIOA, 26, HAL_GPIO_FUNCTION_1),
        MSC_PIN(GPIOA, 27, HAL_GPIO_FUNCTION_1),
        MSC_PIN(GPIOA, 28, HAL_GPIO_FUNCTION_1),
    },
    .data_count = 4U,
};

static const msc_bus_pins_t g32s10_msc1_pb_pins = {
    .clk = MSC_PIN(GPIOB, 21, HAL_GPIO_FUNCTION_1),
    .cmd = MSC_PIN(GPIOB, 22, HAL_GPIO_FUNCTION_1),
    .data = {
        MSC_PIN(GPIOB, 23, HAL_GPIO_FUNCTION_1),
        MSC_PIN(GPIOB, 26, HAL_GPIO_FUNCTION_1),
        MSC_PIN(GPIOB, 25, HAL_GPIO_FUNCTION_1),
        MSC_PIN(GPIOB, 24, HAL_GPIO_FUNCTION_1),
    },
    .data_count = 4U,
};

static const msc_bus_pins_t g32s10_msc1_pc_pins = {
    .clk = MSC_PIN(GPIOC, 11, HAL_GPIO_FUNCTION_3),
    .cmd = MSC_PIN(GPIOC, 12, HAL_GPIO_FUNCTION_3),
    .data = {
        MSC_PIN(GPIOC, 10, HAL_GPIO_FUNCTION_3),
        MSC_PIN(GPIOC, 9, HAL_GPIO_FUNCTION_3),
        MSC_PIN(GPIOC, 14, HAL_GPIO_FUNCTION_3),
        MSC_PIN(GPIOC, 13, HAL_GPIO_FUNCTION_3),
    },
    .data_count = 4U,
};

#undef MSC_PIN

#endif
