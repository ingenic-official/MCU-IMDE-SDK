#include "im_net_ble_example.h"

int main(void)
{
    /*
     * There is only one BLE example, so main() calls it directly. Build the
     * BLE defconfig with:
     *   imde use-defconfig components/net/ble/examples/defconfigs/net_ble_example_defconfig
     *   imde configure --fresh && imde build
     */
    int ret = im_net_example_ble_start();

    return ret;
}
