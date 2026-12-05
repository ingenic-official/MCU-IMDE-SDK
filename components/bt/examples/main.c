#include "im_bt_a2dp_source_example.h"
#include "im_bt_a2dp_sink_example.h"

#ifndef IM_BT_EXAMPLE_ENTRY
#error "IM_BT_EXAMPLE_ENTRY is not defined"
#endif

int main(void)
{
    /*
     * This directory holds two examples, so CMakeLists.txt picks the entry
     * from the selected Bluetooth defconfig and defines IM_BT_EXAMPLE_ENTRY:
     *   bt_a2dp_sink_example_defconfig   -> im_bt_a2dp_sink_example_start()
     *   bt_a2dp_source_example_defconfig -> im_bt_a2dp_source_example_start()
     * Build:
     *   imde -D SDK_APP_DIR=components/bt/examples use-defconfig \
     *        components/bt/examples/defconfigs/<defconfig>
     *   imde configure --reconfigure && imde build
     */
    int ret = IM_BT_EXAMPLE_ENTRY();

    return ret;
}
