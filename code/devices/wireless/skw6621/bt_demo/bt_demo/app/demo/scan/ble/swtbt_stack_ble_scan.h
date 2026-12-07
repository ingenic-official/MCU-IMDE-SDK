#ifndef BTSTACK_BLE_SCAN_H
#define BTSTACK_BLE_SCAN_H

#include "demo/scan/swtbt_stack_scan_backend.h"

/* Internal backend API: call only from the BTstack Host. */
void swtbt_stack_ble_scan_init(swtbt_stack_scan_backend_callback_t callback);
void swtbt_stack_ble_scan_reset_on_host(void);
uint8_t swtbt_stack_ble_scan_start_on_host(void);
void swtbt_stack_ble_scan_stop_on_host(void);
void swtbt_stack_ble_scan_status_on_host(void);
void swtbt_stack_ble_scan_list_on_host(void);

#endif /* BTSTACK_BLE_SCAN_H */
