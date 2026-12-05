#include <usb/host_cdc_ncm.h>
#include "im_net_common.h"
#include "../im_usb_example.h"

static void im_usb_example_host_ncm_device_callback(u32 devices_bit)
{
    printf("NCM host device bitmap: 0x%08x\n", (unsigned int)devices_bit);
}

error_code_t im_usb_example_host_ncm(void)
{
    int ret;

    ret = im_net_lwip_core_init();
    if (ret != IM_OK) {
        return ret;
    }

    usb_host_init();

    usb_host_cdc_ncm_register_callback(
        im_usb_example_host_ncm_device_callback);

    ret = usb_core_init();
    if (ret != 0) {
        return IM_ERR_NOT_READY;
    }

    return IM_OK;
}
