/**
 * @file ui_language_home.h
 * @brief Language strings owned by the home app.
 *
 * Only app_home sources should include this header.
 */

#ifndef UI_LANGUAGE_HOME_H
#define UI_LANGUAGE_HOME_H

#include "ui_language_common.h"

#ifdef CONFIG_APPLICATION_LANGUAGE_EN

/* General */
    #define UI_GENERAL_BACK "Back"
    #define UI_GENERAL_UNSUPPORTED "Unsupported"

/* Application names */
    #define UI_APP_NAME_CAM "Camera"
    #define UI_APP_NAME_AUDIO "Audio"
    #define UI_APP_NAME_SETTING "Settings"
    #define UI_APP_NAME_SMART_TRACK "Smart Track"
    #define UI_APP_NAME_SCANCODE "Scan Code"
    #define UI_APP_NAME_TTS "Text Reader"
    #define UI_APP_NAME_BT "Bluetooth"

#else

/* General */
    #define UI_GENERAL_BACK "返回"
    #define UI_GENERAL_UNSUPPORTED "尚未支持"

/* Application names */
    #define UI_APP_NAME_CAM "相机"
    #define UI_APP_NAME_AUDIO "音频"
    #define UI_APP_NAME_SETTING "设置"
    #define UI_APP_NAME_SMART_TRACK "智能跟踪"
    #define UI_APP_NAME_SCANCODE "扫码"
    #define UI_APP_NAME_TTS "文本朗读"
    #define UI_APP_NAME_BT "蓝牙"

#endif

#endif /* UI_LANGUAGE_HOME_H */
