/**
 * @file im_setting_ble.h
 * @brief App-side BLE HMI glue: settings switch, state reports and status-bar refresh.
 */

#ifndef IM_SETTING_BLE_H
#define IM_SETTING_BLE_H

#include <stdbool.h>


/* ---------------------------------------------------------------------------
 * Command codes carried in im_hmi_msg_t.cmd for messages of type
 * IM_HMI_TYPE_BLE. Both directions share the field, so the ranges are kept
 * apart: service -> UI (0x10..) and UI -> service (0x20..).
 * ------------------------------------------------------------------------- */

/* Service -> UI */
typedef enum {
    IM_SETTING_BLE_UI_CMD_STATE_CHANGED = 0x10,
} im_setting_ble_ui_cmd_t;

/* UI -> service */
typedef enum {
    IM_SETTING_BLE_SER_CMD_ENABLE = 0x20,
    IM_SETTING_BLE_SER_CMD_DISABLE = 0x21,
} im_setting_ble_ser_cmd_t;

/*
 * Payload of an IM_HMI_TYPE_BLE message. `enabled` is the radio state read back
 * from the driver after the attempt, not the requested one, so a failed start
 * arrives as enabled == false with a negative result.
 */
typedef struct {
    bool enabled;
    int result;
} im_setting_ble_state_t;

/**
 * @brief Bring up the BLE capability service and register the app-side HMI
 *        handlers
 *
 * Initialises the BLE service and then registers the settings/status-bar
 * handlers. Must be called after im_hmi_service_init(). It is idempotent: only
 * the first call initialises the service, registers the handler and arms the
 * one-shot refresh, so a settings page rebuild can neither register the handler
 * twice nor pile up timers.
 *
 * The refresh exists because the status bar is built inside jz_ui_display(),
 * which runs before im_net_ble_service_init(), so the BLE icon is painted OFF
 * while the radio is still down. Before the split, the boot-time state report
 * from the BLE service was the only thing that flipped it on; that report is
 * gone, so the same refresh is issued here instead.
 */
void im_setting_ble_init(void);

#endif /* IM_SETTING_BLE_H */
