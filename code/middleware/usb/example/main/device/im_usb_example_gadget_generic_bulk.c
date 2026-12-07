#include <usb/gadget_bulk.h>
#include "../im_usb_example.h"

static const struct gadget_id s_bulk_id = {
    .vendor_id = 0x1CBE,
    .product_id = 0x0003
};

static void bulk_connect_callback(int connect)
{
    printf("generic_bulk_connect_callback %d\n", connect);
}

static unsigned char s_usb_test_buf[1024];
static const char *s_usb_test_char = "hello world!\r\n";
static void usb_gadget_bulk_thread(void *data)
{
    int len, i;

    for (;;) {
        os_msleep(1000);
        gadget_bulk_write((const unsigned char *)s_usb_test_char, strlen(s_usb_test_char), 1, THREAD_COND_TIMEOUT_NO_LIMIT_MS);
        len = gadget_bulk_read(s_usb_test_buf, sizeof(s_usb_test_buf), 0, 0);
        if (len > 0) {
            for(i = 0; i < len; i++)
                printf("usb bulk read data %d\n", s_usb_test_buf[i]);
        }

    }
}

error_code_t im_usb_example_gadget_generic_bulk_test(void)
{
    int ret;

    ret = usb_core_init();
    if (ret != 0) {
        return IM_ERR_NOT_READY;
    }

    ret = gadget_bulk_init(&s_bulk_id, bulk_connect_callback);
    if (ret != 0) {
        return IM_ERR_NOT_READY;
    }

    os_thread_create("usb gadget bulk thread", 4096, usb_gadget_bulk_thread, NULL);
    return IM_OK;
}
