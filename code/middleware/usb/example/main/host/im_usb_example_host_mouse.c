#include <usb/host_mouse.h>
#include "../im_usb_example.h"

void mouse_notify_callback(unsigned char btn_state, signed char rel_x,
                           signed char rel_y, signed char rel_wheel)
{
    printf("Mouse state : BTN_LEFT(%d) BTN_RIGHT(%d) BTN_MIDDLE(%d) BTN_SIDE(%d) BTN_EXTRA(%d)"
           "REL_X(%d) REL_Y(%d) REL_WHEEL(%d)\n", (btn_state & 0x01), (btn_state & 0x02),
           (btn_state & 0x04), (btn_state & 0x08), (btn_state & 0x10), rel_x, rel_y, rel_wheel);
}

error_code_t im_usb_example_host_mouse_test(void)
{
    int ret;

    usb_host_init();

    usb_mouse_register_callback(mouse_notify_callback);

    ret = usb_core_init();
    if (ret != 0) {
        return IM_ERR_NOT_READY;
    }

    return IM_OK;
}
