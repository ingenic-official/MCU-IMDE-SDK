#ifndef BTSTACK_DEMO_DISPATCH_H
#define BTSTACK_DEMO_DISPATCH_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define BTSTACK_DEMO_REQUEST_BYTES 32

typedef void (*swtbt_stack_demo_request_handler_t)(const void *data, uint16_t size);

enum swtbt_stack_demo_post_result {
    BTSTACK_DEMO_POST_OK = 0,
    BTSTACK_DEMO_POST_NOT_READY = -1,
    BTSTACK_DEMO_POST_QUEUE_FULL = -2,
    BTSTACK_DEMO_POST_INVALID = -3
};

/* Call once on the Host, after run-loop initialization, before demo commands. */
int swtbt_stack_demo_dispatch_init(void);

/* Task context only. Copies data; handler runs later on the BTstack Host.
 * Success means queued, not that the Bluetooth operation has completed.
 * The queue and wake registration live for the lifetime of the Host.
 */
int swtbt_stack_demo_dispatch_post(swtbt_stack_demo_request_handler_t handler, const void *data,
                                   uint16_t size);

int swtbt_stack_demo_dispatch_post_classic(swtbt_stack_demo_request_handler_t handler,
                                           const void *data, uint16_t size);
/** Host-only gate; BLE/control requests continue through the ordinary queue. */
void swtbt_stack_demo_dispatch_gate_classic(int blocked);
uint32_t swtbt_stack_demo_dispatch_generation(void);

#ifdef __cplusplus
}
#endif

#endif /* BTSTACK_DEMO_DISPATCH_H */
