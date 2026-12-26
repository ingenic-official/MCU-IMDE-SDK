# APP 编译与打包

[English](README.en.md) | 中文
快速构建说明：[docs/quick-build.md](docs/quick-build.md)

完整说明：[Markdown](<docs/md/APP 编译与打包指南_CN.md>) · [PDF](<docs/APP 编译与打包指南_CN.pdf>)。

提供两种可选方式：方式一为 app 构建脚本，方式二为 SDK/IMDE 命令。
下方分别列出全部 7 个应用的配置、编译和打包命令。

## 方式一：app 构建脚本

在 `app/` 执行，首次默认应用 `apps`、板卡 `g32s107_evb`，默认 `-j4`：

```bash
./build.sh                # 当前配置增量编译，不打包
./build.sh pack           # 当前应用全部所需镜像，不重新编译源码
./build.sh pack fw        # 仅拼接 SPL 和上次成功编译的固件
./build.sh clean          # 清理产物，保留配置、选择、缓存和备份
./build.sh all            # 当前应用 clean -> compile -> pack，不是遍历所有 APP

./build.sh config uvc     # 选择应用，保留当前板卡；首次使用默认板卡
./build.sh config --board g32s107_evb
./build.sh config tts --board g32s107_evb
./build.sh uvc            # 一键配置、编译和打包，不主动 clean
./build.sh -j8            # 本次改用 8 个并发任务
./build.sh list
./build.sh boards
./build.sh status
./build.sh --help
```

已有选择时无参数和 `all` 沿用当前应用/板卡，不强制恢复默认值。
选择优先级为命令明确指定、上次选择、脚本默认值。板卡预设绑定芯片、BSP、SPL、Flash 和打包参数；
同一芯片的不同板卡分别注册，不将芯片型号等同于板卡。

Windows 使用 `.\build.cmd`，参数相同：

```powershell
.\build.cmd config uvc
.\build.cmd
.\build.cmd pack fw
.\build.cmd all
.\build.cmd clean
```

需要 Python 3.10+、CMake、Ninja 和主机可执行的交叉工具链。
Shell/CMD 只启动 Python，业务逻辑在 `build.py`，不会自动下载工具。

### 共享应用配置与板卡预设

应用只维护一套配置，直接放在 `app/config/`：
`apps_defconfig`、`smart_track_app_defconfig`、`setting_app_defconfig`、
`face_app_defconfig`、`tts_app_defconfig`、`bt_app_defconfig`、`uvc_app_defconfig`。

`APPS` 指向共享应用配置；`BOARDS` 管板卡身份、BSP、SPL、Flash 等默认参数，
不再通过板卡目录查找应用，也不再为不同板卡复制应用配置。

Python 的 `APPS` 是构建预设表，不是组合 `apps` 的模块清单。
`APPS["uvc"]` 与 `APPS["apps"]` 是独立的固件选择：组合 apps 不包含 UVC。
UVC 项用于保留 `./build.sh uvc` 入口；`app_dir="app"` 只是公共工程入口，
实际源文件由配置开关选择，UVC 不启用图形 launcher、设置、跟随、人脸、TTS 和蓝牙音频。

`config` 读取应用配置，在全新 Kconfig 实例中应用板卡硬件参数，
处理 SoC/BSP/Flash/SPL 互斥项，检查依赖，然后生成 `.config` 和派生文件。
源应用配置不写回；旧 `.config` 变化时备份到 `build/app-config-backups/`。
默认并发数为 `DEFAULT_JOBS=4`。

同一份源 defconfig 带 G32S107 EVB、NAND、SPL 等默认值，可直接供原生 IMDE 使用。
方式一按所选 BOARDS 覆盖生成配置，不改源文件；方式二直接读取源默认值，换硬件用 menuconfig。
`app-resolved_defconfig` 仅是方式一保存的配置快照，方式二不需要它。
只修改 Python 的板卡表不会改变方式二；共同默认值有变化时需核对两者一致。
save-defconfig 先保存到新名称并检查差异，不要无意覆盖默认预设。

日常编译保留当前 `.config` 调试设置；显式 `config` 重新生成配置。
Python 预设、源应用配置或 SPL 变化时，要求重新 config，不静默覆盖调试设置。

SoC、核心选择和运行内存暂时留在各应用 defconfig，不在 Python 默认板卡表添加 `kconfig`。
当前仍使用 G32S10/V1、32 MiB 内存，不回退到 Kconfig 的 16 MiB 默认值。
板卡扩展需完成 BSP/硬件适配，再在 `BOARDS` 注册 BSP/SPL/Flash 等参数；
脚本保留可选 `kconfig` 扩展能力，默认不填写，仅自定义方案有需要时使用。
新增应用只增加一份共享 defconfig 和 `APPS` 注册，不给所有板卡复制文件。
`APPS` 仅登记 defconfig、工程入口和资源镜像，不再填写 `requires`。
功能依赖由 defconfig/Kconfig 管理，脚本自动检查明确启用的应用开关是否因依赖被关闭。
板卡表也不再填写 `firmware_target`、`payload`，目标和固件名由内部 V1 构建规则处理。
直接使用 CMake 默认 ALL 会自动拼接 SPL 和 staging；为保持无参数不打包，脚本内部只构建原始固件目标。
FPU/AIE、驱动和文件系统中的应用功能差异仍保留；注册新板卡不等于完成硬件移植。

不单独设置 Python `flash_param_offset`；当前 Kconfig 默认 `0x6800`。
特殊板卡可在 `kconfig` 设置 NAND/NOR 参数块偏移，必须与 Burner 布局一致。

### clean、all 与打包

`clean` 清理编译目标、已知打包镜像、fs/data staging 和成功构建标记；
保留源码、共享配置、当前 `.config`、应用/板卡选择、CMake 缓存、完整配置快照和备份。
不递归删除整个构建目录，无选择记录时不自动配置或清理来源不明的产物。
更换工具链用新 `-B` 目录，不能仅依赖 clean。

切换配置不会删除旧镜像，只编译也不更新旧镜像。
需要完整清理重编用 `config APP` 后执行 `all`。
`pack` 校验成功构建记录、配置、原始固件和 SPL，不重新编译 C 源码。
UVC 不支持 `pack fs/data`。

不同 `-B` 目录仍共用 SDK 根目录 `.config`，不能并发；切换输出目录或方式后重新配置。
当前脚本支持 V1 普通固件，不处理 V0/双核和安全签名镜像。
旧状态保留选择但需重新 config，旧 `--chip`、`chips` 和 `pack firmware` 暂留兼容。
本地遗留旧 UVC 配置不删除，不被当前脚本使用。
无 `build` 子命令，直接执行 `./build.sh`。

## 方式二：SDK/IMDE 命令

在 SDK 根目录执行，纯 IMDE 原生流程，无需方式一：

```bash
source tools/imde/env.sh
imde -D SDK_APP_DIR=app use-defconfig \
    app/config/uvc_app_defconfig --reconfigure
imde build -j 4
```

默认值来自源 defconfig，不读取 Python 的板卡表或状态文件。
其他硬件使用 `imde menuconfig` 配置 BSP、SPL、NAND/NOR 和内存等，再 `imde configure`。
`imde build` 自动拼接 SPL 并刷新 staging，fs/data 镜像仍需按文末各应用命令单独打包。
原生固件打包目标为 `imde build --target g32s10_core_v1_firmware_pack -j 4`；
该目标会按依赖补编译，不承诺完全跳过编译。

SDK 的 use-defconfig/menuconfig/configure/build/clean/fs build 均保留，
不依赖 app 脚本或生成快照。IMDE 编译后不要直接使用方式一的 pack；
返回方式一先重新 config 和编译。两种方式共用 .config，不可并发。

## 默认板卡的产物

| 路径 | 内容 |
| --- | --- |
| `build/artifacts/g32s10_v1.bin` | 原始固件，不含 SPL |
| `build/artifacts/spl_with_zero.bin` | SPL 拼接固件 |
| `build/artifacts/fs.yaffs2` | 资源分区镜像 |
| `build/artifacts/data.yaffs2` | 初始数据分区镜像 |
| `build/fs_image/`、`build/data_image/` | 资源 staging 目录 |

## Runtime partitions

| Partition | Mount point | Contents |
| --- | --- | --- |
| `fs` | `/fs` | Icons, fonts, application resources and algorithm models |
| `data` | `/data` | Persistent settings, face data and captured pictures as required by the selected applications |

Configurations using these partitions need matching entries in the board's
flash partition table. The apps, settings and face presets request automatic
mounting with:

```text
CONFIG_DFS_YAFFS=y
CONFIG_DFS_YAFFS_MOUNT_PARTITION0_NAME="fs"
CONFIG_DFS_YAFFS_MOUNT_PARTITION1_NAME="data"
```

## Module layout and build selection

`app/CMakeLists.txt` dispatches modules using their own configuration switches.
Each module lists its sources explicitly and registers its resources.

| Directory | Build switch | Kconfig location |
| --- | --- | --- |
| `app_launcher/` | Always compiled; `CONFIG_APPLICATION_LAUNCHER` enables graphical startup | Top-level `app/Kconfig` |
| `app_home/` | `CONFIG_APPLICATION_HOME` | Top-level `app/Kconfig` |
| `app_status_bar/` | `CONFIG_APPLICATION_STATUS_BAR` | Top-level `app/Kconfig` |
| `common/ui/` | `CONFIG_APPLICATION_COMMON_UI` | Top-level `app/Kconfig` |
| `app_setting/` | `CONFIG_APPLICATION_SETTING` | `app_setting/Kconfig` |
| `app_smart_track/` | `CONFIG_APP_SMART_TRACK` | `app_smart_track/Kconfig` |
| `app_face/` | `CONFIG_APP_FACE` | `app_face/Kconfig` |
| `app_tts/` | `CONFIG_APP_TTS` | `app_tts/Kconfig` |
| `app_bt/` | `CONFIG_APP_BT` | `app_bt/Kconfig` |
| `app_uvc_uac/` | `CONFIG_APP_UVC_UAC` | `app_uvc_uac/Kconfig` |

The common `app/main.c` calls `im_launcher()`. The launcher calls
`uvc_uac_app_init()` when UVC is enabled; otherwise it starts the board and LVGL
when graphical startup is enabled. After display and input initialization,
the launcher calls `ui_main()` in `app_home/ui_main.c` to initialize fonts and
open the home page. The home module is built with `CONFIG_APPLICATION_HOME`.
Graphical includes and helper functions in the launcher are guarded by the
startup macros so a UVC build does not require them.
`app_uvc_uac/CMakeLists.txt` adds initialization, platform and stream sources;
entry and board support are added once by the container.
The home page selects the status bar and common UI; the status bar can also
select common UI independently. Settings, smart tracking, TTS and Bluetooth select home
navigation; face depends on home navigation. These application modules do
not depend on or automatically enable the launcher.

The supplied graphical application presets explicitly enable the launcher.
When it is disabled, a product entry must initialize the required services,
display and input, and invoke the desired page entry itself.

Font instances, font initialization, screen geometry and page navigation are
implemented in `app_home/ui_main.c`. The `ui.h`, `ui_common.h` and `ui_config.h`
headers keep their original location in `app_launcher/include`. Reusable LVGL
widgets, styles, font utilities and font resource files stay in `common/ui`.
Top-level Kconfig discovers application Kconfig files with
`osource "app/*/Kconfig"`; CMake uses explicit conditional includes.

## Partition registration

Each module's `app_fs.cmake` registers directories with the same function:

```cmake
app_partition_register(fs res home)       # res/ -> /fs/home
app_partition_register(data data .)       # data/ -> /data
app_partition_register(data data setting) # data/ -> /data/setting
```

Arguments are the partition, source directory and destination directory.
Specify `fs` or `data` explicitly. Relative source paths are resolved against
the calling `app_fs.cmake`; absolute source paths are also supported.
Destinations are relative to the selected partition root, with `.` denoting
the root itself. Missing source directories are skipped unless `REQUIRED`
is passed; required directories are copied during the build, and a missing
source fails that copy operation:

```cmake
app_partition_register(fs
    "${SDK_ROOT}/components/algorithm/g32s10/TNPU/multi_obj_det/model"
    smart_track/model REQUIRED)
```

The top-level container owns the registration function and the single
`fs_image` and `data_image` staging targets. During configure, registrations
append copy commands. During build, the targets recreate their staging
directories and copy only the resources of included modules.

## System settings integration

`CONFIG_APPLICATION_SETTING` selects home navigation, HMI and cJSON.
`CONFIG_APPLICATION_SETTING_PAGE` controls the settings UI.
`CONFIG_APPLICATION_SERVICES_WIFI`, `_BLE` and `_TIME` follow the corresponding
service components.

The home page calls `im_setting_ui_create_page()` for the settings entry.
After UI startup, the launcher calls `im_setting_app_init()`, which invokes
the enabled Wi-Fi, BLE and time initialization functions.

`app_setting/res` is staged under `/fs/setting`. Initial JSON configuration
from `app_setting/data` is staged at the `/data` root, including
`net_config.json`, `time_config.json`, `ble_config.json`, `bt_config.json` and
`setting/config/dev_config.json`.

## Bluetooth audio configuration: G32S107 EVB

The Bluetooth audio app has two roles. Both role implementations are compiled
into every build and share the same precompiled dual-mode BTstack
(`libbtstack_swt.a`); the defconfig picks the factory default through
`CONFIG_WIRELESS_SKW6621_BT_SINK` / `CONFIG_WIRELESS_SKW6621_BT_SOURCE`, and
the BT page switches roles at runtime afterwards.

- Sink (`apps_defconfig`): the phone connects to the board and the
  audio plays through the shared IMAF Player into PWMA - the board is a
  speaker.
- Source (`bt_app_defconfig`): the board scans for and
  connects to headphones or a speaker, then sends the file the user selects as
  44.1/48 kHz stereo SBC. Connecting alone never starts audio. The defconfig
  selects system settings, smart tracking and Bluetooth audio with a factory
  A2DP Source role, with the launcher, home page and status bar, but without
  the face application. Select the audio-library entry to list WAV, MP3 and
  PCM files found under `/data/`, `/fs/` and `/mscblk1p0/`, then tap a song.

```bash
source tools/imde/env.sh
imde -D SDK_APP_DIR=app use-defconfig \
    app/config/bt_app_defconfig --reconfigure
imde build
imde fs build --type yaffs2 --source build/fs_image \
    --output build/artifacts/fs.yaffs2 --page-size 2048 --force
imde fs build --type yaffs2 --source build/data_image \
    --output build/artifacts/data.yaffs2 --page-size 2048 --force
```

The persisted role takes precedence over the defconfig's factory default.
The supplied `app_setting/data/bt_config.json` omits `bt_role`, so a fresh
data image uses the selected factory default. The first successful change
writes `bt_role`; repacking firmware does not override an existing saved role.

两种 Classic 角色使用同一出厂名称 `IM-BT-<公共身份地址>`，例如
`IM-BT-48:9E:9D:54:DA:FB`。身份优先从 EFUSE 派生，失败时在控制器启动后读取其地址；
身份尚不可用时可能暂时显示 `IM-BT`。`/data/bt_config.json` 中非空的 `bt_name`
按原样应用，不自动追加后缀；调用 `im_bt_service_name_set("")` 恢复出厂名。
名称最多为 63 个可打印 UTF-8 字节。Sink 页面提供“设备名称”编辑行；Classic 改名
不修改 BLE 名称，也不删除已配对记录。

App 接入、编译交付和上板试听见
[`docs/BT 开发者指南.docx`](<docs/BT 开发者指南.docx>) 及
[`docs/BT 开发者指南.pdf`](<docs/BT 开发者指南.pdf>)；完整服务参考见 SDK 工作区的
`components/doc/md/BT开发者使用指南_CN.md` 及 `components/doc/` 下的同名 PDF
（更新日期：2026-11-30）。
厂商 `swtbt_stack_*` 为协议定位入口，原厂 `swtbt_stack_audio` 协调器未加入当前
SDK 固件。现有接入差异见 SDK 根目录下
`code/devices/wireless/skw6621/bt_demo/SDK接入现状.md`。


## Bluetooth audio and BLE provisioning

BLE provisioning lives in system settings. Classic Bluetooth audio (the
A2DP speaker) is a separate home-page application
(`app/app_bt/`, `CONFIG_APP_BT`). Both use the same dual-mode BTstack.

`apps_defconfig` enables both Bluetooth paths:

```text
CONFIG_WIRELESS_SKW6621_BLE=y        # BLE provisioning
CONFIG_WIRELESS_SKW6621_BT=y         # Classic Bluetooth
CONFIG_WIRELESS_SKW6621_BT_SINK=y    # Phone -> PWMA speaker
CONFIG_MIDDLEWARE_BT=y
CONFIG_BT_SERVICE=y
CONFIG_BT_SERVICE_AUDIO_SINK=y
CONFIG_MIDDLEWARE_AUDIO_CORE=y
CONFIG_IMAF=y / IMAF_PLAYER / IMAF_FORMAT_CONVERT
CONFIG_APPLICATION_SERVICES_BLE=y
CONFIG_APP_BT=y
```

Both roles are compiled. The prebuilt stack provides one AVDTP stream
endpoint and three SDP record slots, but the adapter releases the endpoint
before initializing the other role, so the BT page switches roles at runtime.
The defconfig selects the factory default through
`CONFIG_WIRELESS_SKW6621_BT_SINK` / `_SOURCE`, also available under
Devices / Wireless Devices in the SKW6621 role choice. The application
switch `CONFIG_APP_BT` selects home navigation rather than the launcher.
The last successful switch is stored as `bt_role` in `/data/bt_config.json`
and restored on the next entry and after a reboot:

- Sink default (`apps_defconfig`): a phone connects to the board,
  which acts as a speaker.
- Source default (`bt_app_defconfig`): the board scans for
  and connects to headphones or a speaker, then sends the file selected by
  the user as 44.1/48 kHz stereo SBC. Connecting alone never starts audio.

Either default can be switched from the BT page's "Receive (Sink)" /
"Send (Source)" buttons. Both application defconfigs compile the Sink and
Source code, SBC encoder and decoder together.

Both roles share the dual-mode BTstack (`libbtstack_swt.a`); the separate
`libswtble.a` library has been removed.

- `WIRELESS_SKW6621_BT` enables the Classic audio/pairing path and registers
  `im_bt_ops_t`.
- `WIRELESS_SKW6621_BLE` enables provisioning on the same host, installing
  its ATT database and LE advertising. Enabling BLE alone does not initialize
  Classic Bluetooth.
- The settings Bluetooth page controls BLE provisioning. Classic audio is
  controlled by the home-page Bluetooth application.
- The status bar Bluetooth icon is active when either BLE or Classic
  Bluetooth is enabled.

The prebuilt library's `btstack_config.h` sets
`MAX_NR_HCI_CONNECTIONS=1`. A Classic link and an LE connection therefore
cannot coexist; advertising itself is not affected by this limit.

Bluetooth application lifecycle (`app_bt/src/bt_app.c`):

- On entry, after tapping the home-page Bluetooth icon, the worker calls
  `board_wifi_init()` and `im_net_wifi_init()` to bring up the shared SDIO
  transport. This is idempotent if Wi-Fi already initialized it. The worker
  then calls `im_bt_service_prepare()` and applies the persisted `bt_role`.
  Switching to Sink first calls `im_af_player_init()` with 16 kHz mono and
  format conversion, matching the VOXA pipeline; the Player resamples and
  downmixes other A2DP source formats. Finally,
  `im_bt_service_set_enabled(true)` enables Bluetooth.
- Runtime role switches run on the worker, never in the LVGL callback. The
  page disables repeated switches and scan/connect controls while the status
  reports `SWITCHING`. A failed switch stays in the error state; it does not
  silently restore the previous role.
- On exit with Back, `im_bt_service_set_enabled(false)` stops advertising and
  disconnects. The worker waits for A2DP to release its stream, then calls
  `im_af_player_deinit()`, retrying `BUSY` until timeout.
- Source does not initialize the local IMAF Player: its file worker uses the
  IMAF decoder/converter and feeds a bounded PCM queue to the Bluetooth Host.
  The page provides a Scan button, inquiry results and
  a bonded-device list. Selecting a device starts pairing/connection. Once
  the link is encrypted, A2DP opens and waits for a file selection. Bonded entries
  provide Forget. The board is not discoverable/connectable as a Source,
  and BLE provisioning advertising pauses when a Classic link is established.
- 曲库工作线程统一递归扫描 `/data/`、`/fs/` 和 `/mscblk1p0/`，生成按文件名排序的
  扁平列表；最多 32 首、48 个目录、512 个目录项和四层子目录，跳过隐藏项。
  WAV 支持 8～48 kHz 的 PCM16 LE 单/双声道，MP3 由解码器识别格式。当前页面把
  裸 `.pcm` 固定按 16 kHz、单声道 S16LE 处理，没有 PCM 格式选择器；其他格式须用
  `im_bt_service_source_play_pcm_file()` 或 shell 的采样率/声道参数。
  App 的 data 镜像会把 `app_bt/res/` 示例 MP3 打包到 `/data/bt_audio/`；独立组件
  示例不包含该资源。支持暂停、继续、停止；自然结束保留连接，再点另一首会提交
  替换请求并等旧流停止。换角色和 Back 会取消文件线程，LVGL/Host 不读音乐文件。
- Classic 链路存在或正在收尾时显示“断开连接”。断开是异步请求，应等 `link_busy`
  清零再判断清理完成。“忘记设备”会先停止扫描，必要时先断开，待后端空闲再删除 bond。
- The settings Sound page also calls `im_af_player_init(NULL)` and
  `im_af_player_deinit()`. Audio applications own the IMAF configuration and
  lifecycle; the board layer handles hardware only.
- Application switching is asynchronous: the BT worker may still be waiting
  for stream closure after the UI exits. Opening settings immediately after
  leaving BT can therefore cause interference. Shared audio ownership
  management remains future work.
- The Bluetooth application has no internal on/off switch: entry enables it
  and exit disables it. Each transition persists `bt_enable` in
  `/data/bt_config.json`.
- The settings Sound slider acquires the Player on entry and releases it on
  exit, so normal application use does not occupy the decoder concurrently.

Before the Wi-Fi driver registers the BT backend, `im_bt_service_init()` and
`im_bt_service_prepare()` return `IM_ERR_NOT_READY`. The worker calls them
after `im_net_wifi_init()`, so the backend is normally ready on entry.

Configuration file `/data/bt_config.json`:

```json
{
    "bt_enable": 1,
    "bt_role": "sink"
}
```

`bt_role` is the last successful mode. A missing or invalid value uses the
defconfig's factory default. A save failure keeps the newly applied mode but
reports "Mode changed; save failed" instead of a protocol error.

## 所有 APP：方式一的编译与打包命令

以下命令在 `app/` 执行，使用当前板卡；首次默认 `g32s107_evb`，默认 4 个并发任务。
可先运行 `./build.sh config --board g32s107_evb` 选择板卡。
Windows 将每条命令中的 `./build.sh` 替换为 `.\build.cmd`，参数不变。

`config` 仅配置，不编译；无参数只编译；`all` 是当前应用清理、编译、打包，不是编译所有 APP。
每个应用下面的“仅编译后分项打包”和“完整重编打包”是两条可选流程，不必重复执行。

### apps：默认组合应用

配置文件：`app/config/apps_defconfig`。

仅编译后分项打包：

```bash
./build.sh config apps
./build.sh
./build.sh pack fw
./build.sh pack fs
./build.sh pack data
```

上面的分项打包也可用一条 `./build.sh pack` 生成当前应用全部所需镜像。

完整重编打包：

```bash
./build.sh config apps
./build.sh all
```

不主动 clean 的一键配置、编译、打包：

```bash
./build.sh apps
```

### smart_track：智能跟随

配置文件：`app/config/smart_track_app_defconfig`。

仅编译后分项打包：

```bash
./build.sh config smart_track
./build.sh
./build.sh pack fw
./build.sh pack fs
```

上面的分项打包也可用一条 `./build.sh pack` 生成当前应用全部所需镜像。

完整重编打包：

```bash
./build.sh config smart_track
./build.sh all
```

不主动 clean 的一键配置、编译、打包：

```bash
./build.sh smart_track
```

### setting：系统设置

配置文件：`app/config/setting_app_defconfig`。

仅编译后分项打包：

```bash
./build.sh config setting
./build.sh
./build.sh pack fw
./build.sh pack fs
./build.sh pack data
```

上面的分项打包也可用一条 `./build.sh pack` 生成当前应用全部所需镜像。

完整重编打包：

```bash
./build.sh config setting
./build.sh all
```

不主动 clean 的一键配置、编译、打包：

```bash
./build.sh setting
```

### face：人脸应用

配置文件：`app/config/face_app_defconfig`。

仅编译后分项打包：

```bash
./build.sh config face
./build.sh
./build.sh pack fw
./build.sh pack fs
./build.sh pack data
```

上面的分项打包也可用一条 `./build.sh pack` 生成当前应用全部所需镜像。

完整重编打包：

```bash
./build.sh config face
./build.sh all
```

不主动 clean 的一键配置、编译、打包：

```bash
./build.sh face
```

`face` 的 `data` 可能只有少量初始内容；不要用它覆盖设备已有的人脸库或持久化设置。

### tts：文本朗读

配置文件：`app/config/tts_app_defconfig`。

仅编译后分项打包：

```bash
./build.sh config tts
./build.sh
./build.sh pack fw
./build.sh pack fs
./build.sh pack data
```

上面的分项打包也可用一条 `./build.sh pack` 生成当前应用全部所需镜像。

完整重编打包：

```bash
./build.sh config tts
./build.sh all
```

不主动 clean 的一键配置、编译、打包：

```bash
./build.sh tts
```

### bt：蓝牙音频（出厂 Source）

配置文件：`app/config/bt_app_defconfig`。该预设保留远端的设置、智能跟随和蓝牙音频，
出厂为 A2DP Source；`apps_defconfig` 则包含人脸、TTS 和蓝牙音频，出厂为 Sink。
两个角色均会编译，页面可切换，持久化的 bt_role 优先于出厂默认值。

仅编译后分项打包：

```bash
./build.sh config bt
./build.sh
./build.sh pack fw
./build.sh pack fs
./build.sh pack data
```

也可用 `./build.sh pack` 一次生成全部所需镜像。完整重编打包：

```bash
./build.sh config bt
./build.sh all
```

不主动 clean 的一键配置、编译、打包：

```bash
./build.sh bt
```

### uvc：USB 摄像头

配置文件：`app/config/uvc_app_defconfig`。

仅编译后分项打包：

```bash
./build.sh config uvc
./build.sh
./build.sh pack fw
```

上面的分项打包也可用一条 `./build.sh pack` 生成当前应用全部所需镜像。

完整重编打包：

```bash
./build.sh config uvc
./build.sh all
```

不主动 clean 的一键配置、编译、打包：

```bash
./build.sh uvc
```

UVC 只需要固件，不支持 `pack fs/data`。

## 所有 APP：方式二的编译与打包命令

以下命令在 SDK 根目录（`app/` 的上一级）执行，完整使用 IMDE 原生配置、编译和打包接口。
不需要先执行方式一，也不依赖其选择记录、生成快照或成功构建状态。
全部源 defconfig 默认采用 G32S107 EVB、NAND、32 MiB V1 内存和匹配 SPL。

每个新 Bash 终端先运行：

```bash
source tools/imde/env.sh
```

Windows PowerShell 使用 `. .\tools\imde\env.ps1` 初始化。
后续使用同样的 `imde` 参数，Bash 的反斜杠续行请合并成一行。
Windows 的 menuconfig 需要 SDK 版本匹配的 windows-curses 支持。

### 原生选择硬件、仅编译、清理和固件打包

默认硬件直接使用源 defconfig，无需额外选择。
需要换板卡、SPL、Flash 时，在任一应用 `use-defconfig --reconfigure` 后执行：

```bash
imde menuconfig
imde -D SDK_APP_DIR=app configure
```

在菜单中核对：

- Board Support Package：启用 BSP，选择实际板卡。
- SoC / Firmware Packaging：启用 SPL 拼接，选择匹配的 SPL 或自定义路径。
- SFC Middleware：选择 NAND/NOR，并检查 Burner 参数块偏移。
- V1 Run Memory 和文件系统：核对实际内存、分区、挂载方式和页大小。

必须完成该板卡实际 BSP 和设备适配；menuconfig 不会自动移植硬件。
重新 use-defconfig 会恢复该源文件的默认值，不保留先前菜单修改。
永久保存可执行 `imde save-defconfig <name>`，确认实际输出位置后再使用新配置。
此命令默认写入 SDK 的 `config/`，不会自动更新 app 的源预设。

以下是可分别使用的操作，不是一组需要连续执行的命令：

```bash
# Compile only: no SPL concatenation or resource staging.
imde -D SDK_APP_DIR=app build --target g32s10_core_v1_firmware_bin -j 4

# Firmware packaging target.
imde build --target g32s10_core_v1_firmware_pack -j 4

# Refresh only the required resource staging.
imde build --target fs_image -j 4
imde build --target data_image -j 4

# Clean CMake/Ninja outputs.
imde clean
```

固件打包目标按 CMake 依赖执行：已有最新原始固件时只需拼接，
依赖发生变化或缺失时会先重新编译，不能理解为严格不编译的独立打包工具。
`imde build -j 4` 的默认构建已包含固件打包及 fs/data staging，
但不生成文件系统镜像，仍需下方各应用列出的 `imde fs build`。

`imde clean` 不等价于方式一对额外 fs/data 镜像和 staging 的清理。
需要完整重编时，在 use-defconfig 后执行 clean，再执行各应用的 build 和文件系统打包。
切换应用后重新生成所需镜像，不把旧镜像当作本次产物。
自定义输出目录时，给 use-defconfig/configure/build/clean 均加相同的全局参数
`--no-preset -B build/custom`，并修改 fs 命令的 source/output 路径。

### apps：默认组合应用

原生选择配置、编译和打包：

```bash
imde -D SDK_APP_DIR=app use-defconfig app/config/apps_defconfig --reconfigure
imde build -j 4

imde fs build --type yaffs2 --source build/fs_image --output build/artifacts/fs.yaffs2 --page-size 2048 --force

imde fs build --type yaffs2 --source build/data_image --output build/artifacts/data.yaffs2 --page-size 2048 --force
```

### smart_track：智能跟随

原生选择配置、编译和打包：

```bash
imde -D SDK_APP_DIR=app use-defconfig \
    app/config/smart_track_app_defconfig --reconfigure
imde build -j 4

imde fs build --type yaffs2 --source build/fs_image \
    --output build/artifacts/fs.yaffs2 --page-size 2048 --force
```

### setting：系统设置

原生选择配置、编译和打包：

```bash
imde -D SDK_APP_DIR=app use-defconfig \
    app/config/setting_app_defconfig --reconfigure
imde build -j 4

imde fs build --type yaffs2 --source build/fs_image \
    --output build/artifacts/fs.yaffs2 --page-size 2048 --force

imde fs build --type yaffs2 --source build/data_image \
    --output build/artifacts/data.yaffs2 --page-size 2048 --force
```

### face：人脸应用

原生选择配置、编译和打包：

```bash
imde -D SDK_APP_DIR=app use-defconfig \
    app/config/face_app_defconfig --reconfigure
imde build -j 4

imde fs build --type yaffs2 --source build/fs_image \
    --output build/artifacts/fs.yaffs2 --page-size 2048 --force

imde fs build --type yaffs2 --source build/data_image \
    --output build/artifacts/data.yaffs2 --page-size 2048 --force
```

### tts：文本朗读

原生选择配置、编译和打包：

```bash
imde -D SDK_APP_DIR=app use-defconfig \
    app/config/tts_app_defconfig --reconfigure
imde build -j 4

imde fs build --type yaffs2 --source build/fs_image \
    --output build/artifacts/fs.yaffs2 --page-size 2048 --force

imde fs build --type yaffs2 --source build/data_image \
    --output build/artifacts/data.yaffs2 --page-size 2048 --force
```

### bt：蓝牙音频（出厂 Source）

原生选择配置、编译和打包：

```bash
imde -D SDK_APP_DIR=app use-defconfig \
    app/config/bt_app_defconfig --reconfigure
imde build -j 4

imde fs build --type yaffs2 --source build/fs_image \
    --output build/artifacts/fs.yaffs2 --page-size 2048 --force

imde fs build --type yaffs2 --source build/data_image \
    --output build/artifacts/data.yaffs2 --page-size 2048 --force
```

### uvc：USB 摄像头

原生选择配置、编译和打包：

```bash
imde -D SDK_APP_DIR=app use-defconfig \
    app/config/uvc_app_defconfig --reconfigure
imde build -j 4
```

UVC 是独立固件，不包含图形应用，不需要 fs/data；默认构建后已生成 SPL 拼接固件。

两种方式生成的 data 均为初始数据镜像，不是现有设备的数据备份。
烧录前核对分区布局，避免覆盖设备的人脸库、设置、照片等持久化数据。
2048 字节页大小只适用于当前 NAND 方案，更换 Flash 时同步调整。
face、TTS、smart_track 依赖匹配的算法组件与模型，编译成功不代表硬件和算法已完成验证。
