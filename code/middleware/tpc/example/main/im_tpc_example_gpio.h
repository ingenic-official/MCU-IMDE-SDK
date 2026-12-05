#ifndef IM_TPC_EXAMPLE_GPIO_H
#define IM_TPC_EXAMPLE_GPIO_H

#include "hal_gpio.h"
#include "im_error.h"
#include "im_time.h"

#define IM_TPC_EXAMPLE_GPIOA_MASK ((1UL << 22U) - 1UL)
#define IM_TPC_EXAMPLE_GPIOC_MASK (0xFFUL << 8U)
#define IM_TPC_EXAMPLE_FPGA_CONTROL_MASK (GPIO_PIN_23 | GPIO_PIN_24)

/**
 * @brief Drive the FPGA-only PA23/PA24 control pins high.
 *
 * The pins are first configured as GPIO outputs with a known low level, then
 * explicitly driven high. This control is not required by the real board.
 *
 * @return IM_OK on success, otherwise a GPIO HAL error.
 */
static inline error_code_t im_tpc_example_fpga_ctrl_init(void)
{
    hal_gpio_init_t config;
    error_code_t ret;

    hal_gpio_struct_init(&config);
    config.gpiox = GPIOA;
    config.pin_mask = IM_TPC_EXAMPLE_FPGA_CONTROL_MASK;
    config.mode = HAL_GPIO_FUNCTION_OUTPUT_LOW;
    ret = hal_gpio_init(&config);
    if (ret == IM_OK) {
        ret = hal_gpio_write_pin(GPIOA,
                                 IM_TPC_EXAMPLE_FPGA_CONTROL_MASK,
                                 HAL_GPIO_PIN_SET);
    }
    if (ret != IM_OK) {
        return ret;
    }
    sys_time_delay_ms(500U);

    return IM_OK;
}

/**
 * @brief Configure the TPC pin function used by the board example image.
 *
 * Configures PA0..21 and PC8..15 as TPC function 1. It does not touch the
 * FPGA-only PA23/PA24 control pins.
 *
 * @return IM_OK on success, otherwise a GPIO HAL error.
 */
static inline error_code_t im_tpc_example_gpio_init(void)
{
    hal_gpio_init_t config;
    error_code_t ret;

    hal_gpio_struct_init(&config);
    config.gpiox = GPIOA;
    config.pin_mask = IM_TPC_EXAMPLE_GPIOA_MASK;
    config.mode = HAL_GPIO_FUNCTION_1;
    ret = hal_gpio_init(&config);
    if (ret != IM_OK) {
        return ret;
    }
    config.gpiox = GPIOC;
    config.pin_mask = IM_TPC_EXAMPLE_GPIOC_MASK;
    return hal_gpio_init(&config);
}

#endif /* IM_TPC_EXAMPLE_GPIO_H */
