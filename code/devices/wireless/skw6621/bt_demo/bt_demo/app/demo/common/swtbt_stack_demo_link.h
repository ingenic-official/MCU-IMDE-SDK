/* Copyright (C) 2026 SeekwaveTech */
#ifndef BTSTACK_DEMO_LINK_H
#define BTSTACK_DEMO_LINK_H

#include <stdint.h>
#include "bluetooth.h"

/* Application-only, Host-thread snapshots. READY describes an established
 * module; Classic's security field must additionally be >= LEVEL_2. */
typedef enum {
    BTSTACK_DEMO_LINK_IDLE, BTSTACK_DEMO_LINK_PENDING, BTSTACK_DEMO_LINK_READY,
    BTSTACK_DEMO_LINK_CLOSING, BTSTACK_DEMO_LINK_FAULT
} swtbt_stack_demo_link_phase_t;

typedef struct {
    swtbt_stack_demo_link_phase_t phase;
    bd_addr_t peer;
    hci_con_handle_t handle;
    uint8_t initialized, security, last_status;
} swtbt_stack_demo_link_snapshot_t;

#endif
