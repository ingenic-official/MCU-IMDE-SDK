/**
 * @file smart_track_led.c
 * @brief Gimbal front-panel LED indication for the smart-track application.
 */
#include "im_config.h"
#include "smart_track_led.h"

#include <stdbool.h>

#if defined(CONFIG_SMART_TRACK_BATTERY)
#include "smart_track_battery.h"
#endif
#include "board_led.h"
#if defined(CONFIG_SMART_TRACK_POWER)
#include "smart_track_product.h"
#else
#include "smart_track_motor.h"
#endif

#include "im_log.h"
#include "os/thread.h"

#define LED_TICK_MS        25U
#define LED_SLOW_ON_MS     500U
#define LED_SLOW_OFF_MS    500U
#define LED_FAST_ON_MS     125U
#define LED_FAST_OFF_MS    125U
#define LED_THREAD_STACK   2048U
#define LED_STOP_WAIT_MS   1000U

/* Convert each blink cycle and its on-time from milliseconds to thread ticks. */
#define LED_SLOW_TICKS     ((LED_SLOW_ON_MS + LED_SLOW_OFF_MS) / LED_TICK_MS)
#define LED_SLOW_ON_TICKS  (LED_SLOW_ON_MS / LED_TICK_MS)
#define LED_FAST_TICKS     ((LED_FAST_ON_MS + LED_FAST_OFF_MS) / LED_TICK_MS)
#define LED_FAST_ON_TICKS  (LED_FAST_ON_MS / LED_TICK_MS)

static thread_ptr_t s_thread;
static volatile bool s_running;

/* Cached output state so a GPIO is written only when the pattern changes. */
static bool s_green_on;
static bool s_red_on;

static void led_output(board_led_t led, bool on, bool *cached)
{
    if (*cached == on) {
        return;
    }
    if (board_led_set(led, on) == IM_OK) {
        *cached = on;
    }
}

static void smart_track_led_thread(void *arg)
{
    uint32_t tick = 0U;

    (void)arg;

    while (s_running) {
        bool critical = false;
        bool low = false;
#if defined(CONFIG_SMART_TRACK_POWER)
        const bool is_tracking = smart_track_product_is_locked();
#else
        const bool is_tracking = jz_smart_track_motor_get_track_id() > 0 &&
                                 jz_smart_track_motor_get_lost_cnt() == 0;
#endif
        bool green;
        bool red;

#if defined(CONFIG_SMART_TRACK_BATTERY)
        critical = smart_track_battery_is_critical();
        low = smart_track_battery_is_low();
#endif

        if (critical) {
            green = false;
            red = true;
        } else if (low) {
            green = false;
            red = (tick % LED_FAST_TICKS) < LED_FAST_ON_TICKS;
        } else {
            red = false;
            green = is_tracking ||
                    ((tick % LED_SLOW_TICKS) < LED_SLOW_ON_TICKS);
        }

        led_output(BOARD_LED_FACE_CHECK, green, &s_green_on);
        led_output(BOARD_LED_BAT_UV, red, &s_red_on);

        tick++;
        os_msleep(LED_TICK_MS);
    }

    led_output(BOARD_LED_FACE_CHECK, false, &s_green_on);
    led_output(BOARD_LED_BAT_UV, false, &s_red_on);

    s_thread = NULL;
    os_thread_delete(NULL);
}

error_code_t smart_track_led_start(void)
{
    if (s_thread != NULL) {
        return IM_OK;
    }

    s_running = true;
    s_thread = os_thread_create("st_led", LED_THREAD_STACK,
                                smart_track_led_thread, NULL);
    if (s_thread == NULL) {
        s_running = false;
        IM_LOGE("smart_track_led: thread create failed");
        return IM_ERR_NO_MEMORY;
    }
    os_thread_set_priority(s_thread, OS_priority_low);

    return IM_OK;
}

void smart_track_led_stop(void)
{
    uint32_t waited = 0U;

    if (s_thread == NULL) {
        return;
    }

    s_running = false;
    while ((s_thread != NULL) && (waited < LED_STOP_WAIT_MS)) {
        os_msleep(10U);
        waited += 10U;
    }
    if (s_thread != NULL) {
        os_thread_delete(s_thread);
        s_thread = NULL;
    }

    led_output(BOARD_LED_FACE_CHECK, false, &s_green_on);
    led_output(BOARD_LED_BAT_UV, false, &s_red_on);
}
