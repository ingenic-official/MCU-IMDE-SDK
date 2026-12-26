/**
 * @file ui_audio_language.h
 * @brief Localized strings for the Audio settings, recording, and chat views.
 *
 * Include this header only in Audio application sources.
 */

#ifndef UI_LANGUAGE_AUDIO_H
#define UI_LANGUAGE_AUDIO_H

#include "ui_language_common.h"

#ifdef CONFIG_APPLICATION_LANGUAGE_EN

/** @name Audio settings */
/** @{ */
/** @} */
    #define UI_AUDIO_SETTING_TITLE "Audio Setting"
    #define UI_AUDIO_PLAY_VOLUME "Play Volume"
    #define UI_AUDIO_CAP_VOLUME "Capture Volume"
    #define UI_AUDIO_KWS_THRESHOLD "KWS Recognition Threshold"
    #define UI_AUDIO_KWS_RESPONSE "KWS Response Switch"

/** @name Recording */
/** @{ */
/** @} */
    #define UI_AUDIO_RECORD_TITLE "Record"
    #define UI_AUDIO_SAVE_TAB_TITLE "Record Save"
    #define UI_RECORD_PLAY_TAB_TITLE "Record Play"
    #define UI_AUDIO_CAP_MODE "Audio Cap"
    #define UI_AUDIO_LOOP_MODE "Audio Loop"
    #define UI_AUDIO_VALID_MODE "Audio Valid"
    #define UI_AUDIO_VALID_FOR_VI_MODE "Audio Valid for VI"
    #define UI_AUDIO_DURATION_LABEL "Duration(s)"
    #define UI_AUDIO_SAVE_PATH "Save Path"
    #define UI_AUDIO_SAVE_CFG_BTN "Save"
    #define UI_AUDIO_START_BTN "Start"
    #define UI_AUDIO_STOP_BTN "Stop"

/** @name Chat */
/** @{ */
/** @} */
    #define UI_AUDIO_CHAT_NOT_READY "Not initialized"
    #define UI_AUDIO_CHAT_OFFLINE "Offline"
    #define UI_AUDIO_CHAT_CONNECTING "Connecting to cloud"
    #define UI_AUDIO_CHAT_CONNECTED "AI Assistant: Please wake me up"
    #define UI_AUDIO_CHAT_SPEAKING "Speaking"
    #define UI_AUDIO_CHAT_LISTENING "Listening"
    #define UI_AUDIO_CHAT_PLEASE_SPEAK "Please speak"

/** @name Record list */
/** @{ */
/** @} */
    #define UI_RECORD_FILE_LIST "File List"
    #define UI_RECORD_PATH_FLASH "FLASH"
    #define UI_RECORD_PATH_SD_CARD "SD Card"
    #define UI_RECORD_START_TIME "Start Time"
    #define UI_RECORD_END_TIME "End Time"
    #define UI_RECORD_SEARCH_BTN "Search"
    #define UI_RECORD_DEL_BTN "Delete"

/** @name Popup buttons */
/** @{ */
/** @} */
    #define UI_GENERAL_BUTTON_OK "OK"
    #define UI_GENERAL_BUTTON_CANCEL "Cancel"

/** @name Date/time picker units */
/** @{ */
/** @} */
    #define UI_SETTING_TIME_YEAR "Y"
    #define UI_SETTING_TIME_MONTH "M"
    #define UI_SETTING_TIME_DAY "D"
    #define UI_SETTING_TIME_HOUR "H"
    #define UI_SETTING_TIME_MINUTE "Min"

#else

/** @name Audio settings */
/** @{ */
/** @} */
    #define UI_AUDIO_SETTING_TITLE "音频设置"
    #define UI_AUDIO_PLAY_VOLUME "播放音量"
    #define UI_AUDIO_CAP_VOLUME "录音音量"
    #define UI_AUDIO_KWS_THRESHOLD "KWS识别阈值"
    #define UI_AUDIO_KWS_RESPONSE "KWS应答音开关"

/** @name Recording */
/** @{ */
/** @} */
    #define UI_AUDIO_RECORD_TITLE "录音"
    #define UI_AUDIO_SAVE_TAB_TITLE "录音保存"
    #define UI_RECORD_PLAY_TAB_TITLE "录音播放"
    #define UI_AUDIO_CAP_MODE "原始音频"
    #define UI_AUDIO_LOOP_MODE "回采音频"
    #define UI_AUDIO_VALID_MODE "处理后的音频"
    #define UI_AUDIO_VALID_FOR_VI_MODE "处理后的音频(VI/KWS)"
    #define UI_AUDIO_DURATION_LABEL "录音时长(秒)"
    #define UI_AUDIO_SAVE_PATH "保存路径"
    #define UI_AUDIO_SAVE_CFG_BTN "保存配置"
    #define UI_AUDIO_START_BTN "开始录音"
    #define UI_AUDIO_STOP_BTN "停止录音"

/** @name Chat */
/** @{ */
/** @} */
    #define UI_AUDIO_CHAT_NOT_READY "未初始化"
    #define UI_AUDIO_CHAT_OFFLINE "离线"
    #define UI_AUDIO_CHAT_CONNECTING "云端连接中"
    #define UI_AUDIO_CHAT_CONNECTED "AI助手：请唤醒我"
    #define UI_AUDIO_CHAT_SPEAKING "说话中..."
    #define UI_AUDIO_CHAT_LISTENING "收听中..."
    #define UI_AUDIO_CHAT_PLEASE_SPEAK "请说话..."

/** @name Record list */
/** @{ */
/** @} */
    #define UI_RECORD_FILE_LIST "文件列表"
    #define UI_RECORD_PATH_FLASH "FLASH"
    #define UI_RECORD_PATH_SD_CARD "SD卡"
    #define UI_RECORD_START_TIME "起始时间"
    #define UI_RECORD_END_TIME "结束时间"
    #define UI_RECORD_SEARCH_BTN "搜索"
    #define UI_RECORD_DEL_BTN "删除"

/** @name Popup buttons */
/** @{ */
/** @} */
    #define UI_GENERAL_BUTTON_OK "确 定"
    #define UI_GENERAL_BUTTON_CANCEL "取 消"

/** @name Date/time picker units */
/** @{ */
/** @} */
    #define UI_SETTING_TIME_YEAR "年"
    #define UI_SETTING_TIME_MONTH "月"
    #define UI_SETTING_TIME_DAY "日"
    #define UI_SETTING_TIME_HOUR "时"
    #define UI_SETTING_TIME_MINUTE "分"

#endif

#endif /* UI_LANGUAGE_AUDIO_H */
