/**
 * @file smart_track_headless_main.c
 * @brief Firmware entry for the headless smart-track application.
 *
 * The SDK core entry initializes pinmux, console and the shell before calling
 * main() from the "main" thread. This entry registers the camera, starts TNPU
 * and the optional UVC gadget, then starts the smart-track detection service.
 * Models and the motor INI are read from the raw smart_track Flash partition
 * by the detection thread, so nothing here touches DFS.
 */
#include <stdio.h>

#include "im_config.h"
#include "im_log.h"
#include "tnpu_base.h"
#include "os/os.h"
#include "smart_track_camera.h"
#if defined(CONFIG_SMART_TRACK_BATTERY)
#include "smart_track_battery.h"
#endif
#if defined(CONFIG_SMART_TRACK_POWER)
#include "smart_track_power.h"
#endif
#include "smart_track_app.h"

#if defined(CONFIG_APP_SMART_TRACK_UVC)
#include <usb/usb.h>
#include "smart_track_uvc.h"
#endif

#if defined(CONFIG_DEBUG_TOOLS_TIME_STATS)
#include "time_statistics.h"
#endif

int main(void)
{
    error_code_t ret;
    int tnpu_ret;

    IM_LOGI("smart track product start");

#if defined(CONFIG_SMART_TRACK_POWER)
    /* Check the power key before initializing the camera and detection. */
    ret = smart_track_power_wait_power_on();
    if (ret != IM_OK) {
        IM_LOGI("smart_track: power-on cancelled ret=%d", (int)ret);
        return (int)ret;
    }
#endif

#if defined(CONFIG_DEBUG_TOOLS_TIME_STATS)
    im_time_stats_init();
#endif

    ret = smart_track_camera_register();
    if (ret != IM_OK) {
        IM_LOGE("smart_track: camera registration failed ret=%d", (int)ret);
        return (int)ret;
    }

    tnpu_ret = tnpu_init();
    if (tnpu_ret != 0) {
        IM_LOGE("smart_track: TNPU init failed ret=%d", tnpu_ret);
        return tnpu_ret;
    }

#if defined(CONFIG_SMART_TRACK_POWER)
    if (smart_track_power_start() != IM_OK) {
        IM_LOGW("smart_track: power key monitor not started");
    }
#endif

#if defined(CONFIG_APP_SMART_TRACK_UVC)
    usb_core_init();
    if (jz_smart_track_uvc_usb_init() != 0) {
        IM_LOGE("smart_track: UVC gadget init failed, run without UVC");
    }
#endif

    if (jz_smart_track_start() != 0) {
        IM_LOGE("smart_track: start failed");
        return -1;
    }

#if defined(CONFIG_SMART_TRACK_BATTERY)
    if (smart_track_battery_start() != IM_OK) {
        IM_LOGW("smart_track: battery monitor not started");
    }
#endif

    IM_LOGI("smart track product running");

    return 0;
}
