#include <usb/gadget_accessory.h>

#include "../im_usb_example.h"

#define ACCESSORY_TEST_BUFFER_SIZE  8192
#define ACCESSORY_LOG_INTERVAL      (1024 * 1024)

static const struct gadget_id s_accessory_id = {
    .vendor_id = USB_ACCESSORY_VENDOR_ID,
    .product_id = USB_ACCESSORY_PRODUCT_ID,
};

static struct accessory_config s_accessory_config = {
    .manufacturer = "INGENIC",
    .model = "G32S10 Android Accessory",
    .description = "G32S10 AOA loopback test",
    .version = "1.0",
    .uri = "https://www.ingenic.com",
    .serial = "g32s10-accessory",
    .connect_cb = NULL,
    .start_cb = NULL,
};

static uint8_t s_accessory_buffer[ACCESSORY_TEST_BUFFER_SIZE];
static volatile uint8_t s_accessory_start_event;
static int s_accessory_last_started;
static uint32_t s_accessory_echo_bytes;

static void accessory_connect_callback(int connect)
{
    IM_LOGI("accessory: bulk link %s",
            connect ? "connected" : "disconnected");
}

static void accessory_start_callback(void *context)
{
    (void)context;
    s_accessory_start_event = 1;
}

static int accessory_write_all(const uint8_t *buffer, uint32_t length)
{
    uint32_t offset = 0;

    while (offset < length) {
        int written;

        written = gadget_accessory_write(buffer + offset, length - offset, 1,
                                         THREAD_COND_TIMEOUT_NO_LIMIT_MS);
        if (written < 0)
            return written;
        if (!written)
            return -EIO;
        offset += written;
    }

    return 0;
}

static void accessory_status_thread(void *data)
{
    char value[ACCESSORY_STRING_MAX_LENGTH + 1];
    unsigned int id;

    (void)data;
    for (;;) {
        int started = gadget_accessory_is_started();

        if (started >= 0 && started != s_accessory_last_started) {
            s_accessory_last_started = started;
            IM_LOGI("accessory: START state=%d", started);
        }

        if (s_accessory_start_event) {
            s_accessory_start_event = 0;
            for (id = 0; id < ACCESSORY_STRING_COUNT; id++) {
                int ret;

                ret = gadget_accessory_get_string(id, value, sizeof(value));
                if (ret >= 0)
                    IM_LOGI("accessory: string[%u]=\"%s\"",
                            id, value);
                else
                    IM_LOGE("accessory: string[%u] read failed ret=%d",
                            id, ret);
            }
        }

        os_msleep(50);
    }
}

static void accessory_echo_thread(void *data)
{
    (void)data;
    for (;;) {
        int length;
        int ret;

        ret = gadget_accessory_wait_connect(THREAD_COND_TIMEOUT_NO_LIMIT_MS);
        if (ret)
            continue;

        length = gadget_accessory_read(s_accessory_buffer,
                                       sizeof(s_accessory_buffer), 1,
                                       THREAD_COND_TIMEOUT_NO_LIMIT_MS);
        if (length <= 0) {
            os_msleep(10);
            continue;
        }

        ret = accessory_write_all(s_accessory_buffer, length);
        if (ret) {
            IM_LOGE("accessory: echo write failed ret=%d", ret);
            continue;
        }

        s_accessory_echo_bytes += length;
        if (s_accessory_echo_bytes >= ACCESSORY_LOG_INTERVAL) {
            ret = gadget_accessory_flush_data(
                THREAD_COND_TIMEOUT_NO_LIMIT_MS);
            if (ret)
                IM_LOGE("accessory: flush failed ret=%d", ret);
            else
                IM_LOGI("accessory: echoed total=%u bytes",
                        (unsigned int)s_accessory_echo_bytes);
            s_accessory_echo_bytes = 0;
        }
    }
}

error_code_t im_usb_example_gadget_accessory_test(void)
{
    thread_ptr_t status_thread;
    thread_ptr_t echo_thread;
    int ret;

    s_accessory_config.connect_cb = accessory_connect_callback;
    s_accessory_config.start_cb = accessory_start_callback;

    ret = usb_core_init();
    if (ret) {
        IM_LOGE("accessory: usb_core_init failed ret=%d", ret);
        return IM_ERR_NOT_READY;
    }

    ret = gadget_accessory_init(&s_accessory_id, &s_accessory_config);
    if (ret) {
        IM_LOGE("accessory: gadget_accessory_init failed ret=%d", ret);
        usb_core_exit();
        return IM_ERR_NOT_READY;
    }

    status_thread = os_thread_create("accessory status", 4096,
                                     accessory_status_thread, NULL);
    if (!status_thread) {
        gadget_accessory_cleanup();
        usb_core_exit();
        return IM_ERR_NO_MEMORY;
    }

    echo_thread = os_thread_create("accessory echo", 4096,
                                   accessory_echo_thread, NULL);
    if (!echo_thread) {
        os_thread_delete(status_thread);
        gadget_accessory_cleanup();
        usb_core_exit();
        return IM_ERR_NO_MEMORY;
    }

    return IM_OK;
}
