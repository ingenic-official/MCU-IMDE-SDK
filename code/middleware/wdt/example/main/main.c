/**
 * @file main.c
 * @brief G32S10 WDT middleware DIRECT-mode usage example.
 */
#include "im_log.h"
#include "im_time.h"
#include "im_wdt.h"

#define WDT_EXAMPLE_TIMEOUT_MS            (5000U)
#define WDT_EXAMPLE_FEED_INTERVAL_MS      (1000U)

static void wdt_example_failure_wait(void)
{
    for (;;) {
        sys_time_delay_ms(WDT_EXAMPLE_FEED_INTERVAL_MS);
    }
}

int main(void)
{
    im_wdt_config_t config;
    error_code_t status;

    status = im_wdt_config_default(&config);
    if (status != IM_OK) {
        IM_LOGE("WDT example: default config failed status=%d", (int)status);
        wdt_example_failure_wait();
    }
    config.instance = IM_WDT_INSTANCE_HP;
    config.timeout_ms = WDT_EXAMPLE_TIMEOUT_MS;
    config.reset_mode = IM_WDT_RESET_DIRECT;

    status = im_wdt_init(&config);
    if (status != IM_OK) {
        IM_LOGE("WDT example: init failed status=%d", (int)status);
        wdt_example_failure_wait();
    }

    status = im_wdt_start();
    if (status != IM_OK) {
        IM_LOGE("WDT example: start failed status=%d", (int)status);
        wdt_example_failure_wait();
    }

    IM_LOGI("WDT example: HP direct mode started, feeding every %lu ms",
            (unsigned long)WDT_EXAMPLE_FEED_INTERVAL_MS);
    for (;;) {
        sys_time_delay_ms(WDT_EXAMPLE_FEED_INTERVAL_MS);
        status = im_wdt_feed();
        if (status != IM_OK) {
            IM_LOGE("WDT example: feed failed status=%d", (int)status);
            wdt_example_failure_wait();
        }
        IM_LOGI("WDT example: HP direct feed");
    }
}
