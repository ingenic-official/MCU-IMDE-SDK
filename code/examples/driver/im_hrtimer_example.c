#include <stdint.h>

#include "im_hrtimer.h"
#include "im_log.h"
#include "im_time.h"

/*
 * IMSIS hrtimer example.
 *
 * Board prerequisites before running this example:
 * - Initialize the SDK systick time base.
 * - Call os_hrtimer_core_init() during early driver initialization.
 * - Run from thread context, not interrupt context.
 *
 * This example starts two one-shot timers and one self-restarting periodic
 * timer. The first one-shot callback cancels the second timer, while the
 * periodic timer demonstrates callback-side restart handling.
 */

#define EXAMPLE_IM_HRTIMER_TIMER1_DELAY_US    (1500ULL * 1000ULL)
#define EXAMPLE_IM_HRTIMER_TIMER2_DELAY_US    (4000ULL * 1000ULL)
#define EXAMPLE_IM_HRTIMER_PERIODIC_DELAY_US  (5ULL * 1000ULL * 1000ULL)
#define EXAMPLE_IM_HRTIMER_WAIT_MS            (20U)
#define EXAMPLE_IM_HRTIMER_TIMEOUT_MS         (7000U)

static os_hrtimer_t s_example_timer1;
static os_hrtimer_t s_example_timer2;
static os_hrtimer_t s_example_timer3;
static volatile uint32_t s_example_timer1_fired;
static volatile uint32_t s_example_timer2_fired;
static volatile uint32_t s_example_timer3_fired;
static volatile error_code_t s_example_timer3_restart_ret;

static void example_im_hrtimer_timer1_callback(os_hrtimer_t *timer)
{
    error_code_t ret;

    (void)timer;

    s_example_timer1_fired++;
    ret = os_hrtimer_try_to_cancel(&s_example_timer2);
    if (ret != IM_OK) {
        IM_LOGE("hrtimer example: os_hrtimer_try_to_cancel failed ret=%d "
                "timer=%p",
                (int)ret,
                (void *)&s_example_timer2);
        return;
    }

    IM_LOGI("hrtimer example: timer1 fired, timer2 canceled");
}

static void example_im_hrtimer_timer2_callback(os_hrtimer_t *timer)
{
    (void)timer;

    s_example_timer2_fired++;
    IM_LOGI("hrtimer example: timer2 fired");
}

static void example_im_hrtimer_timer3_callback(os_hrtimer_t *timer)
{
    error_code_t ret;

    s_example_timer3_fired++;
    ret = os_hrtimer_restart(timer, EXAMPLE_IM_HRTIMER_PERIODIC_DELAY_US);
    if (ret != IM_OK) {
        s_example_timer3_restart_ret = ret;
        IM_LOGE("hrtimer example: os_hrtimer_restart failed ret=%d "
                "timer=%p delay_us=%llu",
                (int)ret,
                (void *)timer,
                (unsigned long long)EXAMPLE_IM_HRTIMER_PERIODIC_DELAY_US);
        return;
    }

    IM_LOGI("hrtimer example: periodic timer fired count=%lu",
            (unsigned long)s_example_timer3_fired);
}

error_code_t example_im_hrtimer_run(void)
{
    error_code_t ret;
    error_code_t cancel_ret;
    uint32_t start_ms;

    IM_LOGI("hrtimer example: begin");

    ret = os_hrtimer_init(&s_example_timer1, example_im_hrtimer_timer1_callback);
    if (ret != IM_OK) {
        IM_LOGE("hrtimer example: os_hrtimer_init failed ret=%d timer=%p",
                (int)ret,
                (void *)&s_example_timer1);
        return ret;
    }

    ret = os_hrtimer_init(&s_example_timer2, example_im_hrtimer_timer2_callback);
    if (ret != IM_OK) {
        IM_LOGE("hrtimer example: os_hrtimer_init failed ret=%d timer=%p",
                (int)ret,
                (void *)&s_example_timer2);
        return ret;
    }

    ret = os_hrtimer_init(&s_example_timer3, example_im_hrtimer_timer3_callback);
    if (ret != IM_OK) {
        IM_LOGE("hrtimer example: os_hrtimer_init failed ret=%d timer=%p",
                (int)ret,
                (void *)&s_example_timer3);
        return ret;
    }

    s_example_timer1_fired = 0U;
    s_example_timer2_fired = 0U;
    s_example_timer3_fired = 0U;
    s_example_timer3_restart_ret = IM_OK;

    ret = os_hrtimer_start(&s_example_timer1,
                           EXAMPLE_IM_HRTIMER_TIMER1_DELAY_US);
    if (ret != IM_OK) {
        IM_LOGE("hrtimer example: os_hrtimer_start failed ret=%d "
                "timer=%p delay_us=%llu",
                (int)ret,
                (void *)&s_example_timer1,
                (unsigned long long)EXAMPLE_IM_HRTIMER_TIMER1_DELAY_US);
        return ret;
    }

    ret = os_hrtimer_start(&s_example_timer2, EXAMPLE_IM_HRTIMER_TIMER2_DELAY_US);
    if (ret != IM_OK) {
        IM_LOGE("hrtimer example: os_hrtimer_start failed ret=%d "
                "timer=%p delay_us=%llu",
                (int)ret,
                (void *)&s_example_timer2,
                (unsigned long long)EXAMPLE_IM_HRTIMER_TIMER2_DELAY_US);
        cancel_ret = os_hrtimer_try_to_cancel(&s_example_timer1);
        if (cancel_ret != IM_OK) {
            IM_LOGE("hrtimer example: os_hrtimer_try_to_cancel failed ret=%d "
                    "timer=%p",
                    (int)cancel_ret,
                    (void *)&s_example_timer1);
        }
        return ret;
    }

    ret = os_hrtimer_start(&s_example_timer3,
                           EXAMPLE_IM_HRTIMER_PERIODIC_DELAY_US);
    if (ret != IM_OK) {
        IM_LOGE("hrtimer example: os_hrtimer_start failed ret=%d "
                "timer=%p delay_us=%llu",
                (int)ret,
                (void *)&s_example_timer3,
                (unsigned long long)EXAMPLE_IM_HRTIMER_PERIODIC_DELAY_US);
        cancel_ret = os_hrtimer_try_to_cancel(&s_example_timer1);
        if (cancel_ret != IM_OK) {
            IM_LOGE("hrtimer example: os_hrtimer_try_to_cancel failed ret=%d "
                    "timer=%p",
                    (int)cancel_ret,
                    (void *)&s_example_timer1);
        }

        cancel_ret = os_hrtimer_try_to_cancel(&s_example_timer2);
        if (cancel_ret != IM_OK) {
            IM_LOGE("hrtimer example: os_hrtimer_try_to_cancel failed ret=%d "
                    "timer=%p",
                    (int)cancel_ret,
                    (void *)&s_example_timer2);
        }
        return ret;
    }

    start_ms = sys_time_get_ms();
    while (s_example_timer3_fired == 0U) {
        if ((uint32_t)(sys_time_get_ms() - start_ms) > EXAMPLE_IM_HRTIMER_TIMEOUT_MS) {
            IM_LOGE("hrtimer example: wait timer failed ret=%d timeout_ms=%u",
                    (int)IM_ERR_TIMEOUT,
                    (unsigned int)EXAMPLE_IM_HRTIMER_TIMEOUT_MS);
            return IM_ERR_TIMEOUT;
        }

        sys_time_delay_ms(EXAMPLE_IM_HRTIMER_WAIT_MS);
    }

    if (s_example_timer3_restart_ret != IM_OK) {
        return s_example_timer3_restart_ret;
    }

    ret = IM_OK;

    cancel_ret = os_hrtimer_try_to_cancel(&s_example_timer1);
    if (cancel_ret != IM_OK) {
        IM_LOGE("hrtimer example: os_hrtimer_try_to_cancel failed ret=%d "
                "timer=%p",
                (int)cancel_ret,
                (void *)&s_example_timer1);
        ret = cancel_ret;
    }

    cancel_ret = os_hrtimer_try_to_cancel(&s_example_timer2);
    if (cancel_ret != IM_OK) {
        IM_LOGE("hrtimer example: os_hrtimer_try_to_cancel failed ret=%d "
                "timer=%p",
                (int)cancel_ret,
                (void *)&s_example_timer2);
        if (ret == IM_OK) {
            ret = cancel_ret;
        }
    }

    cancel_ret = os_hrtimer_try_to_cancel(&s_example_timer3);
    if (cancel_ret != IM_OK) {
        IM_LOGE("hrtimer example: os_hrtimer_try_to_cancel failed ret=%d "
                "timer=%p",
                (int)cancel_ret,
                (void *)&s_example_timer3);
        if (ret == IM_OK) {
            ret = cancel_ret;
        }
    }

    if (ret != IM_OK) {
        return ret;
    }

    IM_LOGI("hrtimer example: done timer1=%lu timer2=%lu timer3=%lu",
            (unsigned long)s_example_timer1_fired,
            (unsigned long)s_example_timer2_fired,
            (unsigned long)s_example_timer3_fired);

    return IM_OK;
}
