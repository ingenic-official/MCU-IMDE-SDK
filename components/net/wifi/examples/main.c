#include "im_net_wifi_driver_example.h"
#include "im_net_wifi_example.h"

#ifndef IM_NET_EXAMPLE_ENTRY
#error "IM_NET_EXAMPLE_ENTRY is not defined"
#endif

int main(void)
{
    /*
     * This directory holds two examples, so CMakeLists.txt picks the entry
     * from the selected Wi-Fi defconfig and defines IM_NET_EXAMPLE_ENTRY:
     *   net_wifi_example_defconfig        -> im_net_example_wifi_start()
     *   net_wifi_driver_example_defconfig -> im_net_example_wifi_driver_start()
     * Build:
     *   imde use-defconfig components/net/wifi/examples/defconfigs/<defconfig>
     *   imde configure --fresh && imde build
     */
    int ret = IM_NET_EXAMPLE_ENTRY();

    return ret;
}
