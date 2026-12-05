/**
 * @file ui_language_smart_track.h
 * @brief Language strings owned by the smart-track app.
 *
 * Only app_smart_track sources should include this header; the popup button and
 * time-unit strings are kept here too so the app needs no cross-app header.
 */

#ifndef UI_LANGUAGE_SMART_TRACK_H
#define UI_LANGUAGE_SMART_TRACK_H

#include "ui_language_common.h"

#ifdef CONFIG_APPLICATION_LANGUAGE_EN

/* Popup buttons */
    #define UI_GENERAL_BUTTON_OK "OK"
    #define UI_GENERAL_BUTTON_CANCEL "Cancel"

/* Snapshot and search */
    #define UI_RECORD_START_TIME "Start Time"
    #define UI_RECORD_END_TIME "End Time"
    #define UI_SMART_TRACK_CALENDAR_DAY_NAMES {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"}
    #define UI_SMART_TRACK_SEARCH_TIME_ORDER_ERROR "Start time cannot be later than end time"
    #define UI_SMART_TRACK_JPEG_TEXT_LABEL "Tracking info"
    #define UI_RECORD_SEARCH_BTN "Search"
    #define UI_RECORD_DEL_BTN "Delete"
    #define UI_SMART_TRACK_SETTING_TITLE "Smart Track Settings"
    #define UI_SMART_TRACK_DISPLAY_FRAME_SKIP "Display Frame Skip"
    #define UI_SMART_TRACK_SNAP_TITLE "Smart Track Capture"
    #define UI_SMART_TRACK_SNAP_SETTINGS "Capture Settings"
    #define UI_SMART_TRACK_SNAP_TAB_TITLE "pic save"
    #define UI_SMART_TRACK_PIC_SEARCH_TAB_TITLE "pic search"
    #define UI_SMART_TRACK_SNAP_PATH "save path"
    #define UI_SMART_TRACK_SNAP_PATH_FLASH "FLASH"
    #define UI_SMART_TRACK_SNAP_PATH_SD_CARD "SD card"
    #define UI_SMART_TRACK_SNAP_TYPE "pic type"
    #define UI_SMART_TRACK_SNAP_COUNT "pic count"
    #define UI_SMART_TRACK_SNAP_COUNT_HINT "0 means always save"
    #define UI_SMART_TRACK_SNAP_CFG_BTN "save"
    #define UI_SMART_TRACK_SNAP_START_BTN "start"
    #define UI_SMART_TRACK_SNAP_STOP_BTN "stop"
    #define UI_SMART_TRACK_SNAP_FAILED "Capture failed. Check storage."
    #define UI_SMART_TRACK_SEARCH_MODULE "module"
    #define UI_SMART_TRACK_SEARCH_MODULE_SMART_TRACK "smart_track"
    #define UI_SMART_TRACK_SEARCH_TYPE_ALL "ALL"
    #define UI_SMART_TRACK_SEARCH_RESULT "Search Result"
    #define UI_SMART_TRACK_SEARCH_RESULT_EMPTY "No search result"
    #define UI_SMART_TRACK_SEARCH_DOING "Processing..."
    #define UI_SMART_TRACK_SEARCH_FAILED "Search failed"
    #define UI_SMART_TRACK_SEARCH_RESULT_FMT "Total:%u\nJPEG:%u\nNV12:%u"
    #define UI_SMART_TRACK_SEARCH_DELETE_FMT "Deleted:%u\nFailed:%u"
    #define UI_SETTING_TIME_YEAR "Y"
    #define UI_SETTING_TIME_MONTH "M"
    #define UI_SETTING_TIME_DAY "D"
    #define UI_SETTING_TIME_HOUR "H"
    #define UI_SETTING_TIME_MINUTE "Min"

#else

/* Popup buttons */
    #define UI_GENERAL_BUTTON_OK "确 定"
    #define UI_GENERAL_BUTTON_CANCEL "取 消"

/* Snapshot and search */
    #define UI_RECORD_START_TIME "起始时间"
    #define UI_RECORD_END_TIME "结束时间"
    #define UI_SMART_TRACK_CALENDAR_DAY_NAMES {"日", "一", "二", "三", "四", "五", "六"}
    #define UI_SMART_TRACK_SEARCH_TIME_ORDER_ERROR "起始时间不能晚于结束时间"
    #define UI_SMART_TRACK_JPEG_TEXT_LABEL "跟踪信息"
    #define UI_RECORD_SEARCH_BTN "搜索"
    #define UI_RECORD_DEL_BTN "删除"
    #define UI_SMART_TRACK_SETTING_TITLE "云台设置"
    #define UI_SMART_TRACK_DISPLAY_FRAME_SKIP "抽帧间隔"
    #define UI_SMART_TRACK_SNAP_TITLE "云台抓图"
    #define UI_SMART_TRACK_SNAP_SETTINGS "存图设置"
    #define UI_SMART_TRACK_SNAP_TAB_TITLE "图片保存"
    #define UI_SMART_TRACK_PIC_SEARCH_TAB_TITLE "图片查找"
    #define UI_SMART_TRACK_SNAP_PATH "保存路径"
    #define UI_SMART_TRACK_SNAP_PATH_FLASH "FLASH"
    #define UI_SMART_TRACK_SNAP_PATH_SD_CARD "SD卡"
    #define UI_SMART_TRACK_SNAP_TYPE "图片类型"
    #define UI_SMART_TRACK_SNAP_COUNT "保存数量"
    #define UI_SMART_TRACK_SNAP_COUNT_HINT "0表示一直存"
    #define UI_SMART_TRACK_SNAP_CFG_BTN "保存配置"
    #define UI_SMART_TRACK_SNAP_START_BTN "开始存图"
    #define UI_SMART_TRACK_SNAP_STOP_BTN "停止存图"
    #define UI_SMART_TRACK_SNAP_FAILED "存图失败，请检查存储设备"
    #define UI_SMART_TRACK_SEARCH_MODULE "模块"
    #define UI_SMART_TRACK_SEARCH_MODULE_SMART_TRACK "智能跟踪"
    #define UI_SMART_TRACK_SEARCH_TYPE_ALL "全部"
    #define UI_SMART_TRACK_SEARCH_RESULT "查询结果"
    #define UI_SMART_TRACK_SEARCH_RESULT_EMPTY "暂无查询结果"
    #define UI_SMART_TRACK_SEARCH_DOING "处理中..."
    #define UI_SMART_TRACK_SEARCH_FAILED "查询失败"
    #define UI_SMART_TRACK_SEARCH_RESULT_FMT "总数:%u\nJPEG:%u\nNV12:%u"
    #define UI_SMART_TRACK_SEARCH_DELETE_FMT "已删除:%u\n失败:%u"
    #define UI_SETTING_TIME_YEAR "年"
    #define UI_SETTING_TIME_MONTH "月"
    #define UI_SETTING_TIME_DAY "日"
    #define UI_SETTING_TIME_HOUR "时"
    #define UI_SETTING_TIME_MINUTE "分"

#endif

#endif /* UI_LANGUAGE_SMART_TRACK_H */
