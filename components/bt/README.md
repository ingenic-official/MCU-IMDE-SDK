# 蓝牙服务

中文 | [English](README.en.md)

本组件是蓝牙能力层，结构与 BLE 服务类似：驱动边界独立（`im_ble.h` ↔ `im_bt.h`），本层负责配置、持久化和策略。

```text
code/middleware/net/net_adapter/wireless/bt/im_bt.h   驱动抽象
code/devices/wireless/<chip>/im_bt_<chip>.c           驱动适配器
components/bt/                                        能力层（本目录）
app/app_bt/src/bt_app.c                               应用工作线程
app/app_bt/ui/bt_app_page.c                           LVGL 页面
```

## 分层

```text
app UI / shell ───────────────────────────┐
                                          └── im_bt_service_* ── im_bt_* ── ops
A2DP Sink   ── im_bt_audio_sink_* ── IMAF Player ──┘
A2DP Source ── file worker → decode/convert → PCM queue → SBC → peer
        (one role active at a time, swapped by im_bt_service_set_role)
```

- `include/im_bt_service.h`：持久化开关、启动策略和状态访问。shell 命令和应用 HMI 调用该层，绝不直接调用驱动的启用/禁用 ops。
- `include/im_bt_config.h`：`/data/bt_config.json`，包含 `bt_enable`、最近一次成功的 `bt_role`（`"sink"` / `"source"`；缺失或无效时回退到固件默认值），以及可选的 `bt_name`。读写和加锁方式与 `im_net_ble_config` 相同。
- `src/im_bt_link_key_store_file.c`：基于文件的经典蓝牙链路密钥存储（`/data/bt_link_keys.bin`）。控制器驱动的厂商回调进入 `im_bt_skw6621.c` 中的链路密钥 DB 适配器，再由其调用中间件分发器 `im_bt_link_key_store_*`；本组件从 `im_bt_service_init()` 注册文件后端。分发器及其头文件位于中间件中，因此设备层不会链接组件符号。`CONFIG_BT_SERVICE_LINK_KEY_STORE_PERSIST`（默认开启，依赖 DFS）控制是否将绑定信息写入 `/data`；没有 DFS 或关闭该选项时，表仅保存在 RAM 中，配对在下次启动前有效，不执行文件 I/O。
- Source 角色（`CONFIG_BT_SERVICE_AUDIO_SOURCE`，由 `WIRELESS_SKW6621_BT` 与 Sink 一起选择）：`im_bt_service_scan_start/stop/results_get` 驱动经典蓝牙查询，`im_bt_service_connect()` 在服务工作线程上执行配对。后端报告 `IM_BT_EVENT_LINK_SECURE` 后，工作线程打开 A2DP 并等待选择文件。预编译协议栈只有一个 AVDTP 流端点，适配器在初始化另一个角色前释放它，因此两个角色可以存在于同一镜像中。
- `src/im_bt_audio_sink_imaf.c`：基于 IMAF Player 的内置端口（`components/imaf` 中的 `im_af_player_*`）。Player 负责输入队列、格式转换、预填充和欠载策略。应用/板级使用板级输出格式初始化共享 Player；该端口依赖这一点，并为每个 A2DP 会话打开一个流。
- 端口分发器本身（`im_bt_audio_sink_*`）位于中间件中、紧邻 `im_bt.h`，因此蓝牙驱动不会链接组件符号。`im_bt_service_init()` 通过 `im_bt_audio_sink_register_ops()` 注册 IMAF 表；在此之前端口返回 `IM_ERR_NOT_READY`。替换其他音频后端时无需修改蓝牙代码。

## 角色

预编译双模协议栈提供一个 AVDTP 流端点和三个 SDP 记录槽位，但端点会被复用：固件编译两个角色，但一次只注册其中一个。defconfig 只选择出厂默认值；`im_bt_service_set_role()` 在运行时切换，成功的选择会持久化为 `bt_role`。应用子菜单和设备菜单仍共享同一个默认角色选项：

| 角色 | Kconfig 默认值 | 本组件增加的功能 |
| --- | --- | --- |
| Sink | `WIRELESS_SKW6621_BT_SINK` | IMAF 播放端口、AVRCP 音量、自动广播 |
| Source | `WIRELESS_SKW6621_BT_SOURCE` | 查询、连接/配对、已绑定列表、`LINK_SECURE` 后启动 A2DP、点击播放文件 |

`WIRELESS_SKW6621_BT` 同时选择 `BT_SERVICE_AUDIO_SINK` 和 `BT_SERVICE_AUDIO_SOURCE`；这些符号现在表示“已编译该能力”，而不是“当前活动角色”。活动角色请从 `im_bt_status_t.role` 读取。

运行时切换（`im_bt_service_set_role`）是阻塞操作，必须在任务线程中运行。它会停止扫描和媒体、关闭 A2DP/AVRCP 会话、等待链路、配置、扫描和待处理的 SDP 查询全部空闲、注销旧 A2DP SDP 记录并将端点归还池，然后初始化目标角色并恢复之前的启用状态。切换失败时停留在 `IM_BT_ROLE_ERROR`；不会静默回退或重启共享 Host。请求携带会话 generation，因此旧角色排队的连接和播放工作不会执行。BLE、Wi-Fi 和共享 HAL 不受影响。

查询/连接/忘记 API（`im_bt_service_scan_*`、`im_bt_service_connect`、`im_bt_service_forget`、`im_bt_service_bonded_addr_get`）与角色无关；只有自动可发现策略和音频端口属于 Sink 特有功能。

Source 文件控制位于 `im_bt_source_file.h`。`im_bt_service_source_play_file()` 接受 `/data/`、`/fs/` 或 `/mscblk1p0/` 下的 WAV（PCM16 LE）、MP3 或原始 S16LE `.pcm`。原始 PCM 默认为 16 kHz 单声道；`im_bt_service_source_play_pcm_file()` 可显式指定采样率和声道数。当前应用将原始 PCM 固定为 16 kHz 单声道；其他原始格式需要使用显式 API 或 shell 参数。

文件工作线程将单声道/立体声 8..48 kHz 输入解码并转换为协商后的立体声 SBC 采样率；它不占用本地 Player/PWMA。中间件 `im_bt_audio_source_*` 队列在 Host 上非阻塞，最多 8192 个立体声帧，并拒绝过期的生产者 generation。暂停/继续/停止是异步操作。状态包含所选路径、文件状态和最近错误。EOF 保留对端连接；切换角色和关闭功能会取消并等待文件工作线程后再重建配置。

应用的音频库工作线程会递归扫描这三个根目录，排序为扁平列表并最多返回 32 首歌曲。遍历限制为 48 个目录、512 个条目和 4 层子目录。示例 MP3 由 data image 从 `app/app_bt/res/` 部署到 `/data/bt_audio/`；独立组件示例不包含该资源。其他文件请复制到可写存储。新的播放请求会在当前流停止后替换上一个文件。不提供麦克风或音频转发功能。

## 本地名称和身份

Sink 和 Source 共享出厂基础名称 `IM-BT`。未配置名称时，SKW6621 会附加其公共身份地址，例如 `IM-BT-48:9E:9D:54:DA:FB`。当后端身份可用时，`im_bt_service_name_get()` 返回该名称，否则在此之前回退到 `IM-BT`。身份优先来自 EFUSE CHIP_ID，否则来自控制器启动后报告的地址。该后缀既不是 Wi-Fi MAC，也不是 LE 静态随机广播地址。

使用 `char name[IM_BT_LOCAL_NAME_MAX]` 缓冲区（包含 NUL 共 `64` 字节）。`im_bt_service_name_set()` 接受最多 63 个可打印 UTF-8 字节；它先保存值，然后尝试应用到 Host。非空名称按原样使用，不附加后缀。传入 `""` 会在保存时删除 `bt_name` 并恢复自动名称。因此，保存字面量 `"IM-BT"` 会主动禁用自动后缀。保存失败可能使 RAM 已更新而运行中的名称不变。保存成功仍需等待异步 Host 更新和手机重新查询；手机可能缓存名称。

应用在 Sink 模式下显示可编辑名称行。名称在角色之间共享，不会删除绑定信息。经典蓝牙重命名不会重命名 BLE。

未来支持经典蓝牙的 AIC8800 后端可以通过适配 Bluedroid PCM 回调和绑定存储（包括协议栈额外的绑定元数据）复用该服务及这些端口。当前 AIC8800D80 固件和 SDK 配置仅支持 LE；经典蓝牙播放尚未集成或验证。

## 自动广播（Sink）

当对端连接时，保持板卡可发现可让第二部手机继续连接。启用 `CONFIG_BT_SERVICE_AUTO_DISCOVERABLE`（默认开启，仅 Sink）后，服务在链路建立时停止广播，在链路断开时恢复：

```text
LINK_UP   → im_bt_discoverable_set(false)
LINK_DOWN → im_bt_discoverable_set(true)   (only while the radio is enabled)
```

后端通过 `im_bt_ops_t` 的可选 `event_cb_set` 条目报告 `IM_BT_EVENT_LINK_UP/DOWN`；回调在后端 host 任务上运行，因此服务只记录事件，由一个小工作线程发出 `discoverable_set` 调用。不支持事件的后端保持原有广播行为。

手动 `bt discoverable on|off` 命令仍然可用，但下一次链路状态变化会重新应用自动策略。`bt off` 不会被覆盖：服务在停止射频时抑制自动重新广播。

## 示例

`examples/` 为每个入口提供一个固件应用，由 `CONFIG_BT_SERVICE_EXAMPLE_SINK` / `CONFIG_BT_SERVICE_EXAMPLE_SOURCE` 选择。每个示例在启动时通过 `prepare()` + `set_role()` 明确选择角色，然后启用射频，因此持久化的 `bt_role` 不会在背后启动错误角色：

| 示例 | defconfig | 行为 |
| --- | --- | --- |
| Sink 音箱 | `bt_a2dp_sink_example_defconfig` | 手机连接并推流；解码后的 PCM 送入 IMAF/PWMA |
| Source 发射端 | `bt_a2dp_source_example_defconfig` | 扫描 10 秒，连接第一个音频设备，等待 `bt play <path>` |

```bash
imde -D SDK_APP_DIR=components/bt/examples use-defconfig \
     components/bt/examples/defconfigs/bt_a2dp_sink_example_defconfig \
     --reconfigure
imde configure && imde build
```

Source 示例请将 defconfig 替换为 `bt_a2dp_source_example_defconfig`（切换时始终传入 `--reconfigure`）。

Sink 示例展示产品流程：启动 combo 芯片、使用板级输出格式初始化共享 Player、调用 `im_bt_service_prepare()` → `im_bt_service_set_role(IM_BT_ROLE_SINK)` → `im_bt_service_set_enabled(true)`，并在手机推流时记录状态变化。Source 示例则启动芯片、选择 `IM_BT_ROLE_SOURCE`、启用射频、执行查询、选择命名的 Audio/Video 设备并调用 `im_bt_service_connect()`；服务负责配对，在链路加密后打开 A2DP 并等待 `bt play <path>`。两个示例都不包含配置代码：音频和链路策略保留在本组件中。

## Shell

只有一个命令 `bt <action> [args...]`：

```text
bt init | on | off | status | discoverable on|off
bt connect <addr> | disconnect | pair [addr] | forget <addr>
bt volume [0-127]
bt play <path> [pcm_rate pcm_channels] | pause | resume | stop
```

`init`、`on`、`off` 和 `status` 通过服务处理，因此开关会持久化并与应用共享。配置相关操作转发给驱动 ops。该命令由 `CONFIG_MIDDLEWARE_SHELL_CMD_BT` 编译，并要求 `CONFIG_BT_SERVICE`。

## 调试输出

后端调试选项（`CONFIG_WIRELESS_SKW6621_BT_DEBUG`）保留厂商演示跟踪。该选项默认关闭：SKW6621 构建会强制包含 `swtbt_log.h`，从而编译掉演示中的 `printf()` 调用。

独立的 Sink 和 Source 示例有意每秒打印一次流状态（Sink 还包含音频计数器）。这些示例输出独立于厂商调试开关，不属于生产应用的正常日志策略。

## 指南

- [服务开发者指南（中文）](../doc/md/BT开发者使用指南_CN.md) 和 [PDF](../doc/BT开发者使用指南_CN.pdf)。
- [独立示例说明](examples/README.md)。
- 应用集成与交付：`app/docs/BT 开发者指南.docx` 及其 PDF，以及 `app/README.md` / `app/README.en.md`。
