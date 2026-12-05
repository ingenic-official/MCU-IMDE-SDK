/**
 * @file bt_app.h
 * @brief Classic-Bluetooth audio application lifecycle.
 *
 * Entering the app brings the combo-chip transport up and enables Bluetooth.
 * In the sink role it also initialises the shared IMAF Player; leaving the app
 * disables Bluetooth, waits for the A2DP stream to close and releases the
 * Player. In the source role the app scans/connects and submits a selected
 * WAV/MP3/PCM file; a separate worker decodes it into the Host's PCM queue.
 * Lifecycle work runs on a worker because it touches the filesystem and the
 * audio devices; neither LVGL nor the Host reads music files.
 */
#ifndef IM_BT_APP_H
#define IM_BT_APP_H

#include "im_bt.h"
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Worker state shown by the app page. */
typedef enum {
    IM_BT_APP_STATE_IDLE = 0, /**< Bluetooth is off, no worker command pending. */
    IM_BT_APP_STATE_STARTING, /**< Bring-up in progress. */
    IM_BT_APP_STATE_READY,    /**< Radio is enabled; waiting for a phone. */
    IM_BT_APP_STATE_STOPPING, /**< Disabling the radio and releasing audio. */
    IM_BT_APP_STATE_SWITCHING,
    IM_BT_APP_STATE_ERROR, /**< The last bring-up failed. */
} im_bt_app_state_t;

/**
 * @brief Enter the app: start (or request) Bluetooth bring-up.
 *
 * Idempotent and non-blocking; the worker reports progress through
 * im_bt_app_state_get().
 *
 * @return IM_OK when accepted, IM_ERR_NO_MEMORY when the worker cannot start
 */
error_code_t im_bt_app_start(void);

/**
 * @brief Leave the app: disable Bluetooth and release the audio Player.
 *
 * Non-blocking. The worker keeps running until the stream has closed and the
 * Player is released, so a later re-entry is queued behind it safely.
 */
void im_bt_app_stop(void);

/** @brief Current worker state. */
im_bt_app_state_t im_bt_app_state_get(void);

/** Non-blocking UI request. One switch at a time; Back cancels queued work. */
error_code_t im_bt_app_role_set(im_bt_role_t role);

#ifdef __cplusplus
}
#endif

#endif /* IM_BT_APP_H */
