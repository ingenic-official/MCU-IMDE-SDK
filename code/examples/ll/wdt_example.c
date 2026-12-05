#include <stdint.h>

#include "hal_cpm.h"
#include "im_error.h"
#include "im_log.h"
#include "im_time.h"
#include "ll_wdt.h"

/*
 * LL WDT direct reset example.
 *
 * Board prerequisites before running this example:
 * - Initialize the CPM HAL before calling this example.
 * - Enable CONFIG_DRIVER_WDT and CONFIG_DRIVER_CPM before building.
 * - Ensure the SDK systick/timebase backend has been initialized before calling
 *   this example, because sys_time_delay_ms() is used for the feed interval.
 *
 * Select the WDT domain with EXAMPLE_WDT_USE_LP. Both instances are configured
 * to direct reset mode without enabling the WDT interrupt. The example feeds
 * the selected WDT every 500 ms for 10 times, then stops feeding and waits for
 * the WDT timeout reset.
 *
 * The WDT RTC clock rate is read from CPM RTCLK at runtime.
 */

/* 0: high-performance domain WDT, 1: low-power domain WDT. */
#ifndef EXAMPLE_WDT_USE_LP
#define EXAMPLE_WDT_USE_LP                 (1U)
#endif

#if EXAMPLE_WDT_USE_LP
#define EXAMPLE_WDT_INSTANCE               LP_WDT
#define EXAMPLE_WDT_DOMAIN_NAME            "LP_WDT"
#else
#define EXAMPLE_WDT_INSTANCE               HP_WDT
#define EXAMPLE_WDT_DOMAIN_NAME            "HP_WDT"
#endif

#define EXAMPLE_WDT_TIMEOUT_MS              (1000U)
#define EXAMPLE_WDT_FEED_INTERVAL_MS        (500U)
#define EXAMPLE_WDT_FEED_COUNT              (10U)
#define EXAMPLE_WDT_PRESCALER               WDT_PRESCALER_DIV_1024
#define EXAMPLE_WDT_PRESCALER_DIVIDER       (1024U)

static void example_wdt_feed(wdt_regs_t *wdtx)
{
    ll_wdt_counter_clear(wdtx);
}

static void example_wdt_config(wdt_regs_t *wdtx, uint32_t full_value)
{
    ll_wdt_counter_disable(wdtx);
    ll_wdt_clock_enable(wdtx);

    ll_wdt_interrupt_disable(wdtx);
    ll_wdt_interrupt_status_clear(wdtx);

    ll_wdt_full_set(wdtx, full_value);
    ll_wdt_prescaler_set(wdtx, EXAMPLE_WDT_PRESCALER);
    ll_wdt_rtc_clock_enable(wdtx);
    ll_wdt_reset_mode_set(wdtx, WDT_RESET_DIRECT);

    example_wdt_feed(wdtx);
}

error_code_t example_wdt_run(void)
{
    wdt_regs_t *wdtx = EXAMPLE_WDT_INSTANCE;
    uint32_t clock_hz;
    uint32_t full_value;
    uint32_t feed_index;
    uint64_t denominator;
    error_code_t ret;

    if (!ll_wdt_is_instance(wdtx)) {
        return IM_ERR_INVALID_PARAM;
    }

    ret = hal_cpm_clk_enable(HAL_CPM_ID_GATE_WDT);
    if (ret != IM_OK) {
        IM_LOGE("WDT clock gate enable failed, ret=%d", (int)ret);
        return ret;
    }

    ret = hal_cpm_clk_get_rate_hz(HAL_CPM_ID_CLK_RTCLK, &clock_hz);
    if (ret != IM_OK) {
        IM_LOGE("WDT RTCLK rate query failed, ret=%d", (int)ret);
        return ret;
    }
    denominator = (uint64_t)EXAMPLE_WDT_PRESCALER_DIVIDER * 1000ULL;
    full_value = (uint32_t)(((uint64_t)clock_hz * EXAMPLE_WDT_TIMEOUT_MS +
                             denominator - 1ULL) / denominator);
    if ((full_value == 0U) || (full_value > WDT_COUNTER_MAX)) {
        IM_LOGE("WDT FULL value out of range: %lu", (unsigned long)full_value);
        return IM_ERR_INVALID_PARAM;
    }

    IM_LOGI("LL %s WDT direct reset example begin", EXAMPLE_WDT_DOMAIN_NAME);
    IM_LOGI("%s WDT clock=%luHz timeout=%lums feed_interval=%lums feed_count=%lu full=%lu",
            EXAMPLE_WDT_DOMAIN_NAME,
            (unsigned long)clock_hz,
            (unsigned long)EXAMPLE_WDT_TIMEOUT_MS,
            (unsigned long)EXAMPLE_WDT_FEED_INTERVAL_MS,
            (unsigned long)EXAMPLE_WDT_FEED_COUNT,
            (unsigned long)full_value);

    example_wdt_config(wdtx, full_value);
    ll_wdt_counter_enable(wdtx);

    for (feed_index = 0U; feed_index < EXAMPLE_WDT_FEED_COUNT; feed_index++) {
        sys_time_delay_ms(EXAMPLE_WDT_FEED_INTERVAL_MS);
        example_wdt_feed(wdtx);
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
