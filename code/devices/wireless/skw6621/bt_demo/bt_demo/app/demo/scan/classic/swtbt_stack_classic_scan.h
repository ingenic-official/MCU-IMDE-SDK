#ifndef BTSTACK_CLASSIC_SCAN_H
#define BTSTACK_CLASSIC_SCAN_H

#include <stdint.h>
#include "demo/scan/swtbt_stack_scan_backend.h"

#ifdef __cplusplus
extern "C" {
#endif

#define BTSTACK_CLASSIC_SCAN_DEFAULT_SECONDS 10U
#define BTSTACK_CLASSIC_SCAN_MAX_SECONDS BTSTACK_SCAN_MAX_SECONDS

/* Internal backend API: Host thread only. A single round is used by DUAL;
 * otherwise Inquiry repeats until the coordinator requests stop.
 */
void swtbt_stack_classic_scan_init(swtbt_stack_scan_backend_callback_t callback);
void swtbt_stack_classic_scan_reset_on_host(void);
uint8_t swtbt_stack_classic_scan_start_on_host(int single_round);
void swtbt_stack_classic_scan_stop_on_host(void);
void swtbt_stack_classic_scan_status_on_host(void);
void swtbt_stack_classic_scan_list_on_host(void);

void cmd_swtbt_stack_classic_scan_init(void);

#ifdef __cplusplus
}
#endif

#endif /* BTSTACK_CLASSIC_SCAN_H */
