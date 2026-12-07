#ifndef UI_AUDIO_SETTING_H
#define UI_AUDIO_SETTING_H
#include "im_audio_cfg.h"
#include "jz_lvgl_common.h"
#include "ui_common.h"
#include "ui_config.h"
#include "jz_lvgl_style.h"
#include "ui_audio_language.h"

/** @brief Audio settings layout dimensions. */
#define AUDIO_SETTING_ROW_WIDTH_PCT      95    /**< Row width as a percentage. */

lv_obj_t *create_audio_setting(lv_obj_t *parent);

#endif // UI_AUDIO_SETTING_H
