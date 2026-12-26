# MSCALER MID 示例

[English](README.en.md) | 中文

本示例演示两个核心 MSCALER MID 行为：

1. 将一帧 NV12 从 640x480 放大到 1280x960。
2. 使用同一 MID 配置连续执行四次转换。

输入图像通过 `IM_INCBIN` 嵌入固件。源缓冲区和目标缓冲区在 RAM 中分配。示例不访问 SD 卡、DFS、FatFs 或其他存储设备。

## 数据流

```text
embedded input_640x480_nv12.bin
        |
        v
cache-aligned RAM source buffer
        |
        v
im_mscaler_convert()
        |
        v
RAM destination buffer (1280x960 NV12)
```

第一次 `im_mscaler_convert()` 配置硬件。之后三次调用复用同一静态配置和同一缓冲区地址。

## 内嵌输入

源图像为：

```text
code/examples/resource/input_640x480_nv12.bin
```

它正好是一帧 640x480 NV12：

```text
Y plane:  640 x 480 bytes
UV plane: 640 x 240 bytes (interleaved UV, NV12)
total:    460800 bytes
```

## MID 用法

```c
hal_mscaler_struct_init(&frame.param, &frame.frame);
frame.param.out_fmt = HAL_MSCALER_FORMAT_NV12;
frame.param.src_width = 640;
frame.param.src_height = 480;
frame.param.dst_width = 1280;
frame.param.dst_height = 960;

im_mscaler_init(0U);

for (i = 0; i < frame_count; i++) {
    im_mscaler_convert(&frame);
}

im_mscaler_deinit();
```

HAL 在转换路径中完成输入/输出缓存维护，因此示例不执行手动缓存操作。

## 板级与启动配置

示例使用 `g32s107_sk_full_8910` 板级配置、UART0 115200 波特，并走 SoC CPM 路径，`CONFIG_CPM_ENABLE_STUB` 关闭。

完整启动镜像：

```text
build/artifacts/spl_with_zero.bin
```

它由 `g32s107ezqc-spl-sfcnand-800-250-uart0.bin` 和应用程序组成。请烧录该打包镜像，而不是仅含应用的 `g32s10_v1.bin`。

## 构建与运行

```sh
tools/imde/bin/imde clean
tools/imde/bin/imde use-defconfig code/middleware/mscaler/example/mscaler_example_defconfig
tools/imde/bin/imde -D SDK_APP_DIR=code/middleware/mscaler/example configure
tools/imde/bin/imde build
```

成功输出以以下内容结尾：

```text
MSCALER example: 640x480 -> 1280x960, 4 frames done, configuration reused
```

## 返回默认应用

```sh
tools/imde/bin/imde -D SDK_APP_DIR= configure
tools/imde/bin/imde build
```
