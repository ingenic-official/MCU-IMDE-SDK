#ifndef BTSTACK_AVRCP_DEMO_H
#define BTSTACK_AVRCP_DEMO_H

#include <stdbool.h>
#include <stdint.h>
#include "bluetooth.h"
#include "classic/avrcp.h"
#include "demo/common/swtbt_stack_demo_link.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Host-only API. Initialize after the shared SDP server and before power-on.
 * CT and TG share one AVRCP signaling CID and require two connection objects.
 * connect accepts only the paired/encrypted Classic test module's current ACL.
 */
void swtbt_stack_avrcp_init(void);
uint8_t swtbt_stack_avrcp_connect_on_host(const bd_addr_t address);
void swtbt_stack_avrcp_disconnect_on_host(void);
void swtbt_stack_avrcp_status_on_host(void);
uint8_t swtbt_stack_avrcp_volume_on_host(uint8_t volume);
uint8_t swtbt_stack_avrcp_volume_step_on_host(bool up);
void swtbt_stack_avrcp_set_playback_on_host(avrcp_playback_status_t status);
bool swtbt_stack_avrcp_active_on_host(void);
void swtbt_stack_avrcp_get_snapshot_on_host(swtbt_stack_demo_link_snapshot_t *snapshot);
/* HCI OFF cleanup only; pending profile objects are owned by BTstack. */
void swtbt_stack_avrcp_reset_on_host(void);

/* Registers the task-context shell adapter; all actions use demo_dispatch. */
void cmd_swtbt_stack_avrcp_init(void);

#ifdef __cplusplus
}
#endif

#endif /* BTSTACK_AVRCP_DEMO_H */
