#include <string.h>
#include "sdkconfig.h"
#include "osi/allocator.h"
#include "osi/alarm.h"
#include "osi/mutex.h"
#include "osi/thread.h"
#include "rtos_port.h"

#include "aic_log.h" /* 平台日志接口: BT 模块 DBG_BT_ERR/DBG_BT_INF */

/* The SDK FreeRTOS tick is 1 ms (CONFIG_OS_FREERTOS_TICK_HZ=1000) and
 * aicwf_rtos_timer_start converts its timeout from milliseconds to ticks.
 * osi_alarm_* arguments are milliseconds, so the ratio here is 1:1. */
#ifndef OSI_ALARM_MS_PER_TICK
#define OSI_ALARM_MS_PER_TICK 1
#endif

struct alarm_t {
	rtos_timer tmr;
	osi_alarm_callback_t cb;
	void *data;
	int armed;
	int periodic;
	uint32_t deadline_ms;
	uint32_t span_ms;
	char name[16];
};

static osi_mutex_t s_alarm_mux;
static int s_alarm_mux_ok;
static osi_thread_t *s_alarm_thread;
static const size_t s_alarm_qlen[] = { 16 };

static uint32_t ms_to_timer_ticks(period_ms_t ms)
{
	uint32_t v;

	if (ms == 0) {
		return 1;
	}
	v = (uint32_t)ms / (uint32_t)OSI_ALARM_MS_PER_TICK;
	return v ? v : 1;
}

static void alarm_lock(void)
{
	if (s_alarm_mux_ok) {
		(void)osi_mutex_lock(&s_alarm_mux, OSI_MUTEX_MAX_TIMEOUT);
	}
}

static void alarm_unlock(void)
{
	if (s_alarm_mux_ok) {
		osi_mutex_unlock(&s_alarm_mux);
	}
}

int osi_alarm_create_mux(void)
{
	if (s_alarm_mux_ok) {
		return 0;
	}
	if (osi_mutex_new(&s_alarm_mux) != 0) {
		return -1;
	}
	s_alarm_mux_ok = 1;
	return 0;
}

int osi_alarm_delete_mux(void)
{
	if (!s_alarm_mux_ok) {
		return 0;
	}
	osi_mutex_free(&s_alarm_mux);
	s_alarm_mux_ok = 0;
	return 0;
}

void osi_alarm_init(void)
{
	(void)osi_alarm_create_mux();
	if (s_alarm_thread == NULL) {
		s_alarm_thread = osi_thread_create("bt_alrm", 4096,
		                                   configMAX_PRIORITIES - 4,
		                                   OSI_THREAD_CORE_0, 1, s_alarm_qlen);
		if (s_alarm_thread == NULL) {
			DBG_BT_ERR("alarm thread fail\n");
		}
	}
}

void osi_alarm_deinit(void)
{
	if (s_alarm_thread != NULL) {
		osi_thread_free(s_alarm_thread);
		s_alarm_thread = NULL;
	}
	(void)osi_alarm_delete_mux();
}

static void osi_alarm_dispatch(void *arg)
{
	osi_alarm_t *alarm = (osi_alarm_t *)arg;
	osi_alarm_callback_t cb;
	void *data;

	alarm_lock();
	if (alarm == NULL) {
		alarm_unlock();
		return;
	}
	if (!alarm->periodic) {
		alarm->armed = 0;
	} else {
		alarm->deadline_ms = (uint32_t)aicwf_rtos_now(false) + alarm->span_ms;
	}
	cb = alarm->cb;
	data = alarm->data;
	alarm_unlock();
	if (cb != NULL) {
		cb(data);
	}
}

static void osi_alarm_fire(void *arg)
{
	if (s_alarm_thread == NULL) {
		return;
	}
	if (!osi_thread_post_from_timer(s_alarm_thread, osi_alarm_dispatch,
	                                arg, 0)) {
		DBG_BT_ERR("alarm post fail\n");
	}
}

osi_alarm_t * osi_alarm_new(const char *alarm_name, osi_alarm_callback_t callback, void *data, period_ms_t timer_expire)
{
	osi_alarm_t *alarm;

	(void)timer_expire;
	alarm = (osi_alarm_t *)osi_calloc(sizeof(*alarm));
	if (alarm == NULL) {
		return NULL;
	}
	if (alarm_name != NULL) {
		strncpy(alarm->name, alarm_name, sizeof(alarm->name) - 1);
	} else {
		strncpy(alarm->name, "btal", sizeof(alarm->name) - 1);
	}
	alarm->cb = callback;
	alarm->data = data;
	if (aicwf_rtos_timer_create(&alarm->tmr, alarm->name) != 0) {
		osi_free(alarm);
		return NULL;
	}
	return alarm;
}

void osi_alarm_free(osi_alarm_t *alarm)
{
	if (alarm == NULL) {
		return;
	}
	(void)osi_alarm_cancel(alarm);
	if (alarm->tmr != NULL) {
		aicwf_rtos_timer_delete(alarm->tmr);
		alarm->tmr = NULL;
	}
	osi_free(alarm);
}

osi_alarm_err_t osi_alarm_set(osi_alarm_t *alarm, period_ms_t timeout)
{
	uint32_t ticks;
	osi_alarm_err_t err = OSI_ALARM_ERR_FAIL;

	if (alarm == NULL || alarm->cb == NULL) {
		return OSI_ALARM_ERR_INVALID_ARG;
	}
	ticks = ms_to_timer_ticks(timeout);
	alarm_lock();
	(void)aicwf_rtos_timer_stop(alarm->tmr);
	alarm->periodic = 0;
	if (aicwf_rtos_timer_start(alarm->tmr, ticks, 0, osi_alarm_fire, alarm) == 0) {
		if (timeout > 0xffffffffull) {
			timeout = 0xffffffffull;
		}
		alarm->span_ms = (uint32_t)timeout;
		if (alarm->span_ms == 0) {
			alarm->span_ms = (uint32_t)OSI_ALARM_MS_PER_TICK;
		}
		alarm->deadline_ms = (uint32_t)aicwf_rtos_now(false) + alarm->span_ms;
		alarm->armed = 1;
		err = OSI_ALARM_ERR_PASS;
	} else {
		alarm->armed = 0;
	}
	alarm_unlock();
	return err;
}

osi_alarm_err_t osi_alarm_set_periodic(osi_alarm_t *alarm, period_ms_t period)
{
	uint32_t ticks;
	osi_alarm_err_t err = OSI_ALARM_ERR_FAIL;

	if (alarm == NULL || alarm->cb == NULL) {
		return OSI_ALARM_ERR_INVALID_ARG;
	}
	ticks = ms_to_timer_ticks(period);
	alarm_lock();
	(void)aicwf_rtos_timer_stop(alarm->tmr);
	/* Native ThreadX periodic: rescheduleTime == initialTime.
	 * ESP restarts from the callback; we do not (timer-thread delete is unsafe). */
	if (aicwf_rtos_timer_start(alarm->tmr, ticks, ticks, osi_alarm_fire, alarm) == 0) {
		if (period > 0xffffffffull) {
			period = 0xffffffffull;
		}
		alarm->span_ms = (uint32_t)period;
		if (alarm->span_ms == 0) {
			alarm->span_ms = (uint32_t)OSI_ALARM_MS_PER_TICK;
		}
		alarm->deadline_ms = (uint32_t)aicwf_rtos_now(false) + alarm->span_ms;
		alarm->periodic = 1;
		alarm->armed = 1;
		err = OSI_ALARM_ERR_PASS;
	} else {
		alarm->periodic = 0;
		alarm->armed = 0;
	}
	alarm_unlock();
	return err;
}

osi_alarm_err_t osi_alarm_cancel(osi_alarm_t *alarm)
{
	if (alarm == NULL) {
		return OSI_ALARM_ERR_INVALID_ARG;
	}
	alarm_lock();
	(void)aicwf_rtos_timer_stop(alarm->tmr);
	alarm->armed = 0;
	alarm->periodic = 0;
	alarm_unlock();
	return OSI_ALARM_ERR_PASS;
}

period_ms_t osi_alarm_get_remaining_ms(const osi_alarm_t *alarm)
{
	uint32_t now;
	uint32_t left;
	uint32_t span;
	int armed;

	if (alarm == NULL) {
		return 0;
	}
	alarm_lock();
	armed = alarm->armed;
	left = alarm->deadline_ms;
	span = alarm->span_ms;
	alarm_unlock();
	if (!armed) {
		return 0;
	}
	now = (uint32_t)aicwf_rtos_now(false);
	left -= now;
	if (span == 0 || left > span) {
		return 0;
	}
	return (period_ms_t)left;
}

uint32_t osi_time_get_os_boottime_ms(void)
{
	return (uint32_t)aicwf_rtos_now(false);
}

bool osi_alarm_is_active(osi_alarm_t *alarm)
{
	if (alarm == NULL) {
		return false;
	}
	return alarm->armed != 0;
}
