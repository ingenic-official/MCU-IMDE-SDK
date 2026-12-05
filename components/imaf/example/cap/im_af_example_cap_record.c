#include <os.h>
#include <stdio.h>
#include "im_af_cap.h"
#include "im_af_examples.h"

#define IM_AF_EXAMPLE_CAP_SD_PATH "/mscblk1p0/im_af_cap_s16le_16k.pcm"
#define IM_AF_EXAMPLE_CAP_RECORD_VOLUME 76
typedef struct {
    FILE *file;
    volatile uint32_t io_error;
    uint32_t bytes_written;
} im_af_example_record_context_t;

static void im_af_example_record_cb(im_af_cap_output_t output_mask,
                                    const im_af_frame_t *frame, void *user_data)
{
    im_af_example_record_context_t *context =
        (im_af_example_record_context_t *)user_data;

    (void)output_mask;
    if (context == NULL || context->file == NULL || frame == NULL ||
        frame->data == NULL || frame->bytes == 0u) {
        if (context != NULL) {
            context->io_error = 1u;
        }
        return;
    }
    if (fwrite(frame->data, 1u, frame->bytes, context->file) != frame->bytes) {
        context->io_error = 1u;
    } else {
        context->bytes_written += frame->bytes;
    }
}

int im_af_example_cap_record(void)
{
    im_af_cap_cfg_t cfg;
    im_af_example_record_context_t context;
    int ret;

    context.file = fopen(IM_AF_EXAMPLE_CAP_SD_PATH, "wb");
    context.io_error = 0u;
    context.bytes_written = 0u;
    if (context.file == NULL) {
        return IM_AF_ERR_IO;
    }

    ret = im_af_cap_cfg_default(&cfg);
    if (ret != IM_AF_OK) {
        goto out;
    }
    ret = im_af_cap_init(&cfg);
    if (ret != IM_AF_OK) {
        goto out;
    }

    im_af_cap_set_volume(IM_AF_EXAMPLE_CAP_RECORD_VOLUME);

    ret = im_af_cap_subscribe(im_af_example_record_cb, &context);
    if (ret != IM_AF_OK) {
        goto out;
    }
    ret = im_af_cap_start();
    if (ret != IM_AF_OK) {
        goto out;
    }
    os_msleep(10000u);

out:
    im_af_cap_stop();
    im_af_cap_unsubscribe(im_af_example_record_cb, &context);
    im_af_cap_deinit();
    if (fflush(context.file) != 0) {
        ret = ret != IM_AF_OK ? ret : IM_AF_ERR_IO;
    }
    fclose(context.file);
    if (context.io_error != 0u) {
        ret = ret != IM_AF_OK ? ret : IM_AF_ERR_IO;
    }
    if (context.bytes_written == 0u) {
        printf("im_af cap example: no audio data was captured\n");
        ret = ret != IM_AF_OK ? ret : IM_AF_ERR_IO;
    } else {
        printf("im_af cap example: wrote %lu bytes to %s\n",
               (unsigned long)context.bytes_written,
               IM_AF_EXAMPLE_CAP_SD_PATH);
    }
    if (ret != IM_AF_OK) {
        printf("im_af cap example: failed, ret=%d\n", ret);
    }
    return ret;
}
