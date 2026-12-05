#include <stdbool.h>
#include <stdint.h>

#include "hal_cpm.h"
#include "hal_gpio.h"
#include "hal_ost.h"
#include "im_error.h"
#include "im_irq.h"
#include "im_log.h"
#include "im_time.h"

/*
 * HAL OST interrupt example.
 *
 * This example follows the old SDK tcu_test9 OST flow and uses EXTAL:
 * - external 24 MHz clock source;
 * - prescaler encoding 0, divide by 1;
 * - FULL compare value calculated from the target period;
 * - counter preload 0;
 * - count-to-FULL period mode;
 * - slow shutdown mode.
 *
 * Board prerequisites before running this example:
 * - Initialize the SDK IRQ framework before calling this example.
 * - Ensure the TCU/OST register clock is accessible in board/SoC clock code.
 * - Enable CONFIG_DRIVER_OST before building this example. When enabled,
 *   systick uses OST LL timebase only and does not register IRQ_TCU_OST.
 * - The current FPGA environment requires PA23 to be driven high.
 * - PB16 is used as the toggled GPIO output, matching the old SDK test.
 */

#define EXAMPLE_OST_PERIOD_US            (200000U)
#define EXAMPLE_OST_PRESCALER_DIVIDER    (1U)
#define EXAMPLE_OST_TICK_PER_US          (EXTAL_CLOCK_HZ / 1000000U)
#define EXAMPLE_OST_FULL_VALUE           ((EXAMPLE_OST_TICK_PER_US * \
                                           EXAMPLE_OST_PERIOD_US) / \
                                          EXAMPLE_OST_PRESCALER_DIVIDER)
#define EXAMPLE_OST_COUNT_VALUE          (0U)
#define EXAMPLE_OST_GPIO                 GPIOB
#define EXAMPLE_OST_GPIO_PIN             GPIO_PIN_16
#define EXAMPLE_FPGA_CTRL_GPIO           GPIOA
#define EXAMPLE_FPGA_CTRL_PIN            GPIO_PIN_23

static hal_ost_handle_t s_example_ost_handle;

static error_code_t example_hal_ost_check_ret(error_code_t ret,
                                              const char *step)
{
    if (ret != IM_OK) {
        IM_LOGE("HAL OST example: %s failed, ret=%d", step, (int)ret);
    }

    return ret;
}

static error_code_t example_fpga_ctrl_gpio(void)
{
    hal_gpio_init_t gpio_init;
    error_code_t ret;

    hal_gpio_struct_init(&gpio_init);
    gpio_init.gpiox = EXAMPLE_FPGA_CTRL_GPIO;
    gpio_init.mode = HAL_GPIO_FUNCTION_OUTPUT_HIGH;
    gpio_init.pull = HAL_GPIO_PULL_NONE;
    gpio_init.pin_mask = EXAMPLE_FPGA_CTRL_PIN;

    ret = hal_gpio_init(&gpio_init);
    if (ret != IM_OK) {
        return ret;
    }

    return hal_gpio_write_pin(EXAMPLE_FPGA_CTRL_GPIO,
                              EXAMPLE_FPGA_CTRL_PIN,
                              HAL_GPIO_PIN_SET);
}

static error_code_t example_hal_ost_gpio_init(void)
{
    hal_gpio_init_t gpio_init;
    error_code_t ret;

    ret = example_fpga_ctrl_gpio();
    if (ret != IM_OK) {
        return example_hal_ost_check_ret(ret, "fpga_ctrl_gpio_init");
    }

    hal_gpio_struct_init(&gpio_init);
    gpio_init.gpiox = EXAMPLE_OST_GPIO;
    gpio_init.pin_mask = EXAMPLE_OST_GPIO_PIN;
    gpio_init.mode = HAL_GPIO_FUNCTION_OUTPUT_LOW;
    gpio_init.pull = HAL_GPIO_PULL_NONE;
    gpio_init.speed = HAL_GPIO_SPEED_LOW;
    gpio_init.drive_strength = HAL_GPIO_DRIVE_STRENGTH_10MA;
    gpio_init.schmitt = false;

    return example_hal_ost_check_ret(hal_gpio_init(&gpio_init), "gpio_init");
}

static void example_hal_ost_full_callback(hal_ost_handle_t *host,
                                          uint32_t event_mask)
{
    (void)host;

    if ((event_mask & HAL_OST_INTERRUPT_MASK) == 0U) {
        return;
    }

    (void)hal_gpio_toggle_pin(EXAMPLE_OST_GPIO, EXAMPLE_OST_GPIO_PIN);
}

static void example_hal_ost_irq_handler(uint32_t irq_id, void *arg)
{
    (void)irq_id;

    hal_ost_irq_handler((hal_ost_handle_t *)arg);
}

static error_code_t example_hal_ost_irq_init(hal_ost_handle_t *host)
{
    error_code_t ret;

    ret = sys_irq_request(IRQ_TCU_OST,
                         example_hal_ost_irq_handler,
                         "tcu_ost",
                         host);
    if (ret != IM_OK) {
        return example_hal_ost_check_ret(ret, "irq_request");
    }

    ret = sys_irq_enable(IRQ_TCU_OST);
    if (ret != IM_OK) {
        (void)sys_irq_release(IRQ_TCU_OST);
        return example_hal_ost_check_ret(ret, "irq_enable");
    }

    ret = im_cpu_irq_enable_mexternal();
    if (ret != IM_OK) {
        (void)sys_irq_disable(IRQ_TCU_OST);
        (void)sys_irq_release(IRQ_TCU_OST);
        return example_hal_ost_check_ret(ret, "cpu_irq_enable_mexternal");
    }

    return IM_OK;
}

static error_code_t example_hal_ost_config(hal_ost_handle_t *host)
{
    hal_ost_config_t config;
    error_code_t ret;

    ret = hal_ost_config_default(&config);
    if (ret != IM_OK) {
        return example_hal_ost_check_ret(ret, "config_default");
    }

    config.full_value = EXAMPLE_OST_FULL_VALUE;
    config.count_value = EXAMPLE_OST_COUNT_VALUE;
    config.clock_source = (uint8_t)HAL_OST_CLOCK_SOURCE_EXT;
    config.prescaler = (uint8_t)HAL_OST_PRESCALER_1;
    config.shutdown_mode = (uint8_t)HAL_OST_SHUTDOWN_SLOW_DOWN;
    config.count_mode = (uint8_t)HAL_OST_COUNT_MODE_COUNT_TO_PERIOD;

    ret = hal_ost_config(host, &config);
    return example_hal_ost_check_ret(ret, "config");
}

error_code_t example_hal_ost_run(void)
{
    error_code_t ret;
    uint32_t full_value;
    uint32_t count_value;

    ret = example_hal_ost_gpio_init();
    if (ret != IM_OK) {
        return ret;
    }
    sys_time_delay_ms(100U);

    ret = hal_cpm_clk_enable(HAL_CPM_ID_GATE_OST);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_ost_handle_init(&s_example_ost_handle, OST);
    if (ret != IM_OK) {
        return example_hal_ost_check_ret(ret, "handle_init");
    }

    ret = hal_ost_init(&s_example_ost_handle);
    if (ret != IM_OK) {
        return example_hal_ost_check_ret(ret, "init");
    }

    ret = example_hal_ost_config(&s_example_ost_handle);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_ost_callback_register(&s_example_ost_handle,
                                    example_hal_ost_full_callback,
                                    NULL);
    if (ret != IM_OK) {
        return example_hal_ost_check_ret(ret, "callback_register");
    }

    ret = example_hal_ost_irq_init(&s_example_ost_handle);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_ost_full_value_get(&s_example_ost_handle, &full_value);
    if (ret != IM_OK) {
        return example_hal_ost_check_ret(ret, "full_value_get");
    }

    ret = hal_ost_count_get(&s_example_ost_handle, &count_value);
    if (ret != IM_OK) {
        return example_hal_ost_check_ret(ret, "count_get");
    }

    IM_LOGI("HAL OST example begin");
    IM_LOGI("OST clock=EXTAL clock_hz=%lu period_us=%lu prescaler=1",
            (unsigned long)EXTAL_CLOCK_HZ,
            (unsigned long)EXAMPLE_OST_PERIOD_US);
    IM_LOGI("OST full=%lu count=%lu gpio=PB16 irq=%u",
            (unsigned long)full_value,
            (unsigned long)count_value,
            (unsigned int)IRQ_TCU_OST);

    ret = hal_ost_start_it(&s_example_ost_handle);
    if (ret != IM_OK) {
        return example_hal_ost_check_ret(ret, "start_it");
    }

    for (;;) {
    }

    return IM_OK;
}
