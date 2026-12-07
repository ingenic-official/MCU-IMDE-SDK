#include <usb/host_kbd.h>
#include "../im_usb_example.h"

void kbd_notify_callback(unsigned char *report, unsigned int report_len, char *data, unsigned int data_len)
{
    if (data == NULL || data_len < 8) {
        printf("Invalid data length: %u\n", data_len);
        return;
    }

    /* the special_key byte of each bit is a special key state */
    printf("special key scancode[%d] ", data[0]);

    /* normal_key byte is a normal key scancode */
    printf("normal key scancode [%d] [%d] [%d] [%d] [%d] [%d]\n",
            data[2], data[3], data[4], data[5], data[6], data[7]);
}

error_code_t im_usb_example_host_keyboard_test(void)
{
    int ret;

    usb_host_init();

    usb_kbd_register_callback(kbd_notify_callback);

     ret = usb_core_init();
    if (ret != 0) {
        return IM_ERR_NOT_READY;
    }

    return IM_OK;
}
