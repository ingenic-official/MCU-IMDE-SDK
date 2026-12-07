#include "hal_gpio.h"

typedef struct {
    hal_gpio_init_t irq_input;
    hal_gpio_init_t toggle_output;
    volatile uint32_t irq_count;
    volatile bool last_level;
} example_gpio_irq_counter_t;

static example_gpio_irq_counter_t s_example_gpio_irq_counter;

static void example_gpio_irq_counter_callback(gpio_regs_t *gpiox,
                                              uint32_t pin_mask,
                                              bool level,
                                              void *user_ctx)
{
    example_gpio_irq_counter_t *example;

    (void)gpiox;
    (void)pin_mask;

    example = (example_gpio_irq_counter_t *)user_ctx;
    example->irq_count++;
    example->last_level = level;
}

/*
 * Copy this function into main.c and call it directly from driver-init.
 *
 * Default wiring assumption for quick validation:
 * - PA24 is configured as output
 * - PA23 is configured as interrupt input
 * - short PA24 and PA23 together on the board or test fixture
 *
 * If your board uses different free GPIOs, only change the two marked
 * port/pin assignments below.
 */
error_code_t example_gpio_irq_counter_init(void)
{
    error_code_t ret;
    example_gpio_irq_counter_t *example;

    example = &s_example_gpio_irq_counter;

    hal_gpio_struct_init(&example->irq_input);
    example->irq_input.gpiox = GPIOA;
    example->irq_input.pin_mask = GPIO_PIN_23;
    example->irq_input.mode = HAL_GPIO_FUNCTION_INPUT;
    example->irq_input.pull = HAL_GPIO_PULL_NONE;

    hal_gpio_struct_init(&example->toggle_output);
    example->toggle_output.gpiox = GPIOA;
    example->toggle_output.pin_mask = GPIO_PIN_24;
    example->toggle_output.mode = HAL_GPIO_FUNCTION_OUTPUT_LOW;
    example->toggle_output.pull = HAL_GPIO_PULL_NONE;

    ret = hal_gpio_init(&example->irq_input);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_gpio_init(&example->toggle_output);
    if (ret != IM_OK) {
        (void)hal_gpio_deinit(&example->irq_input);
        return ret;
    }

    example->irq_count = 0U;
    example->last_level = false;

    ret = hal_gpio_register_irq_callback(example->irq_input.gpiox,
                                         example->irq_input.pin_mask,
                                         example_gpio_irq_counter_callback,
                                         example);
    if (ret != IM_OK) {
        (void)hal_gpio_deinit(&example->toggle_output);
        (void)hal_gpio_deinit(&example->irq_input);
        return ret;
    }

    ret = hal_gpio_enable_irq(example->irq_input.gpiox,
                              example->irq_input.pin_mask,
                              HAL_GPIO_IRQ_TRIGGER_EDGE_BOTH);
    if (ret != IM_OK) {
        (void)hal_gpio_deinit(&example->toggle_output);
        (void)hal_gpio_deinit(&example->irq_input);
        return ret;
    }

    return IM_OK;
}

error_code_t example_gpio_irq_counter_toggle(bool level)
{
    return hal_gpio_write_pin(
        s_example_gpio_irq_counter.toggle_output.gpiox,
        s_example_gpio_irq_counter.toggle_output.pin_mask,
        level ? HAL_GPIO_PIN_SET : HAL_GPIO_PIN_RESET);
}

uint32_t example_gpio_irq_counter_get_count(void)
{
    return s_example_gpio_irq_counter.irq_count;
}

bool example_gpio_irq_counter_get_last_level(void)
{
    return s_example_gpio_irq_counter.last_level;
}
