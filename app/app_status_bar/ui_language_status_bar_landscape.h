/* Localized strings for the landscape status bar. */
#ifndef UI_LANGUAGE_STATUS_BAR_LANDSCAPE_H
#define UI_LANGUAGE_STATUS_BAR_LANDSCAPE_H

#include "im_config.h"

#define UI_STATUS_BAR_WIFI_CONNECTED      "Wi-Fi"

#ifdef CONFIG_APPLICATION_LANGUAGE_EN
#define UI_STATUS_BAR_WIFI_DISCONNECTED   "Offline"
#define UI_STATUS_BAR_PANEL_TITLE         "Smart Panel"
#define UI_STATUS_BAR_ASSISTANT_OFFLINE    "AI Assistant: Offline"
#define UI_STATUS_BAR_ASSISTANT_CONNECTING "AI Assistant: Connecting to cloud"
#define UI_STATUS_BAR_ASSISTANT_CONNECTED  "AI Assistant: Please wake me up"
#define UI_STATUS_BAR_ASSISTANT_IN_DIALOG  "AI Assistant: In conversation"
#else
#define UI_STATUS_BAR_WIFI_DISCONNECTED   "未连接"
#define UI_STATUS_BAR_PANEL_TITLE         "智能面板"
#define UI_STATUS_BAR_ASSISTANT_OFFLINE    "AI助手：离线"
#define UI_STATUS_BAR_ASSISTANT_CONNECTING "AI助手：云端连接中"
#define UI_STATUS_BAR_ASSISTANT_CONNECTED  "AI助手：请唤醒我"
#define UI_STATUS_BAR_ASSISTANT_IN_DIALOG  "AI助手：对话中"
#endif

#endif /* UI_LANGUAGE_STATUS_BAR_LANDSCAPE_H */
