/**
 * @file bt_app_language.h
 * @brief Language strings owned by the Bluetooth app.
 *
 * Only app_bt sources should include this header.
 */

#ifndef IM_BT_APP_LANGUAGE_H
#define IM_BT_APP_LANGUAGE_H

#include "ui_language_common.h"

#ifdef CONFIG_APPLICATION_LANGUAGE_EN

#define UI_BT_APP_TITLE "Bluetooth"
#define UI_BT_APP_BACK "Back"
#define UI_BT_APP_HINT "Pair from your phone's Bluetooth list"
#define UI_BT_APP_STATE "State"
#define UI_BT_APP_PEER "Peer"
#define UI_BT_APP_STREAM "Stream"
#define UI_BT_APP_NAME "Device name"
#define UI_BT_APP_NAME_HINT "Name"
#define UI_BT_APP_NAME_HINT_FMT "Bluetooth name: %s"
#define UI_BT_APP_STARTING "Starting..."
#define UI_BT_APP_SWITCHING "Switching..."
#define UI_BT_APP_SINK_MODE "Receive mode"
#define UI_BT_APP_SOURCE_MODE "Send mode"
#define UI_BT_APP_SAVE_FAILED "Mode changed; save failed"
#define UI_BT_APP_BLE_BUSY "Release the BLE connection first"
#define UI_BT_APP_STOPPING "Stopping..."
#define UI_BT_APP_ERROR "Error"
#define UI_BT_APP_OFF "Off"
#define UI_BT_APP_IDLE "Waiting for phone"
#define UI_BT_APP_CONNECTED "Connected"
#define UI_BT_APP_PLAYING "Playing"
#define UI_BT_APP_NONE "-"

/* A2DP Source role */
#define UI_BT_APP_SCAN "Scan"
#define UI_BT_APP_PAIRED "Paired"
#define UI_BT_APP_SCAN_RESULTS "Scan results"
#define UI_BT_APP_SCANNING "Scanning..."
#define UI_BT_APP_SCAN_HINT "Pick a paired device or scan for new ones"
#define UI_BT_APP_NO_DEVICES "No devices found"
#define UI_BT_APP_FORGET "Forget"
#define UI_BT_APP_CONNECTING "Connecting..."
#define UI_BT_APP_SOURCE_IDLE "Waiting"
#define UI_BT_APP_STREAMING "Sending"
#define UI_BT_APP_FILES "Files"
#define UI_BT_APP_FILE_PICK "Choose a file"
#define UI_BT_APP_DISCONNECT "Disconnect"
#define UI_BT_APP_PAIRED_TITLE "Paired devices"
#define UI_BT_APP_AVAILABLE "Available devices"
#define UI_BT_APP_STOP "Stop"
#define UI_BT_APP_PAUSE "Pause"
#define UI_BT_APP_RESUME "Resume"
#define UI_BT_APP_UP "Up"
#define UI_BT_APP_NEXT "Next"
#define UI_BT_APP_CONNECT_FIRST "Connect headphones/speaker first"
#define UI_BT_APP_FILE_LOADING "Loading..."
#define UI_BT_APP_FILE_DONE "Finished"
#define UI_BT_APP_FILE_ERROR "File/playback error"
#define UI_BT_APP_FILE_EMPTY "No WAV/MP3/PCM files"
#define UI_BT_APP_STORAGE_ERROR "Storage unavailable"

#else

#define UI_BT_APP_TITLE "蓝牙"
#define UI_BT_APP_BACK "返回"
#define UI_BT_APP_HINT "从手机的蓝牙列表中配对连接"
#define UI_BT_APP_STATE "状态"
#define UI_BT_APP_PEER "对端"
#define UI_BT_APP_STREAM "音频"
#define UI_BT_APP_NAME "设备名称"
#define UI_BT_APP_NAME_HINT "名称"
#define UI_BT_APP_NAME_HINT_FMT "蓝牙名称：%s"
#define UI_BT_APP_STARTING "正在启动..."
#define UI_BT_APP_SWITCHING "正在切换..."
#define UI_BT_APP_SINK_MODE "接收模式"
#define UI_BT_APP_SOURCE_MODE "发送模式"
#define UI_BT_APP_SAVE_FAILED "模式已切换，保存失败"
#define UI_BT_APP_BLE_BUSY "请先断开 BLE 连接"
#define UI_BT_APP_STOPPING "正在关闭..."
#define UI_BT_APP_ERROR "异常"
#define UI_BT_APP_OFF "已关闭"
#define UI_BT_APP_IDLE "等待手机连接"
#define UI_BT_APP_CONNECTED "已连接"
#define UI_BT_APP_PLAYING "播放中"
#define UI_BT_APP_NONE "-"

/* A2DP Source role */
#define UI_BT_APP_SCAN "扫描"
#define UI_BT_APP_PAIRED "已配对"
#define UI_BT_APP_SCAN_RESULTS "扫描结果"
#define UI_BT_APP_SCANNING "正在扫描..."
#define UI_BT_APP_SCAN_HINT "选择已配对设备，或扫描新设备"
#define UI_BT_APP_NO_DEVICES "未发现设备"
#define UI_BT_APP_FORGET "忘记"
#define UI_BT_APP_CONNECTING "连接中..."
#define UI_BT_APP_SOURCE_IDLE "待连接"
#define UI_BT_APP_STREAMING "发射中"
#define UI_BT_APP_FILES "文件"
#define UI_BT_APP_FILE_PICK "播放文件选择"
#define UI_BT_APP_DISCONNECT "断开连接"
#define UI_BT_APP_PAIRED_TITLE "已配对设备"
#define UI_BT_APP_AVAILABLE "可用设备"
#define UI_BT_APP_STOP "停止"
#define UI_BT_APP_PAUSE "暂停"
#define UI_BT_APP_RESUME "继续"
#define UI_BT_APP_UP "上级"
#define UI_BT_APP_NEXT "下页"
#define UI_BT_APP_CONNECT_FIRST "请先连接耳机或音箱"
#define UI_BT_APP_FILE_LOADING "正在加载..."
#define UI_BT_APP_FILE_DONE "播放完成"
#define UI_BT_APP_FILE_ERROR "文件或播放异常"
#define UI_BT_APP_FILE_EMPTY "没有 WAV/MP3/PCM 文件"
#define UI_BT_APP_STORAGE_ERROR "存储未就绪"

#endif

#endif /* IM_BT_APP_LANGUAGE_H */
