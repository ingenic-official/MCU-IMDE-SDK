/* Run an in-memory Opus encode/decode benchmark in a worker thread. */
#include "im_config.h"
#include "im_log.h"
#include "os.h"
#include "opus_examples.h"

/* The first Opus encode call needs a 32 KiB worker stack. */
#define OPUS_EXAMPLE_STACK_BYTES 32768U

static void opus_example_thread(void *data)
{
    (void)data;

#if defined(CONFIG_THIRD_PARTY_OPUS_FLOAT32)
    IM_LOGI("opus: SILK precision = float32");
#else
    IM_LOGI("opus: SILK precision = double");
#endif

    opus_codec_example_start();
}

int main(void)
{
    thread_ptr_t worker = os_thread_create("opus_test",
        OPUS_EXAMPLE_STACK_BYTES, opus_example_thread, NULL);

    if (worker == NULL) {
        IM_LOGE("opus: test thread create failed");
        return -1;
    }
    return os_thread_join(worker, NULL);
}
