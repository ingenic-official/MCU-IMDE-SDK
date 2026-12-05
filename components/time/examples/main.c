#include <os/thread.h>

#include "im_time_example.h"

#ifndef IM_TIME_EXAMPLE_ENTRY
#error "IM_TIME_EXAMPLE_ENTRY is not defined"
#endif

int main(void)
{
    /*
     * IM_TIME_EXAMPLE_ENTRY is set by examples/CMakeLists.txt to
     * im_time_example_start() for time_example_defconfig:
     *   imde use-defconfig components/time/examples/defconfigs/time_example_defconfig
     *   imde configure --fresh && imde build
     */
    int ret = IM_TIME_EXAMPLE_ENTRY();

    return ret;
}
