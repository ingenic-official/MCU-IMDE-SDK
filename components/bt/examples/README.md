# 蓝牙 A2DP 示例（Sink / Source）

中文 | [English](README.en.md)

本目录是一个应用目录（将 `SDK_APP_DIR` 指向它），包含两个示例：

| 示例 | Kconfig | defconfig | 行为 |
| --- | --- | --- | --- |
| 音箱（Sink） | `BT_SERVICE_EXAMPLE_SINK` | `bt_a2dp_sink_example_defconfig` | 手机连接并推流；PCM 通过 IMAF Player 输出到 PWMA |
| 发射端（Source） | `BT_SERVICE_EXAMPLE_SOURCE` | `bt_a2dp_source_example_defconfig` | 扫描经典蓝牙设备，连接耳机/音箱并等待文件命令 |

预编译双模协议栈只有一个 AVDTP 流端点，适配器在初始化另一个角色前会释放它，因此两个角色可以编译到同一固件中。两个 defconfig 仅通过 `WIRELESS_SKW6621_BT_SINK` / `_SOURCE` 选择启动角色，`BT_SERVICE_BUILD_EXAMPLES` 下的选择则选择匹配的示例入口。两个示例共享 `components/bt` 中的能力层；示例本身不包含配置代码。

## 前提条件

- 硬件：SKW6621 模块 + G32S107 EVB。
- 必须先初始化无线驱动：SKW6621 在 Wi-Fi 和蓝牙之间共享 SDIO 传输。`board_wifi_init()` 只注册板级资源；`im_net_wifi_init()` 负责给芯片上电、枚举 SDIO 并注册蓝牙 ops。示例只执行到初始化阶段：不启动 STA，也绝不自动连接 Wi-Fi。
- 链路密钥写入 `/data/bt_link_keys.bin`（需要 DFS；没有文件系统时存储退化为 RAM）。
- 两个角色都使用基础名称 `IM-BT`，身份地址可用时附加公共身份地址，例如 `IM-BT-48:9E:9D:54:DA:FB`。已保存的非空 `bt_name` 会按原样覆盖该名称。调用 `im_bt_service_name_set("")` 可清除它并恢复自动后缀。名称上限为 63 个 UTF-8 字节，独立于 31 字节的扫描结果名称上限。身份就绪前，`im_bt_service_name_get()` 可能只返回 `IM-BT`；它不会仅为获取后缀而启动 Host。

## 构建

在 SDK 根目录执行：

```bash
source tools/imde/env.sh

# Sink speaker
imde -D SDK_APP_DIR=components/bt/examples use-defconfig \
     components/bt/examples/defconfigs/bt_a2dp_sink_example_defconfig \
     --reconfigure
imde build

# Source transmitter
imde -D SDK_APP_DIR=components/bt/examples use-defconfig \
     components/bt/examples/defconfigs/bt_a2dp_source_example_defconfig \
     --reconfigure
imde build
```

`SDK_APP_DIR` 仅在配置阶段生效，并写入 `build/CMakeCache.txt`。切换 defconfig 或示例目录时始终传入 `--reconfigure`。只有当构建日志包含 `SDK application: .../components/bt/examples` 时，才表示选择了该示例。

恢复默认应用：

```bash
imde -D SDK_APP_DIR= use-defconfig <实际板卡和需求对应的 defconfig> --reconfigure
```

## Sink 示例

产品流程：

```text
board_wifi_init()                  board-level power / MSC resources
im_net_wifi_init()                 power up and enumerate SDIO; the wireless driver registers BT ops here
im_af_player_init()                shared Player, 16 kHz mono output
im_bt_service_prepare()            read config, register the key store/audio port; do not power up
im_bt_service_set_role(SINK)       initialize the Sink endpoint/SDP record
im_bt_service_set_enabled(true)    enable Bluetooth and start advertising
  └─ phone pairing/connect/play    vendor A2DP → im_bt_audio_sink → IMAF → PWMA
```

运行时行为：

- 启动后自动启用蓝牙并开始广播；串口打印状态变化 `off → idle → connected → streaming`，播放时每秒打印一次采样率、声道数、音量、数据包计数和 XRUN。
- 手机连接期间自动**停止广播**，断开后恢复（`CONFIG_BT_SERVICE_AUTO_DISCOVERABLE`）。
- 输出格式为 **16 kHz 单声道 S16LE**，与 VOXA 语音算法和 IMAF 示例一致；手机的 44.1/48 kHz 立体声由 Player 的格式转换处理。
- 串口还接受 `bt status` / `bt on` / `bt off` / `bt volume`，用于调试。

替换为自己的音频后端：实现并注册 `im_bt_audio_sink_ops_t`，蓝牙侧代码无需修改：

```c
im_bt_audio_sink_register_ops(&my_ops);
```

注册必须在启用蓝牙之前完成（在首个媒体包到达之前）。内置 IMAF 实现由 `im_bt_service_prepare()` / `im_bt_service_init()` 自动注册。

## Source 示例

产品流程：

```text
board_wifi_init()                  board-level power / MSC resources
im_net_wifi_init()                 power up and enumerate SDIO; the wireless driver registers BT ops
im_bt_service_prepare()            read config, register the key store and event worker
im_bt_service_set_role(SOURCE)     initialize the Source endpoint/SDP record
im_bt_service_set_enabled(true)    enable Bluetooth; Source does not become discoverable
im_bt_service_scan_start(10 s)     Classic inquiry, prints newly found devices every second
  └─ pick one named Audio/Video device (CoD major class 4)
im_bt_service_connect(addr)        worker pairs/encrypts
  └─ LINK_SECURE                   automatically opens A2DP (no playback)
bt play /data/music.wav            file worker → PCM queue → SBC → headset/speaker
```

运行时行为：

- 扫描结果打印为 `example: #1 AA:BB:... rssi=... name=...`；10 秒扫描结束后自动连接（优先 Audio/Video 类设备，否则连接第一个带名称的设备）。
- 连接成功后，串口打印 `state=connected/streaming` 以及协商后的采样率/声道数。
- 该入口不初始化本地 IMAF Player。文件工作线程为 Source PCM 队列解码/转换音频。两个配置及其依赖都会编译；产品切换到 Sink 时必须先准备 Player。
- 如果自动选择的设备不是 A2DP Sink（例如手机），A2DP 建立会失败，串口打印失败状态。这是示例的自动选择策略；产品应按名称/地址/CoD 显式选择目标。
- 要始终连接特定对端，可跳过查询，直接用 6 字节地址调用 `im_bt_service_connect()`。
- 串口同样接受 `bt status` / `bt on` / `bt off`，用于调试。

独立示例没有 GUI。需要组合 Flash/SD 音频库和点击播放功能时，请使用 BT 应用（`SDK_APP_DIR=app`）。其工作线程扫描 `/data/`、`/fs/` 和 `/mscblk1p0/`，最多返回 32 首歌曲；应用 data image 在 `/data/bt_audio/` 下包含一个示例 MP3。独立示例报告 A2DP 就绪后，可使用 `bt play /data/music.wav`、`bt play /mscblk1p0/music.mp3` 或 `bt play /data/voice.pcm 16000 1`。原始 PCM 为 S16LE，默认 16 kHz 单声道。`bt pause`、`bt resume` 和 `bt stop` 控制文件播放。请先准备文件和存储挂载；这些独立示例不捆绑测试音频。应用的 PCM 文件按 16 kHz 单声道 S16LE 解析；其他 PCM 格式需要显式服务 API 或 shell 的采样率/声道参数。

完整 API、身份回退、持久化和排障参考见[服务指南](../../doc/md/BT开发者使用指南_CN.md)及其 [PDF](../../doc/BT开发者使用指南_CN.pdf)。应用生命周期和 UI 说明位于 `app/docs/BT 开发者指南.docx` 及对应 PDF。
