#include <os.h>
#include <stdint.h>
#include <string.h>
#include "im_af_cap.h"
#include "im_af_examples.h"
#include "im_log.h"

#define IM_AF_EXAMPLE_CAP_3A_DURATION_MS 10000u
/* The 3A tuning file ships in the resource fs, so no SD card is required. */
#define IM_AF_EXAMPLE_CAP_3A_INI_PATH "/fs/audio/config/voxa.ini"

typedef struct {
    volatile uint64_t frames;
    volatile uint32_t callbacks;
} im_af_example_cap_3a_stats_t;

static void im_af_example_cap_3a_cb(im_af_cap_output_t output_mask,
                                    const im_af_frame_t *frame,
                                    void *user_data)
{
    im_af_example_cap_3a_stats_t *stats =
        (im_af_example_cap_3a_stats_t *)user_data;

    (void)output_mask;
    if (stats == NULL || frame == NULL) {
        return;
    }
    stats->frames += frame->info.frame_count;
    stats->callbacks++;
}

int im_af_example_cap_with_3a(void)
{
    im_af_cap_cfg_t cfg;
    im_af_example_cap_3a_stats_t stats = {0};
    int ret;

    ret = im_af_cap_cfg_default(&cfg);
    if (ret != IM_AF_OK) {
        goto out;
    }
    cfg.loop_enabled = true;
    cfg.cap_output_mask = IM_AF_CAP_OUTPUT_PROCESSED;
    cfg.audio_3a.enabled = true;
    memcpy(cfg.audio_3a.ini_path, IM_AF_EXAMPLE_CAP_3A_INI_PATH,
           sizeof(IM_AF_EXAMPLE_CAP_3A_INI_PATH));
    ret = im_af_cap_init(&cfg);
    if (ret != IM_AF_OK) {
        goto out;
    }
    im_af_cap_set_volume(76);

    ret = im_af_cap_subscribe(im_af_example_cap_3a_cb, &stats);
    if (ret != IM_AF_OK) {
        goto out;
    }
    ret = im_af_cap_start();
    if (ret != IM_AF_OK) {
        goto out;
    }
    os_msleep(IM_AF_EXAMPLE_CAP_3A_DURATION_MS);

out:
    im_af_cap_stop();
    im_af_cap_unsubscribe(im_af_example_cap_3a_cb, &stats);
    im_af_cap_deinit();
    if (ret == IM_AF_OK) {
        IM_LOGI("im_af cap 3a example: frames=%llu callbacks=%lu",
                (unsigned long long)stats.frames,
                (unsigned long)stats.callbacks);
    } else {
        IM_LOGE("im_af cap 3a example: failed ret=%d", ret);
    }
    return ret;
}
