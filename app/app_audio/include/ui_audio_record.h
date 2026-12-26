/**
 * @file ui_audio_record.h
 * @brief Recording page, save and playback tabs, and HMI integration.
 */

#ifndef _UI_AUDIO_RECORD_H
#define _UI_AUDIO_RECORD_H

#include <stdbool.h>
#include "audio_record.h"
#include "hmi_service.h"

#define UI_RECORD_BG_COLOR 0xDDEFF3
#define UI_RECORD_TOP_BAR 0x3B82F6
#define UI_RECORD_TOP_BAR_BTN 0x2563EB
#define UI_RECORD_START_BG 0xf70707
#define UI_RECORD_BTN_BG 0x2196F3

/**
 * @brief Create the recording page.
 * @param parent Parent container.
 * @return Recording page container.
 */
lv_obj_t *create_audio_record(lv_obj_t *parent);

/**
 * @brief Create the recording setup and save tab.
 * @param tabview Parent tab view.
 * @return New tab container.
 */
lv_obj_t *create_record_save_tab(lv_obj_t *tabview);

/**
 * @brief Create the recording search and playback tab.
 * @param tabview Parent tab view.
 * @return New tab container.
 */
lv_obj_t *create_record_play_tab(lv_obj_t *tabview);

/**
 * @brief Update the recording controls in response to a save result.
 * @param type Record command from the HMI message.
 * @param record_msg Recording message payload.
 */
void update_record_btn_status(im_record_cmd_t type, const im_record_message_t *record_msg);

/**
 * @brief Register the recording UI handler with HMI.
 * @return HMI registration result.
 */
int im_ui_audio_record_hmi_register(void);

#endif /* _UI_AUDIO_RECORD_H */
