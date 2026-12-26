#include "weather_time_service.h"

#include <stdatomic.h>
#include <string.h>

#include "FreeRTOS.h"
#include "timers.h"

#include "im_config.h"
#include "im_log.h"
#include "im_net_common.h"
#include "im_time.h"
#include "os/mutex.h"
#include "os/thread.h"
#include "weather_time_provider.h"
#include "weather_time_settings.h"

#if defined(CONFIG_APPLICATION_SERVICES_WIFI)
#include "im_net_wifi_service.h"
#endif

#define WEATHER_NETWORK_SETTLE_US  (3ULL * 1000U * 1000U)
#define WEATHER_REFRESH_US         (30ULL * 60U * 1000U * 1000U)
#define WEATHER_THREAD_STACK_SIZE  (12U * 1024U)

typedef struct {
    weather_time_settings_t city;
    uint32_t fetch_result_epoch;
} weather_request_t;

typedef struct {
    weather_time_snapshot_t snapshot;
    weather_time_settings_t city;
    weather_request_t active_request;
    weather_time_changed_cb_t on_changed;
    bool last_network_ready;
    uint64_t network_ready_since_us;
    uint64_t next_fetch_at_us;
    uint32_t last_ip_event;
    /* Reject results from a previous city or network connection. */
    uint32_t fetch_result_epoch;
} weather_service_state_t;

static DEFINE_MUTEX(s_weather_lock);
static weather_service_state_t s_weather;
static StaticTimer_t s_weather_timer_storage;
static TimerHandle_t s_weather_timer;
/* RV32 supports word-sized atomic exchange without a libatomic helper. */
static atomic_uint s_schedule_waiting_for_unlock;

static void weather_schedule_event(void *arg, uint32_t value);

static bool weather_post_schedule(void)
{
    /* Use the existing timer task's queue without waiting for space. */
    return xTimerPendFunctionCall(weather_schedule_event, NULL, 0U, 0U) == pdPASS;
}

static void weather_unlock_state(void)
{
    os_mutex_unlock(&s_weather_lock);
    /* If the timer task collided with this state update, pass the event back
     * after releasing the lock. Neither task needs to poll for the lock. */
    if (atomic_exchange(&s_schedule_waiting_for_unlock, 0U) != 0U && !weather_post_schedule()) {
        IM_LOGW("weather/time: could not repost the pending refresh");
    }
}

#if defined(CONFIG_APPLICATION_SERVICES_WIFI)
static atomic_uint s_wifi_ip_events;

static void weather_wifi_result(im_net_wifi_connect_result_t result)
{
    if (result == IM_NET_WIFI_CONNECT_RESULT_GOT_IP) {
        /* Keep the generation even if the timer queue is full, so an old
         * result cannot be accepted and a later trigger can reschedule. */
        atomic_fetch_add_explicit(&s_wifi_ip_events, 1U, memory_order_relaxed);
        (void)weather_post_schedule();
    }
}
#endif

static bool is_network_ready(void)
{
    if (!im_net_lwip_is_initialized()) {
        return false;
    }
#if defined(CONFIG_APPLICATION_SERVICES_WIFI)
    return im_net_wifi_service_get_status() == IM_NET_WIFI_STATUS_AVAILABLE;
#else
    return true;
#endif
}

static bool update_network_readiness_locked(void)
{
    uint32_t ip_event = 0U;
#if defined(CONFIG_APPLICATION_SERVICES_WIFI)
    ip_event = atomic_load_explicit(&s_wifi_ip_events, memory_order_relaxed);
#endif
    const bool network_ready_now = is_network_ready();

    if (network_ready_now == s_weather.last_network_ready && ip_event == s_weather.last_ip_event) {
        return false;
    }
    /* A new GOT_IP also starts a new settle period when no one observed the
     * intervening disconnect. The result subscription does not report all link losses. */
    s_weather.last_ip_event = ip_event;
    s_weather.last_network_ready = network_ready_now;
    ++s_weather.fetch_result_epoch;
    if (network_ready_now) {
        const uint64_t now_us = sys_time_get_us();
        s_weather.network_ready_since_us = now_us;
        s_weather.next_fetch_at_us = now_us;
    }
    return true;
}

static void weather_worker(void *arg)
{
    weather_request_t request;
    weather_time_provider_result_t result = {0};
    bool request_is_current;
    bool ok = false;

    (void)arg;
    os_thread_detach(NULL);

    os_mutex_lock(&s_weather_lock);
    request = s_weather.active_request;
    weather_unlock_state();

    if (s_weather.on_changed != NULL) {
        s_weather.on_changed();
    }

    /* Posting the UI notification may have delayed the worker. Don't use the
     * provider if the network or city changed while it was waiting. */
    os_mutex_lock(&s_weather_lock);
    (void)update_network_readiness_locked();
    request_is_current = request.fetch_result_epoch == s_weather.fetch_result_epoch;
    weather_unlock_state();

    if (request_is_current) {
        ok = weather_time_provider_fetch(request.city.area_code, request.city.area_name, &result);
    }

    os_mutex_lock(&s_weather_lock);
    (void)update_network_readiness_locked();
    /* Failed or superseded requests leave the cache alone. A provider may
     * return current weather and forecasts independently. */
    if (ok && request.fetch_result_epoch == s_weather.fetch_result_epoch) {
        if (result.conditions.temperature[0] != '\0') {
            s_weather.snapshot.conditions = result.conditions;
        }
        if (result.forecast.count != 0U) {
            s_weather.snapshot.forecast = result.forecast;
        }
        if (result.hourly.count != 0U) {
            s_weather.snapshot.hourly = result.hourly;
        }
    }
    s_weather.snapshot.weather_fetch_in_progress = false;
    weather_unlock_state();

    if (s_weather.on_changed != NULL) {
        s_weather.on_changed();
    }
    if (!weather_post_schedule()) {
        IM_LOGW("weather/time: could not schedule the next refresh");
    }
}

static bool weather_start_fetch_locked(uint64_t now_us)
{
    s_weather.active_request.city = s_weather.city;
    s_weather.active_request.fetch_result_epoch = s_weather.fetch_result_epoch;
    /* Count the interval from the attempt, even if starting the worker fails. */
    s_weather.next_fetch_at_us = now_us + WEATHER_REFRESH_US;
    s_weather.snapshot.weather_fetch_in_progress = true;
    if (os_thread_create("weather_fetch", WEATHER_THREAD_STACK_SIZE, weather_worker, NULL) != NULL) {
        return true;
    }

    s_weather.snapshot.weather_fetch_in_progress = false;
    IM_LOGW("weather/time: could not start the weather query");
    return false;
}

static void weather_arm_timer(TickType_t ticks)
{
    if (xTimerChangePeriod(s_weather_timer, ticks, 0U) != pdPASS) {
        IM_LOGW("weather/time: could not arm the refresh timer");
    }
}

/* Schedule only on the shared timer task, never on the Wi-Fi service thread. */
static void weather_run_schedule(void)
{
    uint64_t deadline_us;

    /* Set the handoff before trying the mutex so a concurrent unlock cannot
     * miss a deferred event. Only the timer task runs this scheduler. */
    atomic_store(&s_schedule_waiting_for_unlock, 1U);
    if (!os_mutex_try_lock(&s_weather_lock)) {
        return;
    }
    atomic_store(&s_schedule_waiting_for_unlock, 0U);

    (void)update_network_readiness_locked();
    if (s_weather.city.area_code == 0U || !s_weather.last_network_ready ||
        s_weather.snapshot.weather_fetch_in_progress) {
        if (xTimerStop(s_weather_timer, 0U) != pdPASS) {
            IM_LOGW("weather/time: could not stop the refresh timer");
        }
        os_mutex_unlock(&s_weather_lock);
        return;
    }

    const uint64_t now_us = sys_time_get_us();
    const uint64_t settled_at_us = s_weather.network_ready_since_us + WEATHER_NETWORK_SETTLE_US;
    deadline_us = s_weather.next_fetch_at_us > settled_at_us ? s_weather.next_fetch_at_us : settled_at_us;
    if (now_us >= deadline_us) {
        if (weather_start_fetch_locked(now_us)) {
            os_mutex_unlock(&s_weather_lock);
            return;
        }
        deadline_us = s_weather.next_fetch_at_us;
    }

    /* Round up to a timer tick. No weather task is needed while it counts down. */
    const uint64_t delay_us = deadline_us - now_us;
    const TickType_t ticks = (TickType_t)((delay_us * configTICK_RATE_HZ + 999999ULL) / 1000000ULL);
    weather_arm_timer(ticks);
    os_mutex_unlock(&s_weather_lock);
}

static void weather_schedule_event(void *arg, uint32_t value)
{
    (void)arg;
    (void)value;
    weather_run_schedule();
}

static void weather_timer_expired(TimerHandle_t timer)
{
    (void)timer;
    weather_run_schedule();
}

void weather_time_service_start(weather_time_changed_cb_t on_changed)
{
    os_mutex_lock(&s_weather_lock);
    if (s_weather_timer != NULL) {
        weather_unlock_state();
        return;
    }
    s_weather_timer = xTimerCreateStatic("weather_due", 1U, pdFALSE, NULL,
                                        weather_timer_expired, &s_weather_timer_storage);
    if (s_weather_timer == NULL) {
        weather_unlock_state();
        IM_LOGE("weather/time: could not initialize the refresh timer");
        return;
    }
    (void)weather_time_get_settings(&s_weather.city);
    s_weather.snapshot.area_code = s_weather.city.area_code;
    s_weather.on_changed = on_changed;
    weather_unlock_state();

#if defined(CONFIG_APPLICATION_SERVICES_WIFI)
    if (im_net_wifi_service_subscribe_result(weather_wifi_result) != IM_OK) {
        IM_LOGE("weather/time: could not subscribe to Wi-Fi results");
    }
#endif
    /* Sample after subscribing to cover a connection that already has its IP. */
    if (!weather_post_schedule()) {
        IM_LOGW("weather/time: could not schedule the initial network check");
    }
}

void weather_time_service_set_city(const weather_time_settings_t *city)
{
    bool city_changed = false;
    const weather_time_settings_t unset = {0};

    if (city == NULL || city->area_code == 0U || city->area_name[0] == '\0') {
        city = &unset;
    }

    os_mutex_lock(&s_weather_lock);
    if (s_weather.city.area_code != city->area_code || strcmp(s_weather.city.area_name, city->area_name) != 0) {
        ++s_weather.fetch_result_epoch;
        s_weather.city = *city;
        /* Clear the old city's data without clearing the in-flight flag. */
        s_weather.snapshot = (weather_time_snapshot_t){
            .area_code = city->area_code,
            .weather_fetch_in_progress = s_weather.snapshot.weather_fetch_in_progress,
        };
        s_weather.next_fetch_at_us = 0U;
        city_changed = s_weather_timer != NULL;
    }
    weather_unlock_state();

    if (city_changed && !weather_post_schedule()) {
        IM_LOGW("weather/time: could not schedule the city change");
    }
}

weather_time_request_result_t weather_time_service_refresh(void)
{
    weather_time_request_result_t result;
    bool reschedule = false;

    os_mutex_lock(&s_weather_lock);
    if (s_weather.city.area_code == 0U) {
        result = WEATHER_REQUEST_NO_CITY;
    } else if (s_weather_timer == NULL) {
        result = WEATHER_REQUEST_START_FAILED;
    } else {
        reschedule = update_network_readiness_locked();
        const uint64_t now_us = sys_time_get_us();
        if (!s_weather.last_network_ready) {
            result = WEATHER_REQUEST_NO_NETWORK;
        } else if (s_weather.snapshot.weather_fetch_in_progress) {
            result = WEATHER_REQUEST_BUSY;
        } else if (now_us - s_weather.network_ready_since_us < WEATHER_NETWORK_SETTLE_US) {
            result = WEATHER_REQUEST_WAITING_FOR_NETWORK;
        } else if (weather_start_fetch_locked(now_us)) {
            result = WEATHER_REQUEST_STARTED;
        } else {
            reschedule = true;
            result = WEATHER_REQUEST_START_FAILED;
        }
    }
    weather_unlock_state();

    if (reschedule && !weather_post_schedule()) {
        IM_LOGW("weather/time: could not reschedule after manual refresh");
    }
    return result;
}

void weather_time_service_get_snapshot(weather_time_snapshot_t *snapshot)
{
    if (snapshot == NULL) {
        return;
    }
    os_mutex_lock(&s_weather_lock);
    *snapshot = s_weather.snapshot;
    weather_unlock_state();
}
