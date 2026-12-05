/* Copyright (C) 2026 SeekwaveTech */

/**
 * @title Bluetooth Power Control
 *
 * The Bluetooth Hardware Control API allows HCI to manage Bluetooth chipsets via direct hardware controls.
 *
 */

#ifndef BTSTACK_CONTROL_H
#define BTSTACK_CONTROL_H

#include <stdint.h>
#include "btstack_util.h"

#if defined __cplusplus
extern "C" {
#endif

typedef enum {
    POWER_WILL_SLEEP = 1,
    POWER_WILL_WAKE_UP
} POWER_NOTIFICATION_t;

/* API_START */

typedef struct {
	void (*init) (const void *config);
    int  (*on)   (void);  // <-- turn BT module on and configure
    int  (*off)  (void);  // <-- turn BT module off
    int  (*sleep)(void);  // <-- put BT module to sleep    - only to be called after ON
    int  (*wake) (void);  // <-- wake BT module from sleep - only to be called after SLEEP
    void (*register_for_power_notifications)(void (*cb)(POWER_NOTIFICATION_t event));
} swtbt_stack_control_t;

/* API_END */

#if defined __cplusplus
}
#endif

#endif // BTSTACK_CONTROL_H
