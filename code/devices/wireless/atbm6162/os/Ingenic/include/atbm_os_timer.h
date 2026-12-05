/**
 * @file atbm_os_timer.h
 * @brief ATBM OS timer abstraction — mapped to proj im_hrtimer.
 */
#ifndef ATBM_OS_TIMER_H
#define ATBM_OS_TIMER_H

#include "atbm_type.h"
#include "drivers/imsis/im_hrtimer.h"

typedef atbm_void (*TIMER_CALLBACK)(atbm_void *CallRef);

typedef struct {
    os_hrtimer_t            ostimer;
    TIMER_CALLBACK          callback;
    void                   *arg;
    atbm_int8               bTimerStart;
    atbm_uint32             expireTime;
} OS_TIMER;

int         atbm_InitTimer(OS_TIMER *pTimer, TIMER_CALLBACK pCallback,
                           atbm_void *CallRef);
int         atbm_StartTimer(OS_TIMER *pTimer, atbm_uint32 Interval /* ms */);
void        atbm_CancelTimer(OS_TIMER *pTimer);
void        atbm_FreeTimer(OS_TIMER *pTimer);
atbm_uint32 atbm_GetOsTime(atbm_void);
ATBM_BOOL   atbm_TimeAfter(atbm_uint32 a, atbm_uint32 b);
atbm_uint64 atbm_GetOsTimeMs(void);
atbm_void   atbm_SleepMs(atbm_uint32 ms);
atbm_uint32 atbm_TimerGetExpiry(OS_TIMER *pTimer);
atbm_uint32 atbm_TimerTickGet(atbm_void);
atbm_uint32 atbm_TimerMsToTick(atbm_uint32 ms);
atbm_uint32 atbm_TimerTickToMs(atbm_uint32 tick);
atbm_void   atbm_wifi_ticks_timer_init(atbm_void);
atbm_uint8  atbm_TimerIsActive(OS_TIMER *pTimer);

#define atbm_mdelay  atbm_SleepMs

#endif /* ATBM_OS_TIMER_H */
