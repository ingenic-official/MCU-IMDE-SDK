/**
 * @file smart_track_battery.c
 * @brief CZQ7 smart-track product battery voltage monitor.
 *
 * The thread keeps ADC instance 1 open and takes eight conversions once a
 * minute on ADC1 channel 7 (pad ADC_BAT_PC15). The pad sees half the battery
 * voltage through the R16/R19 1:2 divider. The power-on check runs the same
 * eight-conversion averaged burst before the monitor thread starts.
 */
#include "im_config.h"
#include "smart_track_battery.h"

#include <stdbool.h>

#include "board_adc.h"
#include "board_pins.h"

#include "im_adc.h"
#include "im_log.h"
#include "os/thread.h"

#if defined(CONFIG_SMART_TRACK_POWER)
#include "smart_track_power.h"
#endif

/* The G32S10 ADC uses a 3.3 V reference and a 12-bit full scale; keep the
 * conversion here instead of pulling in examples/resource/adc_voltage.h. */
#define SMART_TRACK_BATTERY_ADC_VREF_MV       3300U
#define SMART_TRACK_BATTERY_ADC_FULL_SCALE    4095U
/* Extra sample-window cycles; the divider is high impedance (500 kOhm to the
 * battery), so use the longest window the MID offers. */
#define SMART_TRACK_BATTERY_SAMPLE_TIME       IM_ADC_SAMPLE_TIME_EXTRA_210
#define SMART_TRACK_BATTERY_READ_TIMEOUT_MS   100U
#define SMART_TRACK_BATTERY_SAMPLE_GAP_MS     2U
#define SMART_TRACK_BATTERY_THREAD_STACK      4096U
#define SMART_TRACK_BATTERY_STOP_WAIT_MS      2000U
#define SMART_TRACK_BATTERY_STOP_SLICE_MS     100U
#define SMART_TRACK_BATTERY_WAIT_STABLE_MS    400U
/* Report a persistent read failure at most every five minutes. */
#define SMART_TRACK_BATTERY_FAILURE_LOG_EVERY 5U
static im_adc_t s_adc;
static thread_ptr_t s_thread;
static volatile bool s_running;
static volatile bool s_low;
static volatile bool s_critical;
static volatile bool s_critical_notified;
static volatile uint32_t s_bat_mv;

/* Rolling window used to confirm the critical level and its trend. */
static uint32_t s_history[SMART_TRACK_BATTERY_CRITICAL_WINDOW];
static uint32_t s_history_count;
static uint32_t s_history_pos;

static uint32_t smart_track_battery_raw_to_mv(uint32_t raw)
{
    uint32_t pin_mv = (raw * SMART_TRACK_BATTERY_ADC_VREF_MV +
                       SMART_TRACK_BATTERY_ADC_FULL_SCALE / 2U) /
                      SMART_TRACK_BATTERY_ADC_FULL_SCALE;

    return pin_mv * BOARD_BAT_ADC_DIV_DEN / BOARD_BAT_ADC_DIV_NUM;
}

static error_code_t smart_track_battery_adc_open(im_adc_t *adc)
{
    im_adc_config_t config;
    error_code_t ret;

    /* The ADC MID does not touch CPM; open the SADC1 clock before the first
     * conversion. bsp_pinmux_init() usually did this at boot already. */
    ret = board_adc_clock_enable();
    if (ret != IM_OK) {
        IM_LOGE("battery: ADC1 clock enable failed ret=%d", (int)ret);
        return ret;
    }

    im_adc_config_struct_init(&config);
    config.instance = (im_adc_instance_t)BOARD_BAT_ADC_INSTANCE;
    config.run_mode = IM_ADC_RUN_MODE_POLLING;
    config.sample_time = SMART_TRACK_BATTERY_SAMPLE_TIME;

    return im_adc_init(adc, &config);
}

static error_code_t smart_track_battery_read_raw(im_adc_t *adc, uint8_t channel,
                                                 uint32_t *raw_out)
{
    im_adc_request_t request;
    uint32_t sample = 0U;
    error_code_t ret;

    im_adc_request_struct_init(&request);
    request.mode = IM_ADC_ACQUISITION_SINGLE;
    request.channel_count = 1U;
    request.channels[0] = channel;
    request.sample_buffer_out = &sample;
    request.sample_capacity = 1U;

    ret = im_adc_read(adc, &request, SMART_TRACK_BATTERY_READ_TIMEOUT_MS);
    if (ret == IM_OK) {
        *raw_out = sample;
    }
    return ret;
}

/* Average one burst of SMART_TRACK_BATTERY_SAMPLE_COUNT conversions. Both the
 * power-on check and the monitor thread use this, so the boot decision sees the
 * same noise averaging as the runtime readings. */
static error_code_t smart_track_battery_read_avg(im_adc_t *adc, uint32_t *raw_out)
{
    uint32_t sum = 0U;
    uint32_t raw = 0U;
    uint32_t index;
    error_code_t ret;

    for (index = 0U; index < SMART_TRACK_BATTERY_SAMPLE_COUNT; index++) {
        ret = smart_track_battery_read_raw(adc, (uint8_t)BOARD_BAT_ADC_CHANNEL,
                                           &raw);
        if (ret != IM_OK) {
            return ret;
        }
        sum += raw;
        os_msleep(SMART_TRACK_BATTERY_SAMPLE_GAP_MS);
    }

    *raw_out = sum / SMART_TRACK_BATTERY_SAMPLE_COUNT;
    return IM_OK;
}

/* A failed request leaves the MID object in IM_ADC_STATE_ERROR, after which
 * im_adc_read() rejects every call with IM_ERR_NOT_READY without touching
 * hardware. im_adc_stop() is the MID recovery path back to READY; rebuild the
 * handle only when even that fails, so the monitor cannot stay wedged. */
static error_code_t smart_track_battery_adc_recover(im_adc_t *adc)
{
    error_code_t ret;

    ret = im_adc_stop(adc);
    if (ret == IM_OK) {
        return IM_OK;
    }

    /* IM_ERR_NOT_READY means the object is already uninitialized, usually
     * because an earlier rebuild failed half-way; anything else is a failed
     * stop. Both cases are handled by dropping the handle and opening it
     * again. */
    ret = im_adc_deinit(adc);
    if ((ret != IM_OK) && (ret != IM_ERR_NOT_READY)) {
        return ret;
    }

    return smart_track_battery_adc_open(adc);
}

error_code_t smart_track_battery_read_once(uint32_t *mv_out)
{
    im_adc_t adc = {0};
    uint32_t avg_raw = 0U;
    error_code_t ret;

    if (mv_out == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    if (s_running) {
        return IM_ERR_BUSY;
    }

    ret = smart_track_battery_adc_open(&adc);
    if (ret == IM_OK) {
        ret = smart_track_battery_read_avg(&adc, &avg_raw);
        (void)im_adc_deinit(&adc);
    }
    if (ret != IM_OK) {
        IM_LOGE("battery: one-shot read failed ret=%d", (int)ret);
        return ret;
    }

    *mv_out = smart_track_battery_raw_to_mv(avg_raw);
    return IM_OK;
}

static void smart_track_battery_latch_value(uint32_t mv)
{
    uint32_t oldest;
    uint32_t newest;
    uint32_t index;
    bool all_below = true;

    s_history[s_history_pos] = mv;
    if (s_history_count < SMART_TRACK_BATTERY_CRITICAL_WINDOW) {
        s_history_count++;
    }
    s_history_pos = (s_history_pos + 1U) % SMART_TRACK_BATTERY_CRITICAL_WINDOW;
    if (s_history_count < SMART_TRACK_BATTERY_CRITICAL_WINDOW) {
        return;
    }

    /* The window is full and s_history_pos points at the oldest entry. */
    oldest = s_history[s_history_pos];
    newest = mv;
    for (index = 0U; index < SMART_TRACK_BATTERY_CRITICAL_WINDOW; index++) {
        if (s_history[index] >= SMART_TRACK_BATTERY_CRITICAL_MV) {
            all_below = false;
            break;
        }
    }

    if (all_below && (newest <= oldest + SMART_TRACK_BATTERY_CRITICAL_RISE_MV)) {
        s_critical = true;
        if (!s_critical_notified) {
            s_critical_notified = true;
            IM_LOGE("battery: critical (%umV)", (unsigned)mv);
#if defined(CONFIG_SMART_TRACK_POWER)
            smart_track_power_request_shutdown();
#endif
        }
        return;
    }

    /* Only clear on a real recovery; a charger plugging in must not flap the
     * red indication or drop a pending shutdown request. */
    if (s_critical && (mv >= SMART_TRACK_BATTERY_CRITICAL_RECOVER_MV)) {
        s_critical = false;
        s_critical_notified = false;
        IM_LOGW("battery: critical cleared at %umV", (unsigned)mv);
    }
}

static void smart_track_battery_update(uint32_t mv)
{
    bool low = s_low;

    if (mv <= SMART_TRACK_BATTERY_LOW_ENTER_MV) {
        low = true;
    } else if (mv >= SMART_TRACK_BATTERY_LOW_RECOVER_MV) {
        low = false;
    }
    if (low != s_low) {
        s_low = low;
        if (low) {
            IM_LOGW("battery: low (%umV)", (unsigned)mv);
        } else {
            IM_LOGI("battery: low cleared (%umV)", (unsigned)mv);
        }
    }

    s_bat_mv = mv;
    smart_track_battery_latch_value(mv);
}

/* Sleep between sample bursts in short slices, so smart_track_battery_stop()
 * does not have to wait a whole minute for the thread to notice s_running. */
static void smart_track_battery_idle(void)
{
    uint32_t waited = 0U;

    while (s_running && (waited < SMART_TRACK_BATTERY_SAMPLE_INTERVAL_MS)) {
        os_msleep(SMART_TRACK_BATTERY_STOP_SLICE_MS);
        waited += SMART_TRACK_BATTERY_STOP_SLICE_MS;
    }
}

static void smart_track_battery_thread(void *arg)
{
    uint32_t failures = 0U;
    uint32_t avg_raw = 0U;
    uint32_t avg_mv;
    bool log_failure;
    error_code_t ret;
    error_code_t recovery_ret;

    (void)arg;

    ret = smart_track_battery_adc_open(&s_adc);
    if (ret != IM_OK) {
        IM_LOGE("battery: ADC%u CH%u init failed ret=%d",
                (unsigned)BOARD_BAT_ADC_INSTANCE,
                (unsigned)BOARD_BAT_ADC_CHANNEL, (int)ret);
        s_running = false;
        s_thread = NULL;
        os_thread_delete(NULL);
        return;
    }

    IM_LOGI("battery: monitor started (ADC%u CH%u)",
            (unsigned)BOARD_BAT_ADC_INSTANCE,
            (unsigned)BOARD_BAT_ADC_CHANNEL);
    os_msleep(SMART_TRACK_BATTERY_WAIT_STABLE_MS);
    while (s_running) {
        ret = smart_track_battery_read_avg(&s_adc, &avg_raw);

        if (ret == IM_OK) {
            failures = 0U;
            avg_mv = smart_track_battery_raw_to_mv(avg_raw);
            /* One line per burst for the configured channel only. */
            IM_LOGI("battery: CH%u raw=%lu (%lumV)",
                    (unsigned)BOARD_BAT_ADC_CHANNEL,
                    (unsigned long)avg_raw, (unsigned long)avg_mv);
            smart_track_battery_update(avg_mv);
        } else {
            failures++;
            log_failure = (failures == 1U) ||
                          ((failures % SMART_TRACK_BATTERY_FAILURE_LOG_EVERY) == 0U);
            if (log_failure) {
                IM_LOGW("battery: ADC read failed ret=%d (%u in a row)",
                        (int)ret, (unsigned)failures);
            }

            /* The MID stays in ERROR after a failed request; recover before
             * the next attempt or every later read returns NOT_READY. */
            recovery_ret = smart_track_battery_adc_recover(&s_adc);
            if (log_failure && (recovery_ret != IM_OK)) {
                IM_LOGE("battery: ADC recovery failed ret=%d", (int)recovery_ret);
            }
        }

        smart_track_battery_idle();
    }

    (void)im_adc_deinit(&s_adc);
    IM_LOGI("battery: monitor stopped");
    s_thread = NULL;
    os_thread_delete(NULL);
}

error_code_t smart_track_battery_start(void)
{
    if (s_thread != NULL) {
        return IM_OK;
    }

    s_running = true;
    s_thread = os_thread_create("smart_track_battery", SMART_TRACK_BATTERY_THREAD_STACK,
                                smart_track_battery_thread, NULL);
    if (s_thread == NULL) {
        s_running = false;
        IM_LOGE("battery: thread create failed");
        return IM_ERR_NO_MEMORY;
    }
    os_thread_set_priority(s_thread, OS_priority_low);

    return IM_OK;
}

void smart_track_battery_stop(void)
{
    uint32_t waited = 0U;

    if (s_thread == NULL) {
        return;
    }

    s_running = false;
    while ((s_thread != NULL) && (waited < SMART_TRACK_BATTERY_STOP_WAIT_MS)) {
        os_msleep(10U);
        waited += 10U;
    }
    if (s_thread != NULL) {
        /* The thread is stuck in an ADC call; delete it and leave the ADC
         * initialized rather than deinitializing underneath it. */
        IM_LOGE("battery: thread did not stop, deleting");
        os_thread_delete(s_thread);
        s_thread = NULL;
    }
}

bool smart_track_battery_is_low(void)
{
    return s_low;
}

bool smart_track_battery_is_critical(void)
{
    return s_critical;
}

uint32_t smart_track_battery_get_mv(void)
{
    return s_bat_mv;
}
