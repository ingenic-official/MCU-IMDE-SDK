/*
 * Firmware entry for the VOXA base duplex sample.
 *
 * base_duplex_sample.c is a host-side offline sample: the near-end and render
 * (far-end) PCM paths come from the command line and the processed near end is
 * written to a third file. On the target those files live on the SD card, so
 * this entry brings the card up and supplies the paths.
 */

#include <os.h>
#include <stddef.h>
#include <stdio.h>

#include <im_config.h>
#include <im_error.h>

#include "im_log.h"
#include "v1_cpu.h"

#if defined(CONFIG_MIDDLEWARE_MSC)
#include "board_msc.h"
#include "im_msc_device.h"
#endif

/*
 * 16 kHz mono S16LE. The near file must contain a whole number of 10 ms
 * frames, i.e. its size must be a multiple of 320 bytes; the sample rejects a
 * trailing partial frame. A shorter far file is padded with zeros.
 */
#define VOXA_SAMPLE_NEAR_PATH "/mscblk1p0/voxa_test_near.pcm"
#define VOXA_SAMPLE_FAR_PATH  "/mscblk1p0/voxa_test_far.pcm"
#define VOXA_SAMPLE_OUT_PATH  "/mscblk1p0/voxa_out_16k.pcm"
#define VOXA_SAMPLE_INI_PATH  "/fs/audio/config/voxa.ini"
#define VOXA_SAMPLE_SD_MSC_CONTROLLER 1U

extern int base_duplex_sample_main(int argc, char **argv);

static error_code_t voxa_sample_sd_init(void)
{
#if defined(CONFIG_MIDDLEWARE_MSC)
    error_code_t ret;

    ret = board_msc_register_devices();
    if (ret != IM_OK) {
        IM_LOGE("voxa sample: board MSC register failed ret=%d", (int)ret);
        return ret;
    }

    ret = im_msc_device_start(VOXA_SAMPLE_SD_MSC_CONTROLLER);
    if (ret != IM_OK) {
        IM_LOGE("voxa sample: MSC start failed ret=%d", (int)ret);
        return ret;
    }
#endif

    return IM_OK;
}

int main(void)
{
    static char arg0[] = "base_duplex";
    static char near_path[] = VOXA_SAMPLE_NEAR_PATH;
    static char far_path[] = VOXA_SAMPLE_FAR_PATH;
    static char out_path[] = VOXA_SAMPLE_OUT_PATH;
    static char ini_path[] = VOXA_SAMPLE_INI_PATH;
    char *argv[] = {arg0, near_path, far_path, out_path, ini_path, NULL};

    setvbuf(stdout, NULL, _IONBF, 0);
    setvbuf(stderr, NULL, _IONBF, 0);
    if (voxa_sample_sd_init() != IM_OK) {
        IM_LOGE("voxa sample: SD card init failed");
        return 1;
    }

    (void)arch_enable_fpu();
    (void)arch_enable_ingenic_aie_vector();

    /* The fifth argument makes the sample load the ini from the card; the
     * sample aborts if the file is missing or malformed. */
    return base_duplex_sample_main(5, argv);
}
