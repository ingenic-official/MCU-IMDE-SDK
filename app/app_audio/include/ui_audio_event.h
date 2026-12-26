/**
 * @file ui_audio_event.h
 * @brief Routing of voice dialogue events to the Audio chat view.
 */

#ifndef _UI_AUDIO_EVENT_H
#define _UI_AUDIO_EVENT_H

#include "hmi_service.h"
#include "im_config.h"

#ifdef CONFIG_COMPONENT_ALIYUN_SDK
/**
 * @brief Handle an event forwarded by the application voice UI dispatcher.
 * @param msg HMI voice event to process while the Audio chat view is attached.
 */
void im_audio_hmi_event_handler(const im_hmi_msg_t *msg);

/** @brief Enable voice event updates from the Audio page in the LVGL context. */
void im_audio_hmi_attach(void);
/** @brief Disable voice event updates from the Audio page in the LVGL context. */
void im_audio_hmi_detach(void);
#else
/**
 * @brief Ignore voice dialogue events when the Aliyun SDK is disabled.
 * @param msg Unused HMI event.
 */
static inline void im_audio_hmi_event_handler(const im_hmi_msg_t *msg)
{
    (void)msg;
}
#endif

#endif
