#include "aliyun.h"
#include "hmi_service.h"
#include "im_log.h"
#include "ui_audio_chat.h"
#include "lv_port_lvgl_mutex.h"
#include "ui_audio_language.h"

static int g_asr_start = 0;
static int g_LLM_speech_start = 0;

/**
 * @brief UI handler for Aliyun voice events
 */
static void im_audio_hmi_event_handler(const im_hmi_msg_t *msg)
{
    if (!msg) {
        IM_LOGE("msg is null! \n");
        return;
    }

    IM_LOGD("[TEST] UI handler called for msg type: %d %d\n", msg->msg_type, msg->cmd);

    switch (msg->cmd) {
        case ALI_CMD_SPEECH_PREPARE:
            lv_port_lvgl_mutex_lock();
            chat_update_status_bar(UI_AUDIO_CHAT_PLEASE_SPEAK);
            g_asr_start = 0;
            g_LLM_speech_start = 0;
            lv_port_lvgl_mutex_unlock();
            break;
        case ALI_CMD_SPEECH_START:
            break;
        case ALI_CMD_ASR_START:
            g_asr_start = 1;
            IM_LOGD("ALI_CMD_ASR_START \n");
            break;
        case ALI_CMD_ASR_INCOMPLETE:
            IM_LOGD("ALI_CMD_ASR_INCOMPLETE data:%s\n", msg->data);
            lv_port_lvgl_mutex_lock();
            if(g_asr_start) {
                g_asr_start = 0;
                chat_start_speech(0);
            }
            chat_update_speech_full_text(0, msg->data);
            lv_port_lvgl_mutex_unlock();
            break;
        case ALI_CMD_ASR_COMPLETE:
            IM_LOGD("ALI_CMD_ASR_COMPLETE data:%s\n", msg->data);
            lv_port_lvgl_mutex_lock();
            chat_update_speech_full_text(0, msg->data);
            lv_port_lvgl_mutex_unlock();
            break;
        case ALI_CMD_ASR_END:
            IM_LOGI("ALI_CMD_ASR_END \n");
            lv_port_lvgl_mutex_lock();
            chat_end_speech(0);
            lv_port_lvgl_mutex_unlock();
            break;
        case ALI_CMD_LLM_INCOMPLETE:
            IM_LOGD("ALI_CMD_LLM_INCOMPLETE data:%s\n", msg->data);
            if(g_LLM_speech_start == 0) {
                lv_port_lvgl_mutex_lock();
                chat_start_speech(1);
                lv_port_lvgl_mutex_unlock();
                g_LLM_speech_start = 1;
            }
            lv_port_lvgl_mutex_lock();
            chat_update_speech_full_text(1, msg->data);
            lv_port_lvgl_mutex_unlock();
            break;
        case ALI_CMD_LLM_COMPLETE:
            IM_LOGD("ALI_CMD_LLM_COMPLETE data:%s\n", msg->data);
            if(g_LLM_speech_start == 0) {
                lv_port_lvgl_mutex_lock();
                chat_start_speech(1);
                lv_port_lvgl_mutex_unlock();
            }
            lv_port_lvgl_mutex_lock();
            chat_update_speech_full_text(1, msg->data);
            chat_end_speech(1);
            lv_port_lvgl_mutex_unlock();
            g_LLM_speech_start = 0;
            break;
        case ALI_CMD_TTS_START:
            break;
        case ALI_CMD_TTS_END:
            lv_port_lvgl_mutex_lock();
            chat_update_status_bar(UI_AUDIO_CHAT_PLEASE_SPEAK);
            lv_port_lvgl_mutex_unlock();
            break;
        default:
            IM_LOGD("not support,cmd:0x%X\n", msg->cmd);
            break;
    }

    return;
}

/**
 * @brief Register the Aliyun voice UI handler with HMI
 * @return 0 on success, -1 on failure
 */
int im_audio_hmi_register(void)
{
    // Step 1: register the handler
    int ret = im_hmi_register_ui_handler(IM_HMI_CMD_AUDIO, im_audio_hmi_event_handler, "hmi_audio");
    if (ret != 0) {
        IM_LOGE("[TEST] Register UI handler failed!\n");
        return -1;
    }

    IM_LOGD("[TEST] New registered msg process success!\n");
    return 0;
}
