/**
 * @file main.c
 * @brief Self-contained WiFi middleware startup example.
 */

#include <stdint.h>
#include "board_wifi.h"
#include "im_error.h"
#include "im_log.h"
#include "im_net_wifi.h"
#include "os/thread.h"

#define WIFI_BRINGUP_THREAD_STACK_BYTES (16U * 1024U)

static void *s_wifi_bringup_result;

static error_code_t wifi_bringup(void)
{
    error_code_t ret;

    ret = net_wifi_board_init();
    if (ret != IM_OK) {
        return ret;
    }

    ret = im_net_wifi_init();
    if (ret != IM_OK) {
        IM_LOGE("network: WiFi init failed ret=%d", (int)ret);
        return ret;
    }

    ret = im_net_wifi_start();
    if (ret != IM_OK) {
        IM_LOGE("network: WiFi start failed ret=%d", (int)ret);
        return ret;
    }

    return IM_OK;
}

static void wifi_bringup_thread_entry(void *data)
{
    (void)data;
    s_wifi_bringup_result = (void *)(uintptr_t)wifi_bringup();
}

int main(void)
{
    thread_ptr_t thread;

    thread = os_thread_create("wifi_bringup",
                           WIFI_BRINGUP_THREAD_STACK_BYTES,
                           wifi_bringup_thread_entry,
                           NULL);
    if (thread == NULL) {
        IM_LOGE("network: failed to create WiFi bring-up thread");
        return -1;
    }
    if (os_thread_join(thread, NULL) != 0) {
        IM_LOGE("network: WiFi bring-up thread join failed");
        return -1;
    }

    return (int)(uintptr_t)s_wifi_bringup_result;
}
