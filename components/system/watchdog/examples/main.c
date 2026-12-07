#include "im_system_watchdog_example.h"

#ifndef IM_SYSTEM_WATCHDOG_EXAMPLE_ENTRY
#error "IM_SYSTEM_WATCHDOG_EXAMPLE_ENTRY is not defined"
#endif

int main(void)
{
    /*
     * IM_SYSTEM_WATCHDOG_EXAMPLE_ENTRY is set by examples/CMakeLists.txt to
     * im_system_watchdog_example_start() for watchdog_example_defconfig:
     *   imde use-defconfig \
     *       components/system/watchdog/examples/defconfigs/watchdog_example_defconfig
     *   imde configure --fresh && imde build
     */
    int ret = IM_SYSTEM_WATCHDOG_EXAMPLE_ENTRY();

    return ret;
}
