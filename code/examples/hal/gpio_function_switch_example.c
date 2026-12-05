#include "hal_gpio.h"

static hal_gpio_init_t s_example_gpio_function_switch_init = {
    .gpiox = GPIOD, /* Change this port if PD6 is not free on your board. */
    .pin_mask = GPIO_PIN_6, /* Change this pin if PD6 is not free on your board. */
    .mode = HAL_GPIO_FUNCTION_OUTPUT_LOW,
    .pull = HAL_GPIO_PULL_NONE,
    .speed = HAL_GPIO_SPEED_LOW,
    .drive_strength = HAL_GPIO_DRIVE_STRENGTH_10MA,
    .schmitt = false,
};

/*
 * Copy these functions into main.c and call them directly.
 *
 * Default example flow:
 * 1. example_gpio_function_switch_init()
 *    - configure the selected pin as GPIO output low
 * 2. example_gpio_function_switch_set_output_high()
 *    - switch the same pin to GPIO output high
 * 3. example_gpio_function_switch_set_input()
 *    - switch the same pin to GPIO input
 * 4. example_gpio_function_switch_set_func0()
 *    - switch the same pin to alternate FUNC0
 *
 * If your board uses another free pin, only change the two marked
 * port/pin assignments above.
 */

error_code_t example_gpio_function_switch_init(void)
{
    s_example_gpio_function_switch_init.mode = HAL_GPIO_FUNCTION_OUTPUT_LOW;
    return hal_gpio_init(&s_example_gpio_function_switch_init);
}

error_code_t example_gpio_function_switch_set_output_low(void)
{
    s_example_gpio_function_switch_init.mode = HAL_GPIO_FUNCTION_OUTPUT_LOW;
    return hal_gpio_init(&s_example_gpio_function_switch_init);
}

error_code_t example_gpio_function_switch_set_output_high(void)
{
    s_example_gpio_function_switch_init.mode = HAL_GPIO_FUNCTION_OUTPUT_HIGH;
    return hal_gpio_init(&s_example_gpio_function_switch_init);
}

error_code_t example_gpio_function_switch_set_input(void)
{
    s_example_gpio_function_switch_init.mode = HAL_GPIO_FUNCTION_INPUT;
    return hal_gpio_init(&s_example_gpio_function_switch_init);
}

error_code_t example_gpio_function_switch_set_func0(void)
{
    s_example_gpio_function_switch_init.mode = HAL_GPIO_FUNCTION_0;
    return hal_gpio_init(&s_example_gpio_function_switch_init);
}

error_code_t example_gpio_function_switch_set_func1(void)
{
    s_example_gpio_function_switch_init.mode = HAL_GPIO_FUNCTION_1;
    return hal_gpio_init(&s_example_gpio_function_switch_init);
}
