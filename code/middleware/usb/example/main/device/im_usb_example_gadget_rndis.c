#include <usb/gadget_rndis.h>
#include "../im_usb_example.h"
#include "lwip/tcpip.h"

static const struct gadget_id s_usb_id = {
    .vendor_id     = 0x0525,
    .product_id    = 0xa4a2
};

static struct usb_rndis_param s_rndis_param = {
    .ipaddr = "192.168.1.100",
    .netmask = "255.255.255.0",
    .gw = "192.168.1.1",
};

error_code_t im_usb_example_gadget_rndis_test(void)
{
    int ret;

    ret = usb_core_init();
    if (ret != 0) {
        return IM_ERR_NOT_READY;
    }

    tcpip_init(NULL, NULL);

    ret = gadget_rndis_init(&s_usb_id, &s_rndis_param);
    if (ret != 0) {
        return IM_ERR_NOT_READY;
    }

    return IM_OK;
}
