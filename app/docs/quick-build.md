# 应用构建指南

中文 | [English](quick-build.en.md)

完整指南：[../README.md](../README.md) / [../README.en.md](../README.en.md)

所有命令均在 SDK 工程根目录执行，即 `app/` 的上一级目录。每个命令块都包含新终端的环境初始化。

## Apps 配置：G32S107 EVB

`g32s107_evb_apps_defconfig` 选择系统设置、智能跟踪、人脸应用和 TTS 文本阅读器，并包含启动器、主页和状态栏。系统设置在可用时包含 Wi-Fi、BLE 配网和时间服务。

```bash
source tools/imde/env.sh
imde -D SDK_APP_DIR=app use-defconfig \
    app/config/g32s10/g32s107_evb_apps_defconfig --reconfigure
imde build
imde fs build --type yaffs2 --source build/fs_image \
    --output build/artifacts/fs.yaffs2 --page-size 2048 --force
imde fs build --type yaffs2 --source build/data_image \
    --output build/artifacts/data.yaffs2 --page-size 2048 --force
```

人脸支持需要匹配的 `components` 检出，其中定义了 `COMPONENT_ALGORITHM_FACE`，并在 `components/algorithm/g32s10/TNPU/face/model` 提供库和模型目录。没有该组件定义时，即使 defconfig 请求，Kconfig 也会关闭 `APP_FACE`。在把成功构建视为人脸验证之前，请检查解析后的配置。

## TTS 文本阅读器配置：G32S107 EVB

`g32s107_evb_tts_app_defconfig` 选择文本阅读器、启动器、主页和状态栏。它需要匹配的 `components` 检出，提供 `COMPONENT_ALGORITHM_TTS`、TTS 头文件/库和 `components/algorithm/g32s10/TNPU/tts/model`。

```bash
source tools/imde/env.sh
imde -D SDK_APP_DIR=app use-defconfig \
    app/config/g32s10/g32s107_evb_tts_app_defconfig --reconfigure
imde build
imde fs build --type yaffs2 --source build/fs_image \
    --output build/artifacts/fs.yaffs2 --page-size 2048 --force
imde fs build --type yaffs2 --source build/data_image \
    --output build/artifacts/data.yaffs2 --page-size 2048 --force
```

TTS 图标和模型部署到 `/fs/tts/pic` 和 `/fs/tts/models`；示例文本部署到 `/data/tts/text`。缺失的算法资源必须由匹配的组件检出提供，不能静默忽略。

## 系统设置配置：G32S107 EVB

`g32s107_evb_setting_app_defconfig` 选择系统设置、启动器、主页和状态栏。智能跟踪关闭。需要同时构建资源镜像和初始持久化设置镜像。

```bash
source tools/imde/env.sh
imde -D SDK_APP_DIR=app use-defconfig \
    app/config/g32s10/g32s107_evb_setting_app_defconfig --reconfigure
imde build
imde fs build --type yaffs2 --source build/fs_image \
    --output build/artifacts/fs.yaffs2 --page-size 2048 --force
imde fs build --type yaffs2 --source build/data_image \
    --output build/artifacts/data.yaffs2 --page-size 2048 --force
```

## 智能跟踪配置：G32S107 EVB

`g32s107_evb_smart_track_app_defconfig` 选择智能跟踪、启动器、主页和状态栏。资源镜像包含来自 `components/algorithm/g32s10/TNPU/multi_obj_det/model` 的检测模型。该配置不部署初始系统设置，因此这里只打包资源镜像。

```bash
source tools/imde/env.sh
imde -D SDK_APP_DIR=app use-defconfig \
    app/config/g32s10/g32s107_evb_smart_track_app_defconfig --reconfigure
imde build
imde fs build --type yaffs2 --source build/fs_image \
    --output build/artifacts/fs.yaffs2 --page-size 2048 --force
```

## 人脸应用配置：G32S107 EVB

`g32s107_evb_face_app_defconfig` 选择人脸识别和活体检测、启动器、主页和状态栏。系统设置和智能跟踪关闭。请使用上面描述的匹配人脸组件检出。

```bash
source tools/imde/env.sh
imde -D SDK_APP_DIR=app use-defconfig \
    app/config/g32s10/g32s107_evb_face_app_defconfig --reconfigure
imde build
imde fs build --type yaffs2 --source build/fs_image \
    --output build/artifacts/fs.yaffs2 --page-size 2048 --force
```

人脸资源部署到 `/fs/video`，人脸模型部署到 `/fs/face_model`。构建还会以运行时名称部署 GC0308 调优文件。该配置挂载可写 `/data` 分区但不启用 `app_setting`，因此不部署设置 JSON 文件。请按板卡 Flash 布局配置可写分区。

## UVC 配置：G32S107 EVB

`g32s107_evb_uvc_app_defconfig` 选择带板级 pinmux 的 G32S107 EVB、32 MiB V1 运行内存和 EVB NAND SPL。它启用 CIM1 上的 GC0308、IMVF 相机/JPEGE 后端、图像缓冲、USB0 外设模式和 UVC gadget。启动器、主页、状态栏、系统设置、智能跟踪和人脸应用均关闭。

```bash
source tools/imde/env.sh
imde -D SDK_APP_DIR=app use-defconfig \
    app/config/g32s10/g32s107_evb_uvc_app_defconfig --reconfigure
imde build
```

共享的 `app/main.c` 调用启动器；当 `CONFIG_APP_UVC_CAMERA` 启用时，启动器调用 `uvc_app_init()`。关闭图形应用后，UVC 不需要它们的文件系统镜像，因此无需执行 `imde fs build`。SPL 为 `code/soc/g32s10/spl/g32s107ezqc-spl-sfcnand-800-250-uart0_withoutHS.bin`，Flash 中间件使用 NAND，参数块位于 `0x6800`。

## MicroPython 配置：G32S107 EVB

MicroPython 预设运行 [micropython_app/README.md](../micropython_app/README.md) 中描述的脚本。构建前请先按该文档准备 MicroPython 源码包。

```bash
source tools/imde/env.sh
imde -D SDK_APP_DIR=app use-defconfig \
    app/config/micropython_app_defconfig --reconfigure
imde build
imde fs build --type yaffs2 --source build/data_image \
    --output build/artifacts/data.yaffs2 --page-size 2048 --force
```

构建会把脚本部署到 `build/data_image/micropython`。将 `build/artifacts/data.yaffs2` 烧录到 `data` 分区，应用即可读取 `/data/micropython/*.py`。

## 日常构建和配置修改

每个新终端执行一次 `source tools/imde/env.sh`，然后运行 `imde build` 重新构建当前配置。更改资源或初始设置后，请重复上面的对应文件系统打包命令。

`SDK_APP_DIR` 在配置阶段选择，并保存在 `build/CMakeCache.txt` 中。图形应用、UVC 和 MicroPython 构建均使用 `SDK_APP_DIR=app`。启动器通过 `CONFIG_APPLICATION_LAUNCHER` 和 `CONFIG_APP_UVC_CAMERA` 选择启动路径；两者同时启用时 UVC 优先。如果旧构建缓存仍指向 `app/uvc_app`，请使用 `SDK_APP_DIR=app` 重新配置。关闭图形启动时，`CONFIG_APPLICATION_MICROPYTHON` 通过同一共享入口选择 `app_micropython()`。其任务负责平台初始化；Kconfig 阻止它与 UVC 同时启用。

修改 Kconfig、切换 defconfig、编辑 CMake 文件或修改应用的 `app_fs.cmake` 后，请重新配置：

```bash
imde -D SDK_APP_DIR=app configure
```

每个应用的 `CMakeLists.txt` 显式列出源文件。添加或删除 `.c` 文件时，需要更新该列表。新增应用目录还需要在顶层 CMake 分发列表中添加条目。已注册资源目录内的变更会在下一次构建时自动复制，无需修改注册。

将 defconfig 视为权威配置。使用 `imde save-defconfig` 保存预期配置修改；不要提交生成的 `.config` 文件。

## 构建产物

| 路径 | 内容 |
| --- | --- |
| `build/artifacts/g32s10_v1.bin` | 不含 SPL 的固件载荷 |
| `build/artifacts/spl_with_zero.bin` | 启用 `FIRMWARE_PREPEND_SPL` 时，SPL 加固件载荷 |
| `build/artifacts/g32s10_v1.elf` | 带符号的固件 ELF |
| `build/artifacts/g32s10_v1.map` | 链接映射 |
| `build/fs_image/` | `fs` 分区的资源暂存目录 |
| `build/data_image/` | 初始持久化数据和 MicroPython 脚本暂存目录 |
| `build/artifacts/fs.yaffs2` | 打包后的资源镜像 |
| `build/artifacts/data.yaffs2` | 打包后的初始数据镜像 |

打包示例使用 2048 字节 NAND 页。请将页大小和分区布局与实际板卡匹配。`imde build` 会暂存目录；显式 `imde fs build` 命令创建文件系统镜像。

## 运行时分区

| 分区 | 挂载点 | 内容 |
| --- | --- | --- |
| `fs` | `/fs` | 图标、字体、应用资源和算法模型 |
| `data` | `/data` | 所选应用需要的持久化设置、人脸数据、MicroPython 脚本和拍摄图片 |

使用这些分区的配置需要在板级 Flash 分区表中有对应条目。apps、settings 和 face 预设通过以下配置请求自动挂载：

```text
CONFIG_DFS_YAFFS=y
CONFIG_DFS_YAFFS_MOUNT_PARTITION0_NAME="fs"
CONFIG_DFS_YAFFS_MOUNT_PARTITION1_NAME="data"
```

## 模块布局和构建选择

`app/CMakeLists.txt` 使用各模块自己的配置开关进行分发。每个模块显式列出源文件并注册资源。

| 目录 | 构建开关 | Kconfig 位置 |
| --- | --- | --- |
| `app_launcher/` | 始终编译；`CONFIG_APPLICATION_LAUNCHER` 启用图形启动 | 顶层 `app/Kconfig` |
| `app_home/` | `CONFIG_APPLICATION_HOME` | 顶层 `app/Kconfig` |
| `app_status_bar/` | `CONFIG_APPLICATION_STATUS_BAR` | 顶层 `app/Kconfig` |
| `common/ui/` | `CONFIG_APPLICATION_COMMON_UI` | 顶层 `app/Kconfig` |
| `app_setting/` | `CONFIG_APPLICATION_SETTING` | `app_setting/Kconfig` |
| `app_smart_track/` | `CONFIG_APP_SMART_TRACK` | `app_smart_track/Kconfig` |
| `app_face/` | `CONFIG_APP_FACE` | `app_face/Kconfig` |
| `app_tts/` | `CONFIG_APP_TTS` | `app_tts/Kconfig` |
| `uvc_app/` | `CONFIG_APP_UVC_CAMERA` | `uvc_app/Kconfig` |
| `micropython_app/` | `CONFIG_APPLICATION_MICROPYTHON` | 顶层 `app/Kconfig` |

共享的 `app/main.c` 调用 `im_launcher()`。启用 UVC 时启动器调用 `uvc_app_init()`；否则在启用图形启动时启动板卡和 LVGL。显示和输入初始化后，启动器调用 `app_home/ui_main.c` 中的 `ui_main()` 初始化字体并打开主页。主页模块由 `CONFIG_APPLICATION_HOME` 构建。启动器中的图形头文件和辅助函数由启动宏保护，因此 UVC 构建不需要它们。

`uvc_app/CMakeLists.txt` 添加初始化、平台和流源文件；入口和板级支持由容器添加一次。主页选择状态栏和公共 UI；状态栏也可独立选择公共 UI。设置、智能跟踪和 TTS 选择主页导航；人脸依赖主页导航。这些应用模块不依赖启动器，也不会自动启用启动器。

随附的图形应用预设显式启用启动器。禁用启动器时，产品入口必须自行初始化所需服务、显示和输入，并调用所需页面入口。

字体实例、字体初始化、屏幕几何和页面导航在 `app_home/ui_main.c` 中实现。`ui.h`、`ui_common.h` 和 `ui_config.h` 保留在 `app_launcher/include` 的原位置。可复用 LVGL 控件、样式、字体工具和字体资源文件保留在 `common/ui`。顶层 Kconfig 使用 `osource "app/*/Kconfig"` 发现应用 Kconfig；CMake 使用显式条件包含。

## 分区注册

每个模块的 `app_fs.cmake` 使用同一函数注册目录：

```cmake
app_partition_register(fs res home)       # res/ -> /fs/home
app_partition_register(data data .)       # data/ -> /data
app_partition_register(data data setting) # data/ -> /data/setting
```

参数为分区、源目录和目的目录。必须显式指定 `fs` 或 `data`。相对源路径相对于调用它的 `app_fs.cmake` 解析；也支持绝对源路径。目的路径相对于所选分区根目录，`.` 表示根目录本身。除非传入 `REQUIRED`，缺失的源目录会被跳过；必需目录在构建时复制，缺失源会使复制操作失败：

```cmake
app_partition_register(fs
    "${SDK_ROOT}/components/algorithm/g32s10/TNPU/multi_obj_det/model"
    smart_track/model REQUIRED)
```

顶层容器拥有注册函数以及唯一的 `fs_image` 和 `data_image` 暂存目标。配置阶段注册会追加复制命令；构建阶段目标会重建暂存目录并仅复制已包含模块的资源。

## 系统设置集成

`CONFIG_APPLICATION_SETTING` 选择主页导航、HMI 和 cJSON。`CONFIG_APPLICATION_SETTING_PAGE` 控制设置 UI。`CONFIG_APPLICATION_SERVICES_WIFI`、`_BLE` 和 `_TIME` 跟随对应服务组件。

主页为设置入口调用 `im_setting_ui_create_page()`。UI 启动后，启动器调用 `im_setting_app_init()`，后者调用已启用的 Wi-Fi、BLE 和时间初始化函数。

`app_setting/res` 部署到 `/fs/setting`。来自 `app_setting/data` 的初始 JSON 配置部署到 `/data` 根目录，包括 `net_config.json`、`time_config.json`、`ble_config.json` 和 `setting/config/dev_config.json`。
