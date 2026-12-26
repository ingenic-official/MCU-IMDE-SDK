/**
 * @file ui_audio_event.c
 * @brief Forwarding of Aliyun dialogue events to the Audio chat view.
 */

#include "aliyun.h"
#include "ui_audio_chat.h"
#include "lv_port_lvgl_mutex.h"
#include "ui_audio_language.h"
#include "ui_audio_event.h"

static int g_asr_start = 0; /**< 1 when the next partial ASR event must open a sender message; 0 otherwise. */
static int g_LLM_speech_start = 0; /**< 1 while a partial reply is being displayed; 0 otherwise. */
/** True to allow voice events to update the chat view; false to ignore them. */
static bool g_chat_attached;

static void audio_chat_update_connection(im_aliyun_connection_status_t status)
{
    switch (status) {
    case ALIYUN_CONNECTION_OFFLINE:
        chat_update_status_bar(UI_AUDIO_CHAT_OFFLINE);
        break;
    case ALIYUN_CONNECTION_CONNECTING:
        chat_update_status_bar(UI_AUDIO_CHAT_CONNECTING);
        break;
    case ALIYUN_CONNECTION_CONNECTED:
        chat_update_status_bar(UI_AUDIO_CHAT_CONNECTED);
        break;
    case ALIYUN_CONNECTION_NOT_READY:
    default:
        chat_update_status_bar(UI_AUDIO_CHAT_NOT_READY);
        break;
    }
}

void im_audio_hmi_event_handler(const im_hmi_msg_t *msg)
{
    if (msg == NULL) {
        return;
    }

    /** Hold the LVGL mutex from the attachment check through the UI update to synchronize with page teardown. */
    lv_port_lvgl_mutex_lock();
    if (!g_chat_attached) {
        lv_port_lvgl_mutex_unlock();
        return;
    }

    im_aliyun_connection_status_t status = im_aliyun_get_connection_status();
    if (msg->cmd == ALI_CMD_CONNECTION_CHANGED) {
        audio_chat_update_connection(status);
        lv_port_lvgl_mutex_unlock();
        return;
    }
    /* Late dialog events must not overwrite the offline or reconnecting prompt. */
    if (status != ALIYUN_CONNECTION_CONNECTED) {
        lv_port_lvgl_mutex_unlock();
        return;
    }

    switch (msg->cmd) {
    case ALI_CMD_SPEECH_PREPARE:
        chat_update_status_bar(UI_AUDIO_CHAT_PLEASE_SPEAK);
        g_asr_start = 0;
        g_LLM_speech_start = 0;
        break;
    case ALI_CMD_ASR_START:
        g_asr_start = 1;
        break;
    case ALI_CMD_ASR_INCOMPLETE:
        if (g_asr_start) {
            g_asr_start = 0;
            chat_start_speech(0);
        }
        chat_update_speech_full_text(0, msg->data);
        break;
    case ALI_CMD_ASR_COMPLETE:
        chat_update_speech_full_text(0, msg->data);
        break;
    case ALI_CMD_ASR_END:
        chat_end_speech(0);
        break;
    case ALI_CMD_LLM_INCOMPLETE:
        if (!g_LLM_speech_start) {
            chat_start_speech(1);
            g_LLM_speech_start = 1;
        }
        chat_update_speech_full_text(1, msg->data);
        break;
    case ALI_CMD_LLM_COMPLETE:
        if (!g_LLM_speech_start) {
            chat_start_speech(1);
        }
        chat_update_speech_full_text(1, msg->data);
        chat_end_speech(1);
        g_LLM_speech_start = 0;
        break;
    case ALI_CMD_TTS_END:
        chat_update_status_bar(UI_AUDIO_CHAT_PLEASE_SPEAK);
        break;
    case ALI_CMD_SPEECH_START:
    case ALI_CMD_TTS_START:
    default:
        break;
    }
    lv_port_lvgl_mutex_unlock();
}

void im_audio_hmi_attach(void)
{
    g_asr_start = 0;
    g_LLM_speech_start = 0;
    g_chat_attached = true;
    audio_chat_update_connection(im_aliyun_get_connection_status());
}

void im_audio_hmi_detach(void)
{
    g_chat_attached = false;
}
