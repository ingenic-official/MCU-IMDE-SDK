/**
 * @file im_bt_audio_sink_imaf.h
 * @brief Built-in IMAF Player implementation of the Bluetooth audio port.
 */
#ifndef IM_BT_AUDIO_SINK_IMAF_H
#define IM_BT_AUDIO_SINK_IMAF_H

#include "im_error.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Register the IMAF Player playback port.
 *
 * Called by im_bt_service_prepare() before Bluetooth is enabled. Repeating the
 * call is harmless.
 *
 * @return IM_OK on success
 */
error_code_t im_bt_audio_sink_imaf_register(void);

#ifdef __cplusplus
}
#endif

#endif /* IM_BT_AUDIO_SINK_IMAF_H */
