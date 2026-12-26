/* Initialize SD storage and run an Opus file encode/decode benchmark. */
#include "board_msc.h"
#include "im_config.h"
#include "im_log.h"
#include "im_msc_device.h"
#include "os.h"
#include "opus_examples.h"

/* The first Opus encode call needs a 32 KiB worker stack. */
#define OPUS_EXAMPLE_STACK_BYTES 32768U

static void opus_example_thread(void *data)
{
    error_code_t ret;

    (void)data;

#if defined(CONFIG_THIRD_PARTY_OPUS_FLOAT32)
    IM_LOGI("opus: SILK precision = float32");
#else
    IM_LOGI("opus: SILK precision = double");
#endif

    ret = board_msc_register_devices();
    if (ret == IM_OK) {
        ret = im_msc_device_start_all();
    }
    if (ret != IM_OK) {
        IM_LOGE("opus: SD init failed ret=%d", (int)ret);
        return;
    }
    opus_sd_file_test_start();
}

int main(void)
{
    thread_ptr_t worker = os_thread_create("opus_sd_test",
        OPUS_EXAMPLE_STACK_BYTES, opus_example_thread, NULL);

    if (worker == NULL) {
        IM_LOGE("opus: test thread create failed");
        return -1;
    }
    return os_thread_join(worker, NULL);
}
