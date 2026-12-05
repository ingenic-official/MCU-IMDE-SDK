#include <usb/host_mass_storage.h>
#include "../im_usb_example.h"

error_code_t im_usb_example_host_msc(void)
{
    int ret;

    usb_host_init();

    ret = usb_core_init();
    if (ret != 0) {
        return IM_ERR_NOT_READY;
    }

    return IM_OK;
}
