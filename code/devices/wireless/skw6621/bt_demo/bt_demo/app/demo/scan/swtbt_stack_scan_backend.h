#ifndef BTSTACK_SCAN_BACKEND_H
#define BTSTACK_SCAN_BACKEND_H

#include "swtbt_stack_scan.h"

/* Internal Host-only contract, shared by BLE and Classic implementations. */
typedef enum
{
    BTSTACK_SCAN_BACKEND_STARTED,
    BTSTACK_SCAN_BACKEND_FINISHED,
    BTSTACK_SCAN_BACKEND_FAILED
} swtbt_stack_scan_backend_event_t;

typedef void (*swtbt_stack_scan_backend_callback_t)(swtbt_stack_scan_mode_t mode,
        swtbt_stack_scan_backend_event_t event, uint8_t status, int fault);

#endif /* BTSTACK_SCAN_BACKEND_H */
