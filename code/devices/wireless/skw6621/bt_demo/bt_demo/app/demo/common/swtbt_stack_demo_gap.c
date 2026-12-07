/* Host-owned arbitration between scan and Classic link/pairing tests. */
#include "swtbt_stack_demo_gap.h"

static swtbt_stack_demo_gap_owner_t current_owner = BTSTACK_DEMO_GAP_OWNER_NONE;

bool swtbt_stack_demo_gap_acquire(swtbt_stack_demo_gap_owner_t owner)
{
    if (owner <= BTSTACK_DEMO_GAP_OWNER_NONE || owner > BTSTACK_DEMO_GAP_OWNER_CLASSIC ||
            current_owner != BTSTACK_DEMO_GAP_OWNER_NONE)
    {
        return false;
    }
    current_owner = owner;
    return true;
}

void swtbt_stack_demo_gap_release(swtbt_stack_demo_gap_owner_t owner)
{
    if (owner == current_owner)
    {
        current_owner = BTSTACK_DEMO_GAP_OWNER_NONE;
    }
}

swtbt_stack_demo_gap_owner_t swtbt_stack_demo_gap_owner(void)
{
    return current_owner;
}

const char *swtbt_stack_demo_gap_owner_name(void)
{
    switch (current_owner)
    {
        case BTSTACK_DEMO_GAP_OWNER_NONE: return "none";
        case BTSTACK_DEMO_GAP_OWNER_SCAN: return "scan";
        case BTSTACK_DEMO_GAP_OWNER_CLASSIC: return "classic";
        default: return "unknown";
    }
}
