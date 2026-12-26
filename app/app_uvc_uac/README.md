# USB 视频和音频应用

[English](README.en.md) | 中文

本应用在 G32S107 EVB 上支持三种 USB 设备配置：UVC 与 UAC 复合、仅 UVC 摄像头、仅 UAC 音频。视频使用 CIM1 上的 GC0308 传感器。音频提供 16 kHz、单声道、16 位 PCM 采集和播放，不做 3A 处理。

## 目录结构

```text
app_uvc_uac/
├── uvc_uac_app.c, uvc_uac_app.h    共享 USB 应用初始化
├── video/                          IMVF 采集和 UVC 输出
├── audio/                          IMAF 采集/播放与 UAC 桥接
└── defconfigs/                     设备配置
```

## 构建

在 SDK 根目录选择配置并使用应用容器：

| 设备 | 配置 | 默认视频格式 |
| --- | --- | --- |
| UVC + UAC | `app/app_uvc_uac/defconfigs/uvc_uac_defconfig` | MJPEG |
| UVC | `app/app_uvc_uac/defconfigs/uvc_defconfig` | MJPEG |
| UAC | `app/app_uvc_uac/defconfigs/uac_defconfig` | 无视频 |

例如，构建复合设备：

```sh
tools/imde/bin/imde use-defconfig app/app_uvc_uac/defconfigs/uvc_uac_defconfig
tools/imde/bin/imde -D SDK_APP_DIR=app configure
tools/imde/bin/imde build
```

`use-defconfig` 会替换 SDK 根目录中的 `.config`。构建输出位于构建目录的 `artifacts/` 下。切换设备类型时请选择对应 defconfig 并重新配置。在 menuconfig 中修改应用场景时，也要选择匹配的 USB0 外设 gadget；它们是两个独立的 Kconfig 选项。

### 视频编码

两个 UVC 配置都声明 640x480 MJPEG @ 30 fps 和 NV12 @ 10 fps。请在主机采集应用中选格式；MJPEG 使用 JPEG 编码，NV12 发送原始相机图像。两条路径都会保留帧时间戳。这些是声明速率，实际帧率取决于相机输出和 USB 吞吐。采集目标为 30 fps，不限制订阅者。NV12 使用固定 100 ms 时间线，避免累计时间漂移并跳过错过的间隔。NV12 需要高速 USB 以及主机对该格式的支持。

视频配置会自动启用 JPEG 编码器依赖；选择格式不需要重新编译固件。

视频采集需要 GC0308、相机中间件、IMVF 相机和 IMVF 环形缓冲区；MJPEG 还需要 JPEGE。UAC 需要 IMAF 采集和播放。请在目标板上验证 USB 枚举、视频流以及音频采集/播放。

## 应用容器

应用容器在 `app_board_init()` 之后调用 `uvc_uac_app_init()`。板级资源（包括相机）按配置初始化；USB defconfig 关闭 LCD 和触摸。请在 menuconfig 中选择场景及其匹配的 USB0 外设 gadget。共享容器 defconfig 选择 UVC/UAC。使用 `app/config/uvc_app_defconfig` 和 `SDK_APP_DIR=app`。该配置启用 `CONFIG_APP_UVC_UAC` 和 JPEG 编码，同时启用 UAC。设备 defconfig 也启用 `CONFIG_APP_UVC_UAC` 并选择各自 USB gadget。

```sh
tools/imde/bin/imde use-defconfig app/config/uvc_app_defconfig
tools/imde/bin/imde -D SDK_APP_DIR=app configure
tools/imde/bin/imde build
```

在 `app/` 下执行 `./build.sh uvc --board g32s107_evb` 会选择共享配置并通过应用容器构建。应用构建和打包说明见 `README.en.md`。
