/**
 * @file ui_audio_chat.h
 * @brief Audio chat view lifecycle and speech text updates.
 */

#ifndef _UI_AUDIO_CHAT_H
#define _UI_AUDIO_CHAT_H

#include "lvgl.h"

/**
 * @brief Start a speech message, ending the active message if necessary.
 * @param type 0 for the sender or 1 for the receiver.
 */
void chat_start_speech(uint8_t type);
/**
 * @brief Replace the text of the active message if its type matches.
 * @param type 0 for the sender or 1 for the receiver.
 * @param text Null-terminated replacement text.
 */
void chat_set_speech_text(uint8_t type, const char *text);
/**
 * @brief Append text to the active message if its type matches and space is available.
 * @param type 0 for the sender or 1 for the receiver.
 * @param append_text Null-terminated text to append.
 */
void chat_append_speech_text(uint8_t type, const char *append_text);
/**
 * @brief End the active message without removing its bubble.
 * @param type Type of the message to end: 0 for the sender or 1 for the receiver.
 */
void chat_end_speech(uint8_t type);
/**
 * @brief Update the chat status label.
 * @param status Null-terminated label text, or NULL to display the connecting status.
 */
void chat_update_status_bar(const char *status);
/**
 * @brief Create the chat status and message views.
 * @param orig_page Parent LVGL page.
 */
void chat_ui_init(lv_obj_t *orig_page);
/** @brief Delete the chat view and reset its message state. */
void chat_ui_deinit(void);
/**
 * @brief Display the full streamed text, creating a message if none of the given type is active.
 * @param type 0 for the sender or 1 for the receiver.
 * @param full_text Null-terminated text received so far.
 */
void chat_update_speech_full_text(uint8_t type, const char *full_text);

void chat_test_50_round_dialog();
void chat_test_stream_full_text(void);

#endif /* _UI_AUDIO_CHAT_H */
