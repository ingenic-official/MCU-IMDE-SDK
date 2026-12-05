#ifndef BTSTACK_A2DP_SOURCE_DEMO_H
#define BTSTACK_A2DP_SOURCE_DEMO_H

#include "bluetooth.h"
#include "demo/common/swtbt_stack_demo_link.h"
#include "im_error.h"
#include <stdbool.h>
#include <stdint.h>

/* Host-only role lifecycle. Shared SDP/AVRCP/AVDTP must already be initialized;
 * the previous role must have released its endpoint before init. */
error_code_t swtbt_stack_a2dp_init(void);
error_code_t swtbt_stack_a2dp_deinit_on_host(void);
void cmd_swtbt_stack_a2dp_init(void);

/* Task-context requests. Return demo_dispatch queue status; completion is async.
 * connect(NULL) selects the existing, encrypted Classic ACL. An optional address
 * must match that ACL. This module never creates a second GAP/ACL owner. */
int swtbt_stack_a2dp_connect(const bd_addr_t address);
int swtbt_stack_a2dp_disconnect(void);
int swtbt_stack_a2dp_play(void);
int swtbt_stack_a2dp_pause(void);
int swtbt_stack_a2dp_stop(void);
int swtbt_stack_a2dp_status(void);

/** Snapshot of the source profile, filled from the Host-owned state. */
typedef struct {
    uint8_t initialized;
    uint8_t connected; /* profile is being set up or is open */
    uint8_t streaming; /* SBC stream is running */
    uint8_t idle;      /* Stream open, no pending control command. */
    uint8_t peer_valid;
    uint8_t peer[6];
    uint16_t sample_rate; /* negotiated SBC rate; 0 when not configured */
    uint8_t channels;     /* negotiated channels; 0 when not configured */
} swtbt_a2dp_source_status_t;

/** Fill a source state snapshot (Host task only; cross-task callers use im_bt_status_get). */
void swtbt_stack_a2dp_status_get(swtbt_a2dp_source_status_t *status_out);

/* Host-only controls for AVRCP Target. Return Bluetooth status, not queue status.
 * stop suspends and invalidates queued file PCM; the profile stays connected. */
uint8_t swtbt_stack_a2dp_play_on_host(void);
uint8_t swtbt_stack_a2dp_pause_on_host(void);
uint8_t swtbt_stack_a2dp_stop_on_host(void);
bool swtbt_stack_a2dp_active_on_host(void);
uint8_t swtbt_stack_a2dp_connect_on_host(const bd_addr_t address);
void swtbt_stack_a2dp_disconnect_on_host(void);
void swtbt_stack_a2dp_get_snapshot_on_host(swtbt_stack_demo_link_snapshot_t *snapshot);

#endif
