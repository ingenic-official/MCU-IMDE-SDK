#include <os.h>
#include <stdint.h>
#include "im_af_cap.h"
#include "im_af_examples.h"
#include "im_log.h"

typedef struct {
    volatile uint64_t frames;
    volatile uint32_t callbacks;
} im_af_example_cap_stats_t;

static void im_af_example_cap_count_cb(im_af_cap_output_t output_mask,
                                       const im_af_frame_t *frame,
                                       void *user_data)
{
    im_af_example_cap_stats_t *stats =
        (im_af_example_cap_stats_t *)user_data;

    (void)output_mask;
    if (stats == NULL || frame == NULL) {
        return;
    }
    stats->frames += frame->info.frame_count;
    stats->callbacks++;
}

int im_af_example_cap_without_3a(void)
{
    im_af_cap_cfg_t cfg;
    im_af_example_cap_stats_t stats = {0};
    int ret;

    ret = im_af_cap_cfg_default(&cfg);
    if (ret != IM_AF_OK) {
        IM_LOGE("im_af cap example: default config failed ret=%d", ret);
        return ret;
    }
    ret = im_af_cap_init(&cfg);
    if (ret != IM_AF_OK) {
        IM_LOGE("im_af cap example: init failed ret=%d", ret);
        return ret;
    }

    im_af_cap_set_volume(76);

    ret = im_af_cap_subscribe(im_af_example_cap_count_cb, &stats);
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
    im_af_cap_unsubscribe(im_af_example_cap_count_cb, &stats);
    im_af_cap_deinit();
    if (ret == IM_AF_OK) {
        IM_LOGI("im_af cap example: frames=%llu callbacks=%lu",
                (unsigned long long)stats.frames,
                (unsigned long)stats.callbacks);
    } else {
        IM_LOGE("im_af cap example: failed ret=%d", ret);
    }
    return ret;
}
