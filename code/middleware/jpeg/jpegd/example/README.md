# JPEGD MID 示例

[English](README.en.md) | 中文

本示例使用内嵌 baseline JPEG 执行一次完整 JPEG 解码：

1. 使用 `im_jpegd_parse_header()` 检查 JPEG 头。
2. 报告图像几何尺寸、分量数量、采样因子和 restart 信息。
3. 为每种支持的输出格式预留足够容量。
4. 通过 `im_jpegd_decode()` 解码到 RAM。

输入 JPEG 链接进固件。解码后的 RAW 图像保留在 RAM 中，示例不访问 SD 卡、DFS、FatFs 或其他存储设备。

## 数据流

```text
embedded input_320x240.jpg
        |
        v
256-byte aligned RAM input buffer
        |
        v
im_jpegd_parse_header()
        |
        v
im_jpegd_decode()
        |
        v
NV12 image in RAM
```

## 内嵌输入

源图像为：

```text
code/examples/resource/input_320x240.jpg
```

它是含三个分量、可见几何尺寸为 320x240 的 baseline 8 位 JPEG。解析器会拒绝不支持的 progressive、非 baseline 或不支持的分量布局。

## 输出格式

默认输出为 NV12，可在编译期修改：

```c
#define EXAMPLE_JPEGD_OUT_FORMAT HAL_JPEGD_PIX_FMT_YUYV
```

支持的输出格式为 NV12、YUYV 和单平面 Y。示例使用固定 320x240 内嵌图像，因此按每像素两字节预留最坏情况：

```c
#define EXAMPLE_JPEGD_DST_SIZE (320U * 240U * 2U)
```

解析结果中的可见图像尺寸仍为 320x240。JPEGD 在配置输出平面时会内部应用各格式对应的 8/8、16/16 或 16/8 MCU 对齐。

## 板级与启动配置

示例使用 `g32s107_sk_full_8910`、UART0 115200 波特，并走 SoC CPM 路径，`CONFIG_CPM_ENABLE_STUB` 关闭。

完整启动镜像：

```text
build/artifacts/spl_with_zero.bin
```

它由 `g32s107ezqc-spl-sfcnand-800-250-uart0.bin` 和应用程序组成。

## 构建与运行

```sh
tools/imde/bin/imde clean
tools/imde/bin/imde use-defconfig code/middleware/jpeg/jpegd/example/jpegd_example_defconfig
tools/imde/bin/imde -D SDK_APP_DIR=code/middleware/jpeg/jpegd/example configure
tools/imde/bin/imde build
```

成功输出会报告解析出的 JPEG 属性，并以解码几何尺寸/格式行结尾。

## 返回默认应用

```sh
tools/imde/bin/imde -D SDK_APP_DIR= configure
tools/imde/bin/imde build
```
