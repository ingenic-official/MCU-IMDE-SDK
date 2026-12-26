/**
 * @file bt_app.c
 * @brief Worker behind the Bluetooth speaker app.
 *
 * The app owns two scarce resources while it is in the foreground:
 *   - the combo-chip SDIO transport (shared with Wi-Fi, brought up here when
 *     the product has no Wi-Fi app),
 *   - the process-wide IMAF Player.
 * Entering acquires both and enables the radio; leaving disables the radio,
 * waits for the A2DP sink to close its Player stream, and releases the Player
 * so another app can use it. Everything runs on this worker, never on the
 * LVGL thread, because the service persists configuration and the audio
 * device init touches hardware.
 */

#include "bt_app.h"
#include "bt_app_files.h"

#include <stddef.h>

#include "im_config.h"

#if defined(CONFIG_MIDDLEWARE_NET_ADAPTER_BLE)
#include "im_ble.h"
#endif
#include "board_wifi.h"
#include "im_af_player.h"
#include "im_bt_config.h"
#include "im_bt_service.h"
#include "im_check.h"
#include "im_log.h"
#include "im_net_wifi.h"
#include "os/mutex.h"
#include "os/os.h"
#include "os/thread.h"
#include "os/thread_waiter.h"

#define IM_BT_APP_STACK_BYTES (16U * 1024U)
#define IM_BT_APP_OUTPUT_RATE_HZ 16000u
#define IM_BT_APP_OUTPUT_CHANNELS 1u
#define IM_BT_APP_START_THRESHOLD_MS 80u
#define IM_BT_APP_RELEASE_RETRIES 100U
#define IM_BT_APP_RELEASE_INTERVAL_MS 10U

/* One snapshot of the commands the UI thread queued for the worker. */
typedef struct {
    bool stop;
    bool desired;
    bool switch_role;
    im_bt_role_t role;
} im_bt_app_cmd_t;

/* Protects s_state and the UI -> worker command flags. Never held across a
 * blocking call. */
static DEFINE_MUTEX(s_lock);
/* Coalescing wakeup: the worker re-reads the flags after every wake, so one
 * pending wake per burst is enough. */
static DEFINE_THREAD_WAITER(s_cmd_wake);
static im_bt_app_state_t s_state = IM_BT_APP_STATE_IDLE;
/* UI -> worker commands, guarded by s_lock. */
static bool s_desired;
static bool s_stop_pending;
static bool s_role_request_pending;
static im_bt_role_t s_requested_role;
/* UI thread only. */
static bool s_worker_started;
/* Worker-owned state, only touched by im_bt_app_worker(). */
static bool s_enabled;
static bool s_audio_held;
#if defined(CONFIG_MIDDLEWARE_NET_ADAPTER_BLE)
/* Set while this app has stopped the BLE peripheral advertising. */
static bool s_ble_parked;
#endif

static void im_bt_app_state_set(im_bt_app_state_t state)
{
    os_mutex_lock(&s_lock);
    s_state = state;
    os_mutex_unlock(&s_lock);
}

static bool im_bt_app_desired_get(void)
{
    bool desired;

    os_mutex_lock(&s_lock);
    desired = s_desired;
    os_mutex_unlock(&s_lock);
    return desired;
}

/* The app owns the Player format: 16 kHz mono matches the VOXA algorithm.
 * Format conversion turns whatever the phone negotiated (44.1/48/32/16 kHz,
 * mono or stereo) into this output. The Source role plays the vendor demo's
 * own melody and does not use the Player. */
static error_code_t im_bt_app_open_player(void)
{
    im_af_player_cfg_t cfg;
    int ret;

    ret = im_af_player_cfg_default(&cfg);
    if (ret != IM_AF_OK) {
        IM_LOGE("bt app: player default config failed: %d", ret);
        return IM_ERR_IO;
    }

    cfg.output_format.sample_rate_hz = IM_BT_APP_OUTPUT_RATE_HZ;
    cfg.output_format.channels = IM_BT_APP_OUTPUT_CHANNELS;
    cfg.output_format.bits_per_sample = 16u;
    cfg.output_format.sample_format = IM_AF_SAMPLE_S16LE;
    cfg.enable_fmt_conv = true;
    cfg.stream_start_threshold_ms = IM_BT_APP_START_THRESHOLD_MS;

    ret = im_af_player_init(&cfg);
    if (ret != IM_AF_OK) {
        IM_LOGE("bt app: player init failed: %d", ret);
        return IM_ERR_IO;
    }
    return IM_OK;
}

static error_code_t im_bt_app_release_audio(void)
{
    uint32_t attempt;
    int ret = IM_AF_OK;

    for (attempt = 0U; attempt < IM_BT_APP_RELEASE_RETRIES; attempt++) {
        ret = im_af_player_deinit();
        if (ret != IM_AF_ERR_BUSY) {
            break;
        }
        /* The A2DP release runs on the BTstack host task; wait for it to
         * close the Player stream before tearing the Player down. */
        os_msleep(IM_BT_APP_RELEASE_INTERVAL_MS);
    }

    if (ret != IM_AF_OK) {
        IM_LOGW("bt app: player release failed: %d, reference retained", ret);
        s_audio_held = true;
        return IM_ERR_IO;
    } else {
        s_audio_held = false;
        return IM_OK;
    }
}

static error_code_t im_bt_app_apply_role(im_bt_role_t role)
{
    im_bt_status_t status;
    error_code_t ret;
    if (role == IM_BT_ROLE_SINK && !s_audio_held) {
        ret = im_bt_app_open_player();
        if (ret != IM_OK) {
            return ret;
        }
        s_audio_held = true;
    }
    ret = im_bt_service_set_role(role);
    if (im_bt_service_get_status(&status) == IM_OK) {
        s_enabled = status.enabled;
        if (ret == IM_ERR_IO && status.role == role && status.role_state == IM_BT_ROLE_READY &&
            status.role_persist_failed) {
            IM_LOGW("bt app: mode changed but configuration was not saved");
            ret = IM_OK;
        }
        if (status.role != IM_BT_ROLE_SINK && status.role_state != IM_BT_ROLE_SWITCHING &&
            s_audio_held) {
            error_code_t release_ret = im_bt_app_release_audio();
            if (ret == IM_OK) {
                ret = release_ret;
            }
        }
    }
    return ret;
}

static error_code_t im_bt_app_prepare_transport(void)
{
    error_code_t ret = board_wifi_init();
    if (ret != IM_OK) {
        IM_LOGE("bt app: board wireless setup failed: %d", (int)ret);
        return ret;
    }

    ret = im_net_wifi_init();
    if (ret != IM_OK) {
        IM_LOGE("bt app: shared wireless transport init failed: %d", (int)ret);
        return ret;
    }

    ret = im_bt_service_prepare();
    if (ret != IM_OK) {
        IM_LOGE("bt app: service preparation failed: %d", (int)ret);
    }
    return ret;
}

/* BLE provisioning advertises "IM-BLE" from boot, which shows up as a second
 * device next to this app's Classic identity while it owns the radio. Park the
 * advertising on entry and restore it on exit; the persisted BLE switch is
 * left untouched. */
static void im_bt_app_ble_park(void)
{
#if defined(CONFIG_MIDDLEWARE_NET_ADAPTER_BLE)
    error_code_t ret;

    if (s_ble_parked || (im_ble_state_get() != IM_BLE_STATE_ENABLED)) {
        return;
    }
    ret = im_ble_peripheral_stop();
    if (ret == IM_OK) {
        s_ble_parked = true;
    } else {
        IM_LOGW("bt app: BLE advertising stop failed: %d", (int)ret);
    }
#endif
}

static void im_bt_app_ble_unpark(void)
{
#if defined(CONFIG_MIDDLEWARE_NET_ADAPTER_BLE)
    error_code_t ret;

    if (!s_ble_parked) {
        return;
    }
    s_ble_parked = false;
    ret = im_ble_peripheral_start();
    if (ret != IM_OK) {
        IM_LOGW("bt app: BLE advertising restore failed: %d", (int)ret);
    }
#endif
}

/* Enabling persists the switch; a save failure still leaves the radio on. */
static error_code_t im_bt_app_enable(void)
{
    im_bt_status_t status;
    error_code_t ret;

    ret = im_bt_service_set_enabled(true);
    if ((ret == IM_ERR_IO) && (im_bt_service_get_status(&status) == IM_OK) && status.enabled) {
        IM_LOGW("bt app: enabled but switch was not saved");
        ret = IM_OK;
    }
    if (ret == IM_OK) {
        s_enabled = true;
    }
    return ret;
}

static void im_bt_app_do_start(void)
{
    im_bt_config_t config;
    error_code_t ret;

    im_bt_app_state_set(IM_BT_APP_STATE_STARTING);
    ret = im_bt_app_prepare_transport();
    if (ret == IM_OK) {
        im_bt_app_ble_park();
        ret = im_bt_get_config(&config);
    }
    if (ret == IM_OK) {
        ret = im_bt_app_apply_role(config.bt_role);
    }
    if ((ret == IM_OK) && im_bt_app_desired_get()) {
        ret = im_bt_app_enable();
    }
    im_bt_app_state_set(ret == IM_OK ? IM_BT_APP_STATE_READY : IM_BT_APP_STATE_ERROR);
    if (ret != IM_OK) {
        IM_LOGE("bt app start failed: %d", (int)ret);
    }
}

static void im_bt_app_do_switch(im_bt_role_t role)
{
    error_code_t ret;

    im_bt_app_state_set(IM_BT_APP_STATE_SWITCHING);
    ret = im_bt_app_prepare_transport();
    if (ret == IM_OK) {
        ret = im_bt_app_apply_role(role);
    }
    if ((ret == IM_OK) && !s_enabled && im_bt_app_desired_get()) {
        ret = im_bt_app_enable();
    }
    im_bt_app_state_set(ret == IM_OK ? IM_BT_APP_STATE_READY : IM_BT_APP_STATE_ERROR);
    if (ret != IM_OK) {
        IM_LOGE("bt app switch failed: %d", (int)ret);
    }
}

static void im_bt_app_do_stop(void)
{
    im_bt_status_t status;
    error_code_t ret;

    im_bt_app_state_set(IM_BT_APP_STATE_STOPPING);
    ret = im_bt_service_set_enabled(false);
    if (im_bt_service_get_status(&status) == IM_OK) {
        s_enabled = status.enabled;
        if (!status.enabled && status.role_state == IM_BT_ROLE_READY && s_audio_held) {
            (void)im_bt_app_release_audio();
        }
    }
    if (ret != IM_OK) {
        IM_LOGW("bt app stop failed: %d", (int)ret);
    }
    /* Leaving the app hands the radio back to provisioning. If a Classic link
     * is still tearing down, the BLE backend keeps advertising off until it
     * drops. */
    im_bt_app_ble_unpark();
    im_bt_app_state_set(!s_enabled && !s_audio_held ? IM_BT_APP_STATE_IDLE : IM_BT_APP_STATE_ERROR);
}

/* Take one snapshot of everything the UI thread queued since the last wake. */
static void im_bt_app_cmd_take(im_bt_app_cmd_t *cmd_out)
{
    os_mutex_lock(&s_lock);
    cmd_out->stop = s_stop_pending;
    s_stop_pending = false;
    cmd_out->desired = s_desired;
    cmd_out->switch_role = s_role_request_pending;
    s_role_request_pending = false;
    cmd_out->role = s_requested_role;
    os_mutex_unlock(&s_lock);
}

static void im_bt_app_worker(void *data)
{
    (void)data;

    while (1) {
        im_bt_app_cmd_t cmd;

        os_thread_waiter_wait(&s_cmd_wake);
        im_bt_app_cmd_take(&cmd);

        /* Back is latched separately from the desired foreground state, so a
         * rapid re-entry cannot cancel cleanup of the previous page. A stop
         * that races with the work below is still pending and runs on the
         * next wake. */
        if (cmd.stop) {
            im_bt_app_do_stop();
        }
        if (!cmd.desired) {
            if (s_enabled || s_audio_held || (im_bt_app_state_get() != IM_BT_APP_STATE_IDLE)) {
                im_bt_app_do_stop();
            }
            continue;
        }
        if (cmd.switch_role) {
            im_bt_app_do_switch(cmd.role);
        } else if (!s_enabled) {
            im_bt_app_do_start();
        }
    }
}

error_code_t im_bt_app_start(void)
{
    if (!s_worker_started) {
        os_thread_waiter_init(&s_cmd_wake);
        if (os_thread_create("bt_app", IM_BT_APP_STACK_BYTES, im_bt_app_worker, NULL) == NULL) {
            im_bt_app_state_set(IM_BT_APP_STATE_ERROR);
            return IM_ERR_NO_MEMORY;
        }
        s_worker_started = true;
    }
    os_mutex_lock(&s_lock);
    s_desired = true;
    if (s_state == IM_BT_APP_STATE_IDLE || s_state == IM_BT_APP_STATE_ERROR) {
        s_state = IM_BT_APP_STATE_STARTING;
    }
    os_mutex_unlock(&s_lock);
    os_thread_waiter_wakeup(&s_cmd_wake);
    return IM_OK;
}

void im_bt_app_stop(void)
{
    im_bt_app_files_cancel();
    (void)im_bt_service_source_stop();
    if (!s_worker_started) {
        return;
    }
    os_mutex_lock(&s_lock);
    s_desired = false;
    s_stop_pending = true;
    s_role_request_pending = false;
    os_mutex_unlock(&s_lock);
    os_thread_waiter_wakeup(&s_cmd_wake);
}

error_code_t im_bt_app_role_set(im_bt_role_t role)
{
    IM_PARAM_CHECK(role == IM_BT_ROLE_SINK || role == IM_BT_ROLE_SOURCE);

    os_mutex_lock(&s_lock);
    if (!s_worker_started || !s_desired) {
        os_mutex_unlock(&s_lock);
        return IM_ERR_NOT_READY;
    }
    if (s_role_request_pending || s_state == IM_BT_APP_STATE_STARTING ||
        s_state == IM_BT_APP_STATE_STOPPING || s_state == IM_BT_APP_STATE_SWITCHING) {
        os_mutex_unlock(&s_lock);
        return IM_ERR_BUSY;
    }
    s_requested_role = role;
    s_role_request_pending = true;
    s_state = IM_BT_APP_STATE_SWITCHING;
    os_mutex_unlock(&s_lock);
    os_thread_waiter_wakeup(&s_cmd_wake);
    return IM_OK;
}

im_bt_app_state_t im_bt_app_state_get(void)
{
    im_bt_app_state_t state;

    os_mutex_lock(&s_lock);
    state = s_state;
    os_mutex_unlock(&s_lock);
    return state;
}
