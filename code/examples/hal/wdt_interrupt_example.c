#include <stdbool.h>
#include <stdint.h>

#include "hal_cpm.h"
#include "hal_wdt.h"
#include "im_error.h"
#include "im_irq.h"
#include "im_log.h"
#include "im_time.h"

/*
 * HAL HP WDT interrupt example.
 *
 * Board prerequisites before running this example:
 * - Initialize the SDK IRQ framework before calling this example.
 * - Initialize the CPM HAL before calling this example.
 * - Ensure the SDK systick/timebase backend has been initialized before calling
 *   this example, because sys_time_delay_ms() is used for the feed interval.
 * - Enable CONFIG_DRIVER_WDT, CONFIG_DRIVER_CPM, and CONFIG_DRIVER_PLIC before
 *   building this example.
 *
 * This example configures HP WDT in interrupt-then-reset mode. It feeds the WDT
 * every 500 ms for 10 times, then stops feeding. The WDT FULL event raises
 * IRQ_TCU_WDT first; after the HAL IRQ handler clears FULL, the hardware reset
 * flow is expected to follow.
 *
 * The WDT RTC clock rate is read from CPM RTCLK at runtime.
 */

#define EXAMPLE_WDT_IRQ_ID               ((uint32_t)IRQ_TCU_WDT)
#define EXAMPLE_WDT_TIMEOUT_MS           (1000U)
#define EXAMPLE_WDT_FEED_INTERVAL_MS     (500U)
#define EXAMPLE_WDT_FEED_COUNT           (10U)
#define EXAMPLE_WDT_PRESCALER            ((uint8_t)HAL_WDT_PRESCALER_1024)

static hal_wdt_handle_t s_example_wdt_handle;
static volatile bool s_example_wdt_timeout_irq_seen;

static error_code_t example_wdt_interrupt_check_ret(error_code_t ret,
                                                    const char *step)
{
    if (ret != IM_OK) {
        IM_LOGE("HAL HP WDT interrupt example: %s failed, ret=%d",
                step,
                (int)ret);
    }

    return ret;
}

static void example_wdt_timeout_callback(hal_wdt_handle_t *hwdt,
                                         uint32_t event_mask)
{
    (void)hwdt;
    IM_LOGI("example_wdt_timeout_callback");
    if ((event_mask & HAL_WDT_INTERRUPT_MASK) == 0U) {
        return;
    }

    s_example_wdt_timeout_irq_seen = true;
}

static void example_wdt_irq_handler(uint32_t irq_id, void *arg)
{
    (void)irq_id;

    hal_wdt_irq_handler((hal_wdt_handle_t *)arg);
}

static error_code_t example_wdt_irq_init(hal_wdt_handle_t *hwdt)
{
    error_code_t ret;

    ret = sys_irq_request(EXAMPLE_WDT_IRQ_ID,
                         example_wdt_irq_handler,
                         "tcu_wdt",
                         hwdt);
    if (ret != IM_OK) {
        return example_wdt_interrupt_check_ret(ret, "irq_request");
    }

    ret = sys_irq_enable(EXAMPLE_WDT_IRQ_ID);
    if (ret != IM_OK) {
        (void)sys_irq_release(EXAMPLE_WDT_IRQ_ID);
        return example_wdt_interrupt_check_ret(ret, "irq_enable");
    }

    ret = im_cpu_irq_enable_mexternal();
    if (ret != IM_OK) {
        (void)sys_irq_disable(EXAMPLE_WDT_IRQ_ID);
        (void)sys_irq_release(EXAMPLE_WDT_IRQ_ID);
        return example_wdt_interrupt_check_ret(ret,
                                               "cpu_irq_enable_mexternal");
    }

    return IM_OK;
}

static error_code_t example_wdt_interrupt_config(hal_wdt_handle_t *hwdt,
                                                 uint32_t clock_hz)
{
    hal_wdt_config_t config;
    error_code_t ret;

    ret = hal_wdt_config_default(&config);
    if (ret != IM_OK) {
        return example_wdt_interrupt_check_ret(ret, "config_default");
    }

    config.timeout_ms = EXAMPLE_WDT_TIMEOUT_MS;
    config.clock_hz = clock_hz;
    config.prescaler = EXAMPLE_WDT_PRESCALER;
    config.auto_prescaler = false;
    config.reset_mode = (uint8_t)HAL_WDT_RESET_IRQ;

    ret = hal_wdt_config(hwdt, &config);
    return example_wdt_interrupt_check_ret(ret, "config");
}

error_code_t example_wdt_interrupt_run(void)
{
    uint32_t clock_hz;
    uint32_t full_value;
    uint32_t feed_index;
    error_code_t ret;

    s_example_wdt_timeout_irq_seen = false;

    ret = hal_cpm_clk_enable(HAL_CPM_ID_GATE_WDT);
    if (ret != IM_OK) {
        return example_wdt_interrupt_check_ret(ret, "clk_enable");
    }

    ret = hal_cpm_clk_get_rate_hz(HAL_CPM_ID_CLK_RTCLK, &clock_hz);
    if (ret != IM_OK) {
        return example_wdt_interrupt_check_ret(ret, "clk_get_rate");
    }
    ret = hal_wdt_handle_init(&s_example_wdt_handle, HP_WDT);
    if (ret != IM_OK) {
        return example_wdt_interrupt_check_ret(ret, "handle_init");
    }

    ret = hal_wdt_init(&s_example_wdt_handle);
    if (ret != IM_OK) {
        return example_wdt_interrupt_check_ret(ret, "init");
    }

    ret = example_wdt_interrupt_config(&s_example_wdt_handle, clock_hz);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_wdt_callback_register(&s_example_wdt_handle,
                                    example_wdt_timeout_callback,
                                    NULL);
    if (ret != IM_OK) {
        return example_wdt_interrupt_check_ret(ret, "callback_register");
    }

    ret = example_wdt_irq_init(&s_example_wdt_handle);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_wdt_full_value_get(&s_example_wdt_handle, &full_value);
    if (ret != IM_OK) {
        return example_wdt_interrupt_check_ret(ret, "full_value_get");
    }

    IM_LOGI("HAL HP WDT interrupt example begin");
    IM_LOGI("HP WDT clock=%luHz timeout=%lums feed_interval=%lums feed_count=%lu full=%lu irq=%u",
            (unsigned long)clock_hz,
            (unsigned long)EXAMPLE_WDT_TIMEOUT_MS,
            (unsigned long)EXAMPLE_WDT_FEED_INTERVAL_MS,
            (unsigned long)EXAMPLE_WDT_FEED_COUNT,
            (unsigned long)full_value,
            (unsigned int)EXAMPLE_WDT_IRQ_ID);

    ret = hal_wdt_start_it(&s_example_wdt_handle);
    if (ret != IM_OK) {
        return example_wdt_interrupt_check_ret(ret, "start_it");
    }

    for (feed_index = 0U; feed_index < EXAMPLE_WDT_FEED_COUNT; feed_index++) {
        sys_time_delay_ms(EXAMPLE_WDT_FEED_INTERVAL_MS);

        ret = hal_wdt_feed(&s_example_wdt_handle);
        if (ret != IM_OK) {
            return example_wdt_interrupt_check_ret(ret, "feed");
        }

        IM_LOGI("HP WDT feed %lu/%lu",
                (unsigned long)(feed_index + 1U),
                (unsigned long)EXAMPLE_WDT_FEED_COUNT);
    }

    IM_LOGI("HP WDT feed stopped, waiting for timeout interrupt");

    while (!s_example_wdt_timeout_irq_seen) {
    }

    IM_LOGI("HP WDT timeout interrupt callback observed, reset should follow");

    for (;;) {
    }

    return IM_OK;
}
