# fb 中间件点屏示例

[English](README.en.md) | 中文
本示例演示用 fb 中间件的「外部分层」点亮 KWH035 屏：应用自己提供显存，用
`fb_layer_config_t` 描述这一层（源、像素格式、宽高、位置、显存平面），再通过
`fb_set_config` / `fb_enable_config` 交给 DPU 显示，循环刷白/红/绿/蓝四色。

## 为什么用外部分层（fb_layer_config_t）而不是内部分层

fb 中间件支持两种显示方式：

1. **内部分层**：`fb_get_info` 拿到内部显存 `fb_mem`，直接往里写像素，再
   `fb_pan_display(frame_index)` 按帧号提交。像素格式由驱动定死（KWH035 是
   ARGB8888），应用代码里需要写死对这个格式的处理。
2. **外部分层**：应用自己分配一块显存，用 `fb_layer_config_t` 描述它，其中
   `format` 是一个字段，`fb_set_config` 交给驱动，`fb_pan_display(0)` 提交。
   像素格式由应用显式填写，驱动做校验，不硬编码。

本示例用第 2 种方式，示范 `fb_layer_config_t` 各字段怎么填。

## 点屏流程

```text
lcd_kwh035_set_pins   —— 指定屏引脚（片选/复位/电源）
fb_dpu_register       —— 注册 DPU 帧缓冲设备
fb_open("fb0")        —— 打开设备
填 fb_layer_config_t  —— 描述外部分层（source/format/width/height/xpos/ypos/rgb 平面）
fb_set_config         —— 存下分层配置
fb_enable_config      —— 选择外部分层
fb_enable             —— 点亮屏
GPIO 开背光           —— BOARD_LCD_BL 拉高
循环：fill + fb_pan_display(0)  —— 填色并提交（0 表示外部分层）
```

## 编译

在 SDK 根目录执行：

```sh
export RISCV32_UNKNOWN_ELF_TOOLCHAIN_ROOT=~/work/toolchains/riscv32-ingenic-g32s10-elf-tools-r1.0.3
python3 tools/imde/imde.py use-defconfig \
  code/middleware/fb/example/fb_example_defconfig
python3 tools/imde/imde.py -D SDK_APP_DIR=code/middleware/fb/example configure --fresh
python3 tools/imde/imde.py build
```

产物位于 `build/artifacts/g32s10_v1.bin`。

## 判定标准

屏幕点亮后按 1 秒周期循环白→红→绿→蓝，串口无 `异常退出` 日志，即点屏成功。
