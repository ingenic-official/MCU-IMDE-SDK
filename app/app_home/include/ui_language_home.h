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
    #define UI_GENERAL_ALL_APPS "All apps"
    #define UI_GENERAL_APPS "Apps"

/* Home panel */
    #define UI_HOME_WEATHER "Weather"
    #define UI_HOME_DASHBOARD "Dashboard"
    #define UI_HOME_CALENDAR "Calendar"
    #define UI_HOME_DESC_ALARM "Manage reminders"
    #define UI_HOME_DESC_WEATHER "Detailed forecast"
    #define UI_HOME_DESC_SETTINGS "Network, display and sound"
    #define UI_HOME_WEEKDAY_SUN "Sun"
    #define UI_HOME_WEEKDAY_MON "Mon"
    #define UI_HOME_WEEKDAY_TUE "Tue"
    #define UI_HOME_WEEKDAY_WED "Wed"
    #define UI_HOME_WEEKDAY_THU "Thu"
    #define UI_HOME_WEEKDAY_FRI "Fri"
    #define UI_HOME_WEEKDAY_SAT "Sat"
    #define UI_HOME_DATE_FORMAT "%02d/%02d  ·  %s"
    #define UI_HOME_TODAY "Today"
    #define UI_HOME_TOMORROW "Tomorrow"
    #define UI_HOME_NEXT_ALARM_FORMAT "Next alarm  %s %02u:%02u"
    #define UI_HOME_NO_UPCOMING_ALARM "No upcoming alarm"
    #define UI_HOME_SET_SYSTEM_TIME "Set the system time"
    #define UI_HOME_LOCAL_TIME "LOCAL TIME"
    #define UI_HOME_FAVORITES "Favorites"
    #define UI_HOME_CLOCK_24H "24H"
    #define UI_HOME_PAGE_OPEN_FAILED "Could not open the page. Please try again."

/* Application names */
    #define UI_APP_NAME_CAM "Camera"
    #define UI_APP_NAME_AUDIO "Audio"
    #define UI_APP_NAME_SETTING "Settings"
    #define UI_APP_NAME_SMART_TRACK "Smart Track"
    #define UI_APP_NAME_SCANCODE "Scan Code"
    #define UI_APP_NAME_TTS "Text Reader"
    #define UI_APP_NAME_BT "Bluetooth"
    #define UI_APP_NAME_CLOCK "Alarm"
    #define UI_APP_NAME_WEATHER_TIME "Weather & time"

#else

/* General */
    #define UI_GENERAL_BACK "返回"
    #define UI_GENERAL_UNSUPPORTED "尚未支持"
    #define UI_GENERAL_ALL_APPS "全部应用"
    #define UI_GENERAL_APPS "应用"

/* 首页面板 */
    #define UI_HOME_WEATHER "天气"
    #define UI_HOME_DASHBOARD "仪表"
    #define UI_HOME_CALENDAR "日历"
    #define UI_HOME_DESC_ALARM "管理提醒"
    #define UI_HOME_DESC_WEATHER "查看详细预报"
    #define UI_HOME_DESC_SETTINGS "网络、亮度与声音"
    #define UI_HOME_WEEKDAY_SUN "星期日"
    #define UI_HOME_WEEKDAY_MON "星期一"
    #define UI_HOME_WEEKDAY_TUE "星期二"
    #define UI_HOME_WEEKDAY_WED "星期三"
    #define UI_HOME_WEEKDAY_THU "星期四"
    #define UI_HOME_WEEKDAY_FRI "星期五"
    #define UI_HOME_WEEKDAY_SAT "星期六"
    #define UI_HOME_DATE_FORMAT "%d月%d日  ·  %s"
    #define UI_HOME_TODAY "今天"
    #define UI_HOME_TOMORROW "明天"
    #define UI_HOME_NEXT_ALARM_FORMAT "下次响铃  %s %02u:%02u"
    #define UI_HOME_NO_UPCOMING_ALARM "下次响铃  未设置"
    #define UI_HOME_SET_SYSTEM_TIME "请先设置时间"
    #define UI_HOME_LOCAL_TIME "本地时间"
    #define UI_HOME_FAVORITES "常用应用"
    #define UI_HOME_CLOCK_24H "24H"
    #define UI_HOME_PAGE_OPEN_FAILED "无法打开页面，请重试。"

/* Application names */
    #define UI_APP_NAME_CAM "相机"
    #define UI_APP_NAME_AUDIO "音频"
    #define UI_APP_NAME_SETTING "设置"
    #define UI_APP_NAME_SMART_TRACK "智能跟踪"
    #define UI_APP_NAME_SCANCODE "扫码"
    #define UI_APP_NAME_TTS "文本朗读"
    #define UI_APP_NAME_BT "蓝牙"
    #define UI_APP_NAME_CLOCK "闹钟"
    #define UI_APP_NAME_WEATHER_TIME "天气与时间"

#endif

#endif /* UI_LANGUAGE_HOME_H */
