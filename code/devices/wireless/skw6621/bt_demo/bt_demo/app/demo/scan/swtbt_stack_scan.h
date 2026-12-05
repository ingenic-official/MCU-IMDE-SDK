#ifndef BTSTACK_SCAN_H
#define BTSTACK_SCAN_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define BTSTACK_SCAN_MAX_SECONDS 86400U

typedef enum { BTSTACK_SCAN_BLE, BTSTACK_SCAN_CLASSIC, BTSTACK_SCAN_DUAL } swtbt_stack_scan_mode_t;

/* Initialize on the Host, before HCI power-on. Commands are task-context,
 * copied, asynchronous requests; returns enum swtbt_stack_demo_post_result.
 * seconds == 0 means until stop; dual mode alternates BLE and Inquiry.
 */
void swtbt_stack_scan_init(void);
int swtbt_stack_scan_start(swtbt_stack_scan_mode_t mode, uint32_t seconds);
int swtbt_stack_scan_stop(void);
void swtbt_stack_scan_stop_on_host(void);
bool swtbt_stack_scan_idle_on_host(void);
int swtbt_stack_scan_status(void);
int swtbt_stack_scan_list(void);
void cmd_swtbt_stack_scan_init(void);

#ifdef __cplusplus
}
#endif

#endif /* BTSTACK_SCAN_H */
