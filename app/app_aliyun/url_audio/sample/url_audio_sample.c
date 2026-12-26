/**
 * @file url_audio_sample.c
 * @brief Example of streaming MP3 audio after Wi-Fi connects.
 */

#include <stdio.h>
#include "im_config.h"

#include "im_net_wifi_service.h"

#include "url_audio_sample.h"
#include "url_audio_service.h"
#include "internal/url_audio_common.h"

void app_url_audio_sample(void *user_data)
{
    url_audio_service_t *service;
    url_audio_service_cfg_t cfg;
    url_audio_service_request_t request;

    (void)user_data;

    printf("Starting URL audio sample...\n");
    while (im_net_wifi_service_get_status() != IM_NET_WIFI_STATUS_AVAILABLE) {
        vTaskDelay(pdMS_TO_TICKS(1000));
    }

    url_audio_service_fill_default_cfg(&cfg);
    service = url_audio_service_create(&cfg);
    if (service == NULL) {
        URL_AUDIO_LOG_E("URL audio service create failed");
        return;
    }

    request.url = "https://dashscope.oss-cn-beijing.aliyuncs.com/samples/audio/FreePD_mp3s/Underscoring_mp3/Final%20Step.mp3";
    request.interrupt_policy = URL_AUDIO_INTERRUPT_STOP;
    if (url_audio_service_submit(service, &request) != 0) {
        URL_AUDIO_LOG_E("URL audio sample submit failed");
        url_audio_service_destroy(service);
        return;
    }

    if (url_audio_service_wait_finish(service, 120000) != 0) {
        URL_AUDIO_LOG_E("URL audio sample wait failed");
    }

    vTaskDelay(pdMS_TO_TICKS(1000));
    url_audio_service_destroy(service);
}
