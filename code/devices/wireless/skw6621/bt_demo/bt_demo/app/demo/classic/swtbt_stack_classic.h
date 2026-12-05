#ifndef BTSTACK_CLASSIC_H
#define BTSTACK_CLASSIC_H

#include <stdbool.h>
#include <stdint.h>
#include "bluetooth.h"
#include "demo/common/swtbt_stack_demo_link.h"

#ifdef __cplusplus
extern "C" {
#endif

#define BTSTACK_CLASSIC_PIN_MAX 16U

/* Initialize on Host before power-on. These commands copy their arguments
 * through demo_dispatch and return swtbt_stack_demo_post_result, not HCI status.
 * pair(NULL) authenticates the current ACL; pair(addr) connects if necessary.
 */
void swtbt_stack_classic_init(void);
int swtbt_stack_classic_connect(const bd_addr_t address);
int swtbt_stack_classic_pair(const bd_addr_t address);
int swtbt_stack_classic_disconnect(void);
int swtbt_stack_classic_status(void);
int swtbt_stack_classic_bonds(void);
int swtbt_stack_classic_forget(const bd_addr_t address);
int swtbt_stack_classic_set_pin(const char *pin);
int swtbt_stack_classic_passkey(uint32_t passkey);
/* Enable or disable discoverable/connectable mode on the Host task. */
int swtbt_stack_classic_set_discoverable(bool enable);
void cmd_swtbt_stack_classic_init(void);

/* Host-only snapshot for later profile integration; does not transfer GAP
 * ownership. False while connecting, pairing, disconnecting or faulted. */
bool swtbt_stack_classic_get_link_on_host(bd_addr_t address, hci_con_handle_t *handle);
uint8_t swtbt_stack_classic_pair_on_host(const bd_addr_t address);
void swtbt_stack_classic_disconnect_on_host(void);
void swtbt_stack_classic_get_snapshot_on_host(swtbt_stack_demo_link_snapshot_t *snapshot);

#ifdef __cplusplus
}
#endif

#endif /* BTSTACK_CLASSIC_H */
