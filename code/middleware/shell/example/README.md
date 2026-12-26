# Shell 中间件示例

[English](README.en.md) | 中文

本树内应用演示公共 `im_shell_*` API 和自定义命令钩子。SDK 启动代码（`main/core_v1/init.c`）在应用运行前初始化和启动 shell；本示例只通过覆盖 `im_shell_cmd.c` 弱钩子的强符号 `im_shell_custom_commands_register()` 注册两个额外命令：

- `example_hello [name]`：打印问候语。
- `example_add <left> <right>`：计算两个整数值之和。

命令会与内置命令（`help`、`history`、`echo`、`devmem`）一起出现在控制台 shell 中。

## 构建

在 SDK 工程根目录执行：

```sh
tools/imde/bin/imde use-defconfig code/middleware/shell/example/shell_example_defconfig
# Confirm the target board and Console/UART routing for the connected hardware.
tools/imde/bin/imde menuconfig
tools/imde/bin/imde -D SDK_APP_DIR=code/middleware/shell/example configure
tools/imde/bin/imde build
```

`SDK_APP_DIR` 选择本示例的 `main/main.c`；平台启动仍位于 `main/core_v1/init.c`。示例 defconfig 在 FPGA `image10` 板卡上将控制台保持在 UART1、750000 bps，并设置 `CONFIG_CPM_ENABLE_STUB=y`，使时钟/电源 HAL 不访问 FPGA 镜像中不存在的 CPM/AON 寄存器；没有 stub 时启动代码会在控制台启动前挂起，不打印任何日志。使用 `menuconfig` 修改板卡、控制台路由或波特率，或启用更多 shell 命令。

## 在应用中使用同一钩子

当应用已启用 shell 中间件时，定义自己的强符号 `im_shell_custom_commands_register()` 并在其中注册命令描述符。`code/examples/middleware/shell_custom_command_example.c` 以单个可放置文件展示相同模式。

## 返回默认应用

构建目录会缓存 `SDK_APP_DIR`。返回正常应用前请清除：

```sh
tools/imde/bin/imde -D SDK_APP_DIR= configure
tools/imde/bin/imde build
```
