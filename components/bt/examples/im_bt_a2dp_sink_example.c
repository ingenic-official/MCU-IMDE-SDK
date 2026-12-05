/**
 * @file im_bt_a2dp_sink_example.c
 * @brief How an application turns the board into a Bluetooth speaker.
 *
 * The product flow:
 *
 *   1. bring the combo chip up -- the Bluetooth driver shares its SDIO
 *      transport with Wi-Fi, so board_wifi_init() registers the board power
 *      and MSC resources and im_net_wifi_init() powers/enumerates the chip
 *      and lets the wireless driver publish both its Wi-Fi and Bluetooth
 *      operation tables
 *   2. initialise the shared audio Player with the board output format;
 *      the Bluetooth audio port feeds it and the Player owns buffering,
 *      format conversion and underrun policy
 *   3. start the Bluetooth capability layer. It reads the persisted switch,
 *      enables Bluetooth when asked to by the stored configuration and
 *      installs the link-event callback
 *   4. a phone pairs and connects; the capability layer stops advertising
 *      while the link is up and resumes when it drops, so the board is not
 *      discoverable to a second phone during playback
 *   5. decoded PCM reaches the speaker through the built-in
 *      components/bt/src/im_bt_audio_sink_imaf.c port; the application does
 *      not handle audio itself
 *
 * A product that wants a different audio backend replaces the port with
 * im_bt_audio_sink_register_ops() and keeps the rest unchanged.
 */

#include <stdbool.h>

#include "im_af_player.h"
#include "im_bt_service.h"
#include "im_error.h"
#include "im_log.h"
#include "im_net_wifi.h"
#include "os/thread.h"

#include "board_wifi.h"
#include "im_bt_a2dp_sink_example.h"

#define IM_BT_EXAMPLE_STACK_BYTES (16U * 1024U)
#define IM_BT_EXAMPLE_TICK_MS 1000U
#define IM_BT_EXAMPLE_INIT_RETRY_MS 100U
#define IM_BT_EXAMPLE_INIT_RETRIES 100U

/* Board output: 16 kHz mono, matching the voice algorithm (VOXA) pipeline
 * and the IMAF examples. The Bluetooth source is 44.1/48 kHz stereo, so the
 * Player converts. */
#define IM_BT_EXAMPLE_OUTPUT_RATE_HZ 16000U
#define IM_BT_EXAMPLE_OUTPUT_CHANNELS 1U

static const char *im_bt_example_state_name(im_bt_state_t state)
{
    switch (state) {
    case IM_BT_STATE_IDLE:
        return "idle";
    case IM_BT_STATE_CONNECTED:
        return "connected";
    case IM_BT_STATE_STREAMING:
        return "streaming";
    case IM_BT_STATE_ERROR:
        return "error";
    case IM_BT_STATE_OFF:
    default:
        return "off";
    }
}

static error_code_t im_bt_example_init_player(void)
{
    im_af_player_cfg_t cfg;
    int ret;

    ret = im_af_player_cfg_default(&cfg);
    if (ret != IM_AF_OK) {
        IM_LOGE("example: player default config failed ret=%d", ret);
        return IM_ERR_IO;
    }

    cfg.output_format.sample_rate_hz = IM_BT_EXAMPLE_OUTPUT_RATE_HZ;
    cfg.output_format.channels = IM_BT_EXAMPLE_OUTPUT_CHANNELS;
    cfg.output_format.bits_per_sample = 16U;
    cfg.output_format.sample_format = IM_AF_SAMPLE_S16LE;
    cfg.enable_fmt_conv = true;

    ret = im_af_player_init(&cfg);
    if (ret != IM_AF_OK) {
        IM_LOGE("example: player init failed ret=%d", ret);
        return IM_ERR_IO;
    }
    return IM_OK;
}

static error_code_t im_bt_example_start_service(void)
{
    uint32_t attempt;
    error_code_t ret;

    for (attempt = 0U; attempt < IM_BT_EXAMPLE_INIT_RETRIES; attempt++) {
        ret = im_bt_service_prepare();
        if (ret == IM_OK) {
            return im_bt_service_set_role(IM_BT_ROLE_SINK);
        }
        if (ret != IM_ERR_NOT_READY) {
            return ret;
        }
        /* The wireless driver publishes its operations after the shared
         * SDIO transport is up. */
        os_msleep(IM_BT_EXAMPLE_INIT_RETRY_MS);
    }
    return IM_ERR_TIMEOUT;
}

static void im_bt_example_thread(void *data)
{
    im_bt_status_t status;
    im_bt_state_t last_state = IM_BT_STATE_OFF;
    error_code_t ret;

    (void)data;

    if (board_wifi_init() != IM_OK) {
        IM_LOGE("example: board Wi-Fi bring-up failed");
        return;
    }

    /* Powers the chip and enumerates SDIO. The wireless driver publishes its
     * Bluetooth ops here, which im_bt_service_init() below waits for; the
     * station itself is not started, so no network join happens. */
    ret = im_net_wifi_init();
    if (ret != IM_OK) {
        IM_LOGE("example: Wi-Fi driver init failed: %d", (int)ret);
        return;
    }

    if (im_bt_example_init_player() != IM_OK) {
        return;
    }

    ret = im_bt_example_start_service();
    if (ret != IM_OK) {
        IM_LOGE("example: Bluetooth service init failed: %d", (int)ret);
        return;
    }

    ret = im_bt_service_set_enabled(true);
    if (ret != IM_OK) {
        IM_LOGE("example: enabling Bluetooth failed: %d", (int)ret);
        return;
    }

    IM_LOGI("example: Bluetooth on; pair a phone and play audio");

    while (1) {
        if (im_bt_service_get_status(&status) != IM_OK) {
            os_msleep(IM_BT_EXAMPLE_TICK_MS);
            continue;
        }

        if (status.state != last_state) {
            last_state = status.state;
            IM_LOGI("example: state=%s connected=%d streaming=%d",
                    im_bt_example_state_name(status.state), status.connected ? 1 : 0,
                    status.streaming ? 1 : 0);
        }

        if (status.streaming) {
            IM_LOGI("example: streaming %lu Hz %u ch, volume=%u, "
                    "packets=%lu dropped=%lu xruns=%lu",
                    (unsigned long)status.sample_rate_hz, (unsigned)status.channels,
                    (unsigned)status.volume_0_127, (unsigned long)status.packets,
                    (unsigned long)status.dropped_frames, (unsigned long)status.xruns);
        }

        os_msleep(IM_BT_EXAMPLE_TICK_MS);
    }
}

int im_bt_a2dp_sink_example_start(void)
{
    thread_ptr_t thread;

    thread = os_thread_create("bt_example", IM_BT_EXAMPLE_STACK_BYTES, im_bt_example_thread, NULL);
    if (thread == NULL) {
        IM_LOGE("example: failed to create the Bluetooth example thread");
        return -1;
    }

    return 0;
}
