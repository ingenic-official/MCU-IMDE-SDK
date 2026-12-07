#ifndef _UI_AUDIO_CHAT_H
#define _UI_AUDIO_CHAT_H

#include "lvgl.h"

void chat_start_speech(uint8_t type);
void chat_set_speech_text(uint8_t type, const char *text);
void chat_append_speech_text(uint8_t type, const char *append_text);
void chat_end_speech(uint8_t type);
void chat_update_status_bar(const char *status);
void chat_ui_init(lv_obj_t *orig_page);
void chat_ui_deinit(void);
/** @brief Replace the current streamed message with the full text received so far. */
void chat_update_speech_full_text(uint8_t type, const char *full_text);

void chat_test_50_round_dialog();
void chat_test_stream_full_text(void);

#endif // _UI_AUDIO_CHAT_H
