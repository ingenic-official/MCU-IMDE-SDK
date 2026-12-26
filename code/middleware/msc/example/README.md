# MSC 中间件示例

[English](README.en.md) | 中文

本树内应用注册一个 eMMC 设备和一个 SD 设备，然后通过 MSC 中间件启动两者。

示例在 `main/board_msc.c` 中保留板级设备配置：

- MSC0/eMMC 使用 `g32s10_msc0_pb1_pins`。
- MSC1/SD 使用 `g32s10_msc1_pc_pins`。
- 复位、电源、卡检测和 1.8 V 控制信号使用本地 GPIO 定义。

请根据所选板卡及其连接的存储设备调整引脚和 GPIO 信号定义。

## 构建

在 SDK 工程根目录执行：

```sh
tools/imde/bin/imde use-defconfig code/middleware/msc/example/msc_example_defconfig
# Select the target board from `menuconfig`. The example defconfig enables the
# MSC middleware and its dependencies, but intentionally does not select a board.
tools/imde/bin/imde menuconfig
tools/imde/bin/imde -D SDK_APP_DIR=code/middleware/msc/example configure
tools/imde/bin/imde build
```

`SDK_APP_DIR` 选择本示例的 `main.c` 而非 `main/core_v1/main.c`。平台启动继续使用 `main/core_v1/init.c`。

## 返回默认应用

默认构建目录会缓存 `SDK_APP_DIR`。返回 `main/core_v1/main.c` 前请清除选择并重新配置：

```sh
tools/imde/bin/imde -D SDK_APP_DIR= configure
tools/imde/bin/imde build
```
