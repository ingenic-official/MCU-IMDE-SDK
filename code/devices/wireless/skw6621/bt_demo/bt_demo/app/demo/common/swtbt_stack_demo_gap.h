#ifndef BTSTACK_DEMO_GAP_H
#define BTSTACK_DEMO_GAP_H

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum
{
    BTSTACK_DEMO_GAP_OWNER_NONE,
    BTSTACK_DEMO_GAP_OWNER_SCAN,
    BTSTACK_DEMO_GAP_OWNER_CLASSIC
} swtbt_stack_demo_gap_owner_t;

/* Host thread only. One test owns GAP operations until its confirmed cleanup.
 * Acquiring an already held owner is rejected, including the same owner.
 * Faulted operations retain ownership until a known controller OFF boundary.
 */
bool swtbt_stack_demo_gap_acquire(swtbt_stack_demo_gap_owner_t owner);
void swtbt_stack_demo_gap_release(swtbt_stack_demo_gap_owner_t owner);
swtbt_stack_demo_gap_owner_t swtbt_stack_demo_gap_owner(void);
const char *swtbt_stack_demo_gap_owner_name(void);

#ifdef __cplusplus
}
#endif

#endif /* BTSTACK_DEMO_GAP_H */
