/**
 * @file im_bt_a2dp_source_example.c
 * @brief How an application makes the board an A2DP Source.
 *
 * The product flow:
 *
 *   1. bring the combo chip up -- the Bluetooth driver shares its SDIO
 *      transport with Wi-Fi, so board_wifi_init() registers the board power
 *      and MSC resources and im_net_wifi_init() powers/enumerates the chip
 *      and lets the wireless driver publish both its Wi-Fi and Bluetooth
 *      operation tables
 *   2. start the Bluetooth capability layer and enable the radio; a Source
 *      does not become discoverable, it initiates the link itself
 *   3. run a Classic inquiry and print the devices found
 *   4. connect to the first device that advertised a name (fall back to the
 *      first result). The service pairs on its worker and, once the link is
 *      encrypted, opens A2DP. Playback starts only after choosing a file
 *   5. log the state transitions while the stream runs
 *
 * The GUI application under app/app_bt offers file browsing and click-to-play.
 * This console example accepts `bt play /data/music.wav` after A2DP is ready.
 *
 * To connect to a fixed peer instead of scanning, call
 * im_bt_service_connect() with the stored 6-byte address and skip the
 * inquiry. Both roles are compiled; this entry point explicitly starts as
 * Source. A product can release the single SEP and switch to Sink at runtime,
 * after preparing the Player needed by that role.
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include "im_bt_service.h"
#include "im_error.h"
#include "im_log.h"
#include "im_net_wifi.h"
#include "os/thread.h"

#include "board_wifi.h"
#include "im_bt_a2dp_source_example.h"

#define IM_BT_EXAMPLE_STACK_BYTES (12U * 1024U)
#define IM_BT_EXAMPLE_TICK_MS 1000U
#define IM_BT_EXAMPLE_POLL_MS 500U
#define IM_BT_EXAMPLE_INIT_RETRY_MS 100U
#define IM_BT_EXAMPLE_INIT_RETRIES 100U
#define IM_BT_EXAMPLE_SCAN_MS 10000U
#define IM_BT_EXAMPLE_SCAN_MAX 16U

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

static void im_bt_example_addr_string(const uint8_t *addr, char *buf, size_t len)
{
    (void)snprintf(buf, len, "%02X:%02X:%02X:%02X:%02X:%02X", (unsigned)addr[0], (unsigned)addr[1],
                   (unsigned)addr[2], (unsigned)addr[3], (unsigned)addr[4], (unsigned)addr[5]);
}

static error_code_t im_bt_example_start_service(void)
{
    uint32_t attempt;
    error_code_t ret;

    for (attempt = 0U; attempt < IM_BT_EXAMPLE_INIT_RETRIES; attempt++) {
        ret = im_bt_service_prepare();
        if (ret == IM_OK) {
            return im_bt_service_set_role(IM_BT_ROLE_SOURCE);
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

static uint32_t im_bt_example_scan(im_bt_scan_result_t *results, uint32_t capacity)
{
    uint32_t count = 0U;
    uint32_t shown = 0U;
    uint32_t poll;
    error_code_t ret;

    ret = im_bt_service_scan_start(IM_BT_EXAMPLE_SCAN_MS);
    if (ret != IM_OK) {
        IM_LOGE("example: scan start failed: %d", (int)ret);
        return 0U;
    }
    IM_LOGI("example: scanning for %u ms", IM_BT_EXAMPLE_SCAN_MS);

    for (poll = 0U; poll < (IM_BT_EXAMPLE_SCAN_MS / IM_BT_EXAMPLE_POLL_MS); poll++) {
        os_msleep(IM_BT_EXAMPLE_POLL_MS);
        if (im_bt_service_scan_results_get(results, capacity, &count) != IM_OK) {
            continue;
        }
        if (count > capacity) {
            count = capacity;
        }
        for (; shown < count; shown++) {
            char addr[24];

            im_bt_example_addr_string(results[shown].addr, addr, sizeof(addr));
            IM_LOGI("example: #%lu %s rssi=%d name=%s", (unsigned long)(shown + 1U), addr,
                    results[shown].rssi_valid ? (int)results[shown].rssi : 0,
                    (results[shown].name[0] != '\0') ? results[shown].name : "(not in EIR)");
        }
    }

    /* The inquiry may already have finished by itself; stop is harmless. */
    (void)im_bt_service_scan_stop();
    return count;
}

/* Prefer a named Audio/Video device (major class 4): that is what a Source
 * can actually stream to. Phones are usually class 2 (phone) and cannot act
 * as a sink. Fall back to the first named device, then to the first result. */
static uint32_t im_bt_example_pick(const im_bt_scan_result_t *results, uint32_t count)
{
    uint32_t i;

    for (i = 0U; i < count; i++) {
        if ((results[i].name[0] != '\0') &&
            (((results[i].class_of_device >> 8U) & 0x1fU) == 0x04U)) {
            return i;
        }
    }
    for (i = 0U; i < count; i++) {
        if (results[i].name[0] != '\0') {
            return i;
        }
    }
    return 0U;
}

static void im_bt_example_monitor(void)
{
    im_bt_status_t status;
    im_bt_state_t last_state = IM_BT_STATE_OFF;
    bool file_hint_shown = false;

    while (1) {
        if (im_bt_service_get_status(&status) != IM_OK) {
            os_msleep(IM_BT_EXAMPLE_TICK_MS);
            continue;
        }

        if (status.state != last_state) {
            char peer[24];

            last_state = status.state;
            if (status.peer_valid) {
                im_bt_example_addr_string(status.peer, peer, sizeof(peer));
            } else {
                (void)snprintf(peer, sizeof(peer), "-");
            }
            IM_LOGI("example: state=%s peer=%s", im_bt_example_state_name(status.state), peer);
        }

        if (status.streaming) {
            IM_LOGI("example: streaming %lu Hz %u ch", (unsigned long)status.sample_rate_hz,
                    (unsigned)status.channels);
        }
        if (status.a2dp_ready && !status.streaming && !file_hint_shown) {
            IM_LOGI("example: ready; use bt play /data/music.wav (WAV/MP3)");
            file_hint_shown = true;
        }

        os_msleep(IM_BT_EXAMPLE_TICK_MS);
    }
}

static void im_bt_example_thread(void *data)
{
    im_bt_scan_result_t results[IM_BT_EXAMPLE_SCAN_MAX];
    char peer[24];
    uint32_t count;
    uint32_t pick;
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

    IM_LOGI("example: Bluetooth on; scanning for an A2DP sink");

    count = im_bt_example_scan(results, IM_BT_EXAMPLE_SCAN_MAX);
    if (count == 0U) {
        IM_LOGW("example: no device found; reset the board to scan again");
        return;
    }

    pick = im_bt_example_pick(results, count);
    im_bt_example_addr_string(results[pick].addr, peer, sizeof(peer));
    IM_LOGI("example: connecting to %s (%s)", peer,
            (results[pick].name[0] != '\0') ? results[pick].name : "no name");

    ret = im_bt_service_connect(results[pick].addr);
    if (ret != IM_OK) {
        IM_LOGE("example: connect request rejected: %d", (int)ret);
        return;
    }

    im_bt_example_monitor();
}

int im_bt_a2dp_source_example_start(void)
{
    thread_ptr_t thread;

    thread = os_thread_create("bt_example", IM_BT_EXAMPLE_STACK_BYTES, im_bt_example_thread, NULL);
    if (thread == NULL) {
        IM_LOGE("example: failed to create the Bluetooth example thread");
        return -1;
    }

    return 0;
}
