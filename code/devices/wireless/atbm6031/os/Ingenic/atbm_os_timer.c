/**
 * @file atbm_os_timer.c
 * @brief ATBM timer API — adapted for proj im_hrtimer.
 *
 * Time base: systick_get_time_ms() — hardware CLINT mtime monotonic counter,
 * same as the old platform port.  Tick based helpers use the FreeRTOS tick
 * (xTaskGetTickCount()/portTICK_PERIOD_MS), also matching the old platform.
 */
#include "atbm_os_timer.h"
#include "atbm_os_debug.h"
#include "os/thread.h"          /* os_msleep */
#include "atbm_type.h"
#include "systick.h"     /* systick_get_time_ms */
#include "FreeRTOS.h"
#include "task.h"        /* xTaskGetTickCount */

/*
 * The proj hrtimer callback receives an os_hrtimer_t pointer.  Use
 * container_of to recover the enclosing OS_TIMER.
 */
#ifndef atbm_container_of
#define atbm_container_of(ptr, type, member) \
    ((type *)((char *)(ptr) - (unsigned long)(&((type *)0)->member)))
#endif

static void TimerCallback_handle(os_hrtimer_t *os_timer)
{
    OS_TIMER *ptimer;

    ptimer = atbm_container_of(os_timer, OS_TIMER, ostimer);
    if (ptimer->callback != NULL) {
        ptimer->callback(ptimer->arg);
    }
}

int atbm_InitTimer(OS_TIMER *pTimer, TIMER_CALLBACK pCallback, void *CallRef)
{
    pTimer->callback    = pCallback;
    pTimer->arg         = CallRef;
    pTimer->bTimerStart = 0;
    pTimer->expireTime  = 0;

    return (int)os_hrtimer_init(&pTimer->ostimer, TimerCallback_handle);
}

int atbm_StartTimer(OS_TIMER *pTimer, atbm_uint32 Interval)
{
    if (pTimer->bTimerStart == 1) {
        os_hrtimer_try_to_cancel(&pTimer->ostimer);
    }

    Interval = Interval ? Interval : 1;
    pTimer->expireTime = (atbm_uint32)systick_get_time_ms() + Interval;

    if (os_hrtimer_start(&pTimer->ostimer, (uint64_t)Interval * 1000U) != 0) {
        iot_printf("atbm_StartTimer fail\n");
        return -1;
    }

    pTimer->bTimerStart = 1;
    return 0;
}

int atbm_CancelTimer(OS_TIMER *pTimer)
{
    pTimer->bTimerStart = 0;
    if (os_hrtimer_try_to_cancel(&pTimer->ostimer) != 0) {
        iot_printf("atbm_CancelTimer fail\n");
        return -1;
    }
    return 0;
}

void atbm_FreeTimer(OS_TIMER *pTimer)
{
    pTimer->bTimerStart = 0;
    os_hrtimer_cancel(&pTimer->ostimer);
}

/*
 * Time functions — backed by the hardware CLINT mtime monotonic counter.
 *
 * On rv32, a 64-bit load from mtime is two 32-bit loads and may tear if the
 * counter rolls over the low 32 bits during the read.  This is a pre-existing
 * hardware limitation also present in the old platform; the systick driver
 * does not currently provide an atomic read wrapper.
 */

atbm_uint64 atbm_GetOsTimeMs(void)
{
    return systick_get_time_ms();
}

atbm_uint64 atbm_GetOsTimeUs(void)
{
    return systick_get_time_us();
}

atbm_uint32 atbm_GetOsTime(void)
{
    return (atbm_uint32)systick_get_time_ms();
}

atbm_uint32 atbm_TimerTickGet(atbm_void)
{
    return (atbm_uint32)xTaskGetTickCount();
}

atbm_uint32 atbm_TimerMsToTick(atbm_uint32 ms)
{
    return ms / portTICK_PERIOD_MS;
}

atbm_uint32 atbm_TimerTickToMs(atbm_uint32 tick)
{
    return tick * portTICK_PERIOD_MS;
}

ATBM_BOOL atbm_TimeAfter(atbm_uint32 tickMs, atbm_uint32 intvMs)
{
    atbm_uint32 current_time = (atbm_uint32)systick_get_time_ms();
    return ((((long)(tickMs + intvMs - current_time)) >= 0) &&
            (current_time >= tickMs));
}

atbm_void atbm_wifi_ticks_timer_init(atbm_void)
{
}

atbm_uint8 atbm_TimerIsActive(OS_TIMER *pTimer)
{
    return (atbm_uint8)(pTimer->bTimerStart ? 1 : 0);
}

atbm_uint32 atbm_TimerGetExpiry(OS_TIMER *pTimer)
{
    if (atbm_TimerIsActive(pTimer)) {
        return atbm_TimerMsToTick(pTimer->expireTime);
    }
    return 0;
}

atbm_void atbm_SleepMs(atbm_uint32 ms)
{
    os_msleep(ms);
}
