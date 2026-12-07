/**
 * @file im_system_watchdog_state.c
 * @brief State shared by the supervision and reboot parts of the service.
 *
 * Kept in its own file so the reboot entry can be built without the feeder.
 */
#include "im_system_watchdog_internal.h"

#include "os/mutex.h"

static bool s_initialized;
static DEFINE_MUTEX(s_state_lock);

bool im_system_watchdog_get_state(void)
{
    bool initialized;

    os_mutex_lock(&s_state_lock);
    initialized = s_initialized;
    os_mutex_unlock(&s_state_lock);

    return initialized;
}

void im_system_watchdog_set_state(bool initialized)
{
    os_mutex_lock(&s_state_lock);
    s_initialized = initialized;
    os_mutex_unlock(&s_state_lock);
}
