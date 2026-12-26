/**
 * @file smart_track_power.c
 * @brief CZQ7 soft-latch power, power-key actions and idle auto-off.
 */
#include "im_config.h"
#include "smart_track_power.h"

#include <stdbool.h>

#if defined(CONFIG_SMART_TRACK_BATTERY)
#include "smart_track_battery.h"
#endif
#include "board_power.h"

#include "smart_track_product.h"

#include "im_log.h"
#include "im_time.h"
#include "os/os.h"
#include "os/thread.h"

/* Adjust the power-on and power-off hold times independently (milliseconds). */
#define SMART_TRACK_POWER_ON_HOLD_MS    1500U
#define SMART_TRACK_POWER_OFF_HOLD_MS   1000U
/* Power off after 15 minutes without a confirmed tracking frame or manual pan. */
#define SMART_TRACK_AUTO_OFF_IDLE_MS    (15U * 60U * 1000U)
#define SMART_TRACK_POWER_POLL_MS       20U
#define SMART_TRACK_POWER_DEBOUNCE_MS   20U
#define SMART_TRACK_POWER_DROP_WAIT_MS  500U
#define SMART_TRACK_POWER_THREAD_STACK  4096U

#define SMART_TRACK_KEY_CLICK_GAP_MS    300U
#define SMART_TRACK_KEY_CLICK_OVERFLOW  4U

typedef enum {
    SMART_TRACK_KEY_NONE = 0,
    SMART_TRACK_KEY_SINGLE,
    SMART_TRACK_KEY_DOUBLE,
    SMART_TRACK_KEY_TRIPLE,
    SMART_TRACK_KEY_HOLD
} smart_track_key_event_t;

/* Owned by the power monitor. Unsigned time deltas handle tick wraparound. */
typedef struct {
    uint32_t raw_since_ms;
    uint32_t pressed_since_ms;
    uint32_t released_at_ms;
    uint8_t click_count;
    bool has_sample;
    bool raw_pressed;
    bool stable_pressed;
    bool requires_release;
    bool suppresses_burst;
} smart_track_power_key_state_t;

static thread_ptr_t s_thread;
static volatile bool s_running;
static volatile bool s_shutdown_requested;
static void (*s_shutdown_hook)(void);

/* Shared by the detection worker and power monitor under a critical section. */
static uint32_t s_last_activity_ms;
static bool s_autooff_fired;

/**
 * Wait for a debounced key release, then allow VSYS time to collapse.
 * D5 keeps Q1 on while the key is held, independently of PB21. A new press
 * or an unreadable key resets the release interval instead of counting as
 * a power-off failure. Return false if the monitor is stopped, true only
 * if the CPU is still running after the complete release/drop interval.
 */
static bool smart_track_power_wait_shutdown_timeout(void)
{
    uint32_t released_ms = 0U;
    const uint32_t wait_ms = SMART_TRACK_POWER_DEBOUNCE_MS + SMART_TRACK_POWER_DROP_WAIT_MS;

    while (s_running) {
        bool pressed = false;
        error_code_t ret = board_power_switch_pressed(&pressed);

        if (ret != IM_OK || pressed) {
            released_ms = 0U;
        } else if (released_ms >= wait_ms) {
            return true;
        } else {
            released_ms += SMART_TRACK_POWER_POLL_MS;
        }

        os_msleep(SMART_TRACK_POWER_POLL_MS);
    }

    return false;
}

/**
 * Release the latch and let VSYS collapse after the power key is released.
 * Only restore the latch if the CPU survives the post-release timeout; a
 * held power key must not cancel a shutdown or repeatedly invoke the hook.
 */
static void smart_track_power_shutdown_now(void)
{
    IM_LOGW("power: shutting down");

    if (s_shutdown_hook != NULL) {
        s_shutdown_hook();
    }

    (void)board_power_hold_disable();
    if (!smart_track_power_wait_shutdown_timeout()) {
        return;
    }

    /* Still running after a confirmed release: retain the existing fallback
     * for an external supply or another condition preventing power-off. */
    IM_LOGE("power: VSYS did not drop, re-asserting latch");
    (void)board_power_hold_enable();
    s_shutdown_requested = false;
}

static void smart_track_power_check_idle(void)
{
    const bool is_manual = smart_track_product_is_manual();
    bool should_shutdown = false;
    uint32_t now_ms;

    os_enter_critical();
    now_ms = sys_time_get_ms();
    if (is_manual) {
        /* Manual pan is activity even when there are no tracking frames. */
        s_last_activity_ms = now_ms;
        s_autooff_fired = false;
    } else if (!s_shutdown_requested && !s_autooff_fired &&
               (now_ms - s_last_activity_ms >= SMART_TRACK_AUTO_OFF_IDLE_MS)) {
        /* Check the deadline and post the request without a frame update in between. */
        s_autooff_fired = true;
        s_shutdown_requested = true;
        should_shutdown = true;
    }
    os_exit_critical();

    if (should_shutdown) {
        IM_LOGW("power: no tracking for %u ms, shutting down",
                (unsigned)SMART_TRACK_AUTO_OFF_IDLE_MS);
    }
}

/* Clear the sequence and ignore the key until a stable release. */
static void smart_track_power_key_reset(smart_track_power_key_state_t *key)
{
    *key = (smart_track_power_key_state_t){.requires_release = true};
}

static smart_track_key_event_t smart_track_power_key_take_clicks(smart_track_power_key_state_t *key)
{
    uint8_t click_count = key->click_count;

    key->click_count = 0U;
    switch (click_count) {
    case 1U:
        return SMART_TRACK_KEY_SINGLE;
    case 2U:
        return SMART_TRACK_KEY_DOUBLE;
    case 3U:
        return SMART_TRACK_KEY_TRIPLE;
    default:
        return SMART_TRACK_KEY_NONE;
    }
}

static smart_track_key_event_t smart_track_power_key_on_release(smart_track_power_key_state_t *key,
                                                               uint32_t now_ms,
                                                               bool immediate_single)
{
    key->released_at_ms = now_ms;
    /* Do not reinterpret the rest of a cancel burst as new commands. */
    if (key->suppresses_burst) {
        return SMART_TRACK_KEY_NONE;
    }
    if (immediate_single) {
        key->click_count = 0U;
        key->suppresses_burst = true;
        return SMART_TRACK_KEY_SINGLE;
    }
    /* Classify only after the gap. Saturate so long bursts cannot wrap. */
    if (key->click_count < SMART_TRACK_KEY_CLICK_OVERFLOW) {
        ++key->click_count;
    }
    return SMART_TRACK_KEY_NONE;
}

/* Decode a valid key poll. Manual cancellation emits on the first stable
 * release; other short clicks wait for the gap to distinguish 1/2/3 clicks. */
static smart_track_key_event_t smart_track_power_key_sample(smart_track_power_key_state_t *key,
                                                           bool pressed, uint32_t now_ms,
                                                           bool immediate_single)
{
    smart_track_key_event_t event = SMART_TRACK_KEY_NONE;

    /* A new press at or beyond the deadline starts a separate sequence. */
    if (!key->raw_pressed && !key->stable_pressed &&
        (now_ms - key->released_at_ms) >= SMART_TRACK_KEY_CLICK_GAP_MS) {
        key->suppresses_burst = false;
        event = smart_track_power_key_take_clicks(key);
    }
    if (!key->has_sample || key->raw_pressed != pressed) {
        key->has_sample = true;
        key->raw_pressed = pressed;
        key->raw_since_ms = now_ms;
    }
    if ((now_ms - key->raw_since_ms) < SMART_TRACK_POWER_DEBOUNCE_MS) {
        return event;
    }
    if (key->requires_release) {
        key->requires_release = pressed;
        return SMART_TRACK_KEY_NONE;
    }
    if (pressed != key->stable_pressed) {
        key->stable_pressed = pressed;
        if (!pressed) {
            if ((key->raw_since_ms - key->pressed_since_ms) >= SMART_TRACK_POWER_OFF_HOLD_MS) {
                smart_track_power_key_reset(key);
                return SMART_TRACK_KEY_HOLD;
            }
            return smart_track_power_key_on_release(key, now_ms, immediate_single);
        }
        key->pressed_since_ms = key->raw_since_ms;
    }
    if (pressed && (now_ms - key->pressed_since_ms) >= SMART_TRACK_POWER_OFF_HOLD_MS) {
        smart_track_power_key_reset(key);
        return SMART_TRACK_KEY_HOLD;
    }
    return event;
}

static bool smart_track_power_poll_key(smart_track_power_key_state_t *key, uint32_t now_ms)
{
    bool pressed;
    smart_track_key_event_t event;
    error_code_t ret = board_power_switch_pressed(&pressed);

    if (ret != IM_OK) {
        smart_track_power_key_reset(key);
        return false;
    }
    event = smart_track_power_key_sample(key, pressed, now_ms,
                                         smart_track_product_is_manual());
    if (event == SMART_TRACK_KEY_HOLD) {
        smart_track_power_request_shutdown();
        return true;
    }
    if (event >= SMART_TRACK_KEY_SINGLE && event <= SMART_TRACK_KEY_TRIPLE) {
        ret = smart_track_product_post_click((uint8_t)event);
        if (ret != IM_OK && ret != IM_ERR_NOT_READY) {
            IM_LOGW("power: key event not queued ret=%d", (int)ret);
        }
    }
    return false;
}

static void smart_track_power_thread(void *arg)
{
    smart_track_power_key_state_t key;

    (void)arg;
    smart_track_power_key_reset(&key);

    while (s_running) {
        if (s_shutdown_requested) {
            smart_track_power_shutdown_now();
            smart_track_power_key_reset(&key);
            continue;
        }

        if (smart_track_power_poll_key(&key, sys_time_get_ms())) {
            continue;
        }

        smart_track_power_check_idle();
        os_msleep(SMART_TRACK_POWER_POLL_MS);
    }

    s_thread = NULL;
    os_thread_delete(NULL);
}

error_code_t smart_track_power_wait_power_on(void)
{
    bool pressed = false;
    uint32_t held_ms = 0U;
    uint32_t mv = 0U;
    error_code_t ret;

    os_msleep(SMART_TRACK_POWER_DEBOUNCE_MS);

    ret = board_power_switch_pressed(&pressed);
    if (ret != IM_OK) {
        /* Do not drop the board because the key input failed. */
        IM_LOGE("power: key read failed ret=%d, continuing", (int)ret);
        return IM_OK;
    }
    if (!pressed) {
        IM_LOGW("power: key not held at boot, releasing latch");
        (void)board_power_hold_disable();
        return IM_ERR_NOT_READY;
    }

    while (held_ms < SMART_TRACK_POWER_ON_HOLD_MS) {
        os_msleep(SMART_TRACK_POWER_POLL_MS);
        held_ms += SMART_TRACK_POWER_POLL_MS;

        if ((board_power_switch_pressed(&pressed) != IM_OK) || !pressed) {
            IM_LOGI("power: key released after %ums, aborting boot",
                    (unsigned)held_ms);
            (void)board_power_hold_disable();
            return IM_ERR_NOT_READY;
        }
    }

    /* The key is held: latch the board, then refuse a boot that the battery
     * cannot sustain. */
    (void)board_power_hold_enable();

#if defined(CONFIG_SMART_TRACK_BATTERY)
    ret = smart_track_battery_read_once(&mv);
    if (ret == IM_OK) {
        if (mv < SMART_TRACK_BATTERY_POWER_ON_MIN_MV) {
            IM_LOGE("power: battery %umV below %umV, refusing boot",
                    (unsigned)mv, (unsigned)SMART_TRACK_BATTERY_POWER_ON_MIN_MV);
            (void)board_power_hold_disable();
            return IM_ERR_NOT_READY;
        }
        IM_LOGI("power: on, battery %umV", (unsigned)mv);
    } else {
        /* No usable battery reading (USB-only debug setup); allow the boot. */
        IM_LOGW("power: battery read failed ret=%d, continuing", (int)ret);
    }
#else
    /* Battery monitor disabled: skip low-battery power-on check. */
    IM_LOGI("power: on (battery check disabled)");
    (void)mv;
#endif

    return IM_OK;
}

error_code_t smart_track_power_start(void)
{
    if (s_thread != NULL) {
        return IM_OK;
    }

    os_enter_critical();
    s_last_activity_ms = sys_time_get_ms();
    s_autooff_fired = false;
    os_exit_critical();

    s_running = true;
    s_thread = os_thread_create("smart_track_power", SMART_TRACK_POWER_THREAD_STACK,
                                smart_track_power_thread, NULL);
    if (s_thread == NULL) {
        s_running = false;
        IM_LOGE("power: thread create failed");
        return IM_ERR_NO_MEMORY;
    }
    os_thread_set_priority(s_thread, OS_priority_low);

    return IM_OK;
}

void smart_track_power_stop(void)
{
    uint32_t waited = 0U;

    if (s_thread == NULL) {
        return;
    }

    s_running = false;
    while ((s_thread != NULL) && (waited < 1000U)) {
        os_msleep(10U);
        waited += 10U;
    }
    if (s_thread != NULL) {
        os_thread_delete(s_thread);
        s_thread = NULL;
    }
}

void smart_track_power_set_shutdown_hook(void (*hook)(void))
{
    s_shutdown_hook = hook;
}

void smart_track_power_note_tracking(void)
{
    os_enter_critical();
    s_last_activity_ms = sys_time_get_ms();
    s_autooff_fired = false;
    os_exit_critical();
}

void smart_track_power_request_shutdown(void)
{
    s_shutdown_requested = true;
}

bool smart_track_power_shutdown_requested(void)
{
    return s_shutdown_requested;
}
