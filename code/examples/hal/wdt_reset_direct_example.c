#include <stdint.h>

#include "hal_cpm.h"
#include "hal_wdt.h"
#include "im_error.h"
#include "im_log.h"
#include "im_time.h"

/*
 * HAL WDT direct reset example.
 *
 * Board prerequisites before running this example:
 * - Initialize the CPM HAL before calling this example.
 * - Enable CONFIG_DRIVER_WDT and CONFIG_DRIVER_CPM before building.
 * - Ensure the SDK systick/timebase backend has been initialized before calling
 *   this example, because sys_time_delay_ms() is used for the feed interval.
 *
 * Select the WDT domain with EXAMPLE_WDT_USE_LP. The selected WDT is configured
 * to direct reset mode without enabling the WDT interrupt. It feeds the WDT
 * every 500 ms for 10 times, then stops feeding and waits for the timeout reset.
 *
 * The WDT RTC clock rate is read from CPM RTCLK at runtime.
 */

/* 0: high-performance domain WDT, 1: low-power domain WDT. */
#ifndef EXAMPLE_WDT_USE_LP
#define EXAMPLE_WDT_USE_LP               (0U)
#endif

#if EXAMPLE_WDT_USE_LP
#define EXAMPLE_WDT_INSTANCE             LP_WDT
#define EXAMPLE_WDT_DOMAIN_NAME          "LP"
#else
#define EXAMPLE_WDT_INSTANCE             HP_WDT
#define EXAMPLE_WDT_DOMAIN_NAME          "HP"
#endif

#define EXAMPLE_WDT_TIMEOUT_MS           (1000U)
#define EXAMPLE_WDT_FEED_INTERVAL_MS     (500U)
#define EXAMPLE_WDT_FEED_COUNT           (10U)
#define EXAMPLE_WDT_PRESCALER            ((uint8_t)HAL_WDT_PRESCALER_1024)

static error_code_t example_wdt_check_ret(error_code_t ret, const char *step)
{
    if (ret != IM_OK) {
        IM_LOGE("HAL WDT direct reset example: %s failed, ret=%d", step, (int)ret);
    }

    return ret;
}

static error_code_t example_wdt_config(hal_wdt_handle_t *hwdt,
                                       uint32_t clock_hz)
{
    hal_wdt_config_t config;
    error_code_t ret;

    ret = hal_wdt_config_default(&config);
    if (ret != IM_OK) {
        return example_wdt_check_ret(ret, "config_default");
    }

    config.timeout_ms = EXAMPLE_WDT_TIMEOUT_MS;
    config.clock_hz = clock_hz;
    config.prescaler = EXAMPLE_WDT_PRESCALER;
    config.auto_prescaler = false;
    config.reset_mode = (uint8_t)HAL_WDT_RESET_DIRECT;

    ret = hal_wdt_config(hwdt, &config);
    return example_wdt_check_ret(ret, "config");
}

error_code_t example_wdt_reset_direct_run(void)
{
    hal_wdt_handle_t hwdt;
    uint32_t clock_hz;
    uint32_t full_value;
    uint32_t feed_index;
    error_code_t ret;

    ret = hal_cpm_clk_enable(HAL_CPM_ID_GATE_WDT);
    if (ret != IM_OK) {
        return example_wdt_check_ret(ret, "clk_enable");
    }

    ret = hal_cpm_clk_get_rate_hz(HAL_CPM_ID_CLK_RTCLK, &clock_hz);
    if (ret != IM_OK) {
        return example_wdt_check_ret(ret, "clk_get_rate");
    }
    ret = hal_wdt_handle_init(&hwdt, EXAMPLE_WDT_INSTANCE);
    if (ret != IM_OK) {
        return example_wdt_check_ret(ret, "handle_init");
    }

    ret = hal_wdt_init(&hwdt);
    if (ret != IM_OK) {
        return example_wdt_check_ret(ret, "init");
    }

    ret = example_wdt_config(&hwdt, clock_hz);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_wdt_full_value_get(&hwdt, &full_value);
    if (ret != IM_OK) {
        return example_wdt_check_ret(ret, "full_value_get");
    }

    IM_LOGI("HAL %s WDT direct reset example begin", EXAMPLE_WDT_DOMAIN_NAME);
    IM_LOGI("%s WDT clock=%luHz timeout=%lums feed_interval=%lums feed_count=%lu full=%lu",
            EXAMPLE_WDT_DOMAIN_NAME,
            (unsigned long)clock_hz,
            (unsigned long)EXAMPLE_WDT_TIMEOUT_MS,
            (unsigned long)EXAMPLE_WDT_FEED_INTERVAL_MS,
            (unsigned long)EXAMPLE_WDT_FEED_COUNT,
            (unsigned long)full_value);

    ret = hal_wdt_start(&hwdt);
    if (ret != IM_OK) {
        return example_wdt_check_ret(ret, "start");
    }

    for (feed_index = 0U; feed_index < EXAMPLE_WDT_FEED_COUNT; feed_index++) {
        sys_time_delay_ms(EXAMPLE_WDT_FEED_INTERVAL_MS);

        ret = hal_wdt_feed(&hwdt);
        if (ret != IM_OK) {
            return example_wdt_check_ret(ret, "feed");
        }

        IM_LOGI("%s WDT feed %lu/%lu",
                EXAMPLE_WDT_DOMAIN_NAME,
                (unsigned long)(feed_index + 1U),
                (unsigned long)EXAMPLE_WDT_FEED_COUNT);
    }

    IM_LOGI("%s WDT feed stopped, waiting for direct reset",
            EXAMPLE_WDT_DOMAIN_NAME);

    for (;;) {
        sys_time_delay_ms(EXAMPLE_WDT_TIMEOUT_MS);
    }

    return IM_OK;
}
