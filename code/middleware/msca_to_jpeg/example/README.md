# MSCALER 到 JPEGE MID 示例

[English](README.en.md) | 中文

本示例演示一次真实的硬件联动转换：

```text
embedded 640x480 NV12
        |
        v
im_msca_to_jpeg_convert()
        |
        +-> MSCALER -> 1280x960 NV12 intermediate buffer
        |
        +-> JPEGE   -> JPEG bitstream
        |
        v
    RAM output buffer
```

输入图像和最终 JPEG 都保留在 RAM 中。示例不使用 SD 卡、DFS、FatFs 或 MSC 设备。

## 链接

`im_msca_to_jpeg_init()` 打开两个 MID 会话。传给 `im_msca_to_jpeg_set_configure()` 的作业描述源几何尺寸、目标几何尺寸、QP 和联动设置。`im_msca_to_jpeg_convert()` 先准备 JPEGE，再启动 MSCALER，并由 MSCALER 帧开始信号触发 JPEG 编码。

示例使用对齐尺寸：

```text
source: 640x480 NV12
target: 1280x960 NV12
```

两个尺寸都满足 NV12 MCU 对齐要求，因此内嵌的紧凑源图无需额外填充步骤即可直接使用。

## 缓冲区

调用方拥有所有图像缓冲区：

| 缓冲区 | 大小 |
| --- | --- |
| 内嵌 NV12 源 | `640 * 480 * 3 / 2 = 460800` 字节 |
| MSCALER/JPEGE 中间 NV12 | `1280 * 960 * 3 / 2 = 1843200` 字节 |
| JPEG 输出 | 1 MiB 容量 |

所有缓冲区使用 256 字节对齐。

## 板级与启动配置

示例使用 `g32s107_sk_full_8910` 板级配置。诊断控制台为 UART0、115200 波特，`CONFIG_CPM_ENABLE_STUB` 关闭。

完整启动镜像：

```text
build/artifacts/spl_with_zero.bin
```

它由 `g32s107ezqc-spl-sfcnand-800-250-uart0.bin` 和应用程序组成。

## 构建与运行

```sh
tools/imde/bin/imde clean
tools/imde/bin/imde use-defconfig \
    code/middleware/msca_to_jpeg/example/msca_to_jpege_defconfig
tools/imde/bin/imde -D SDK_APP_DIR=code/middleware/msca_to_jpeg/example configure
tools/imde/bin/imde build
```

成功输出以以下内容结尾：

```text
MSCA to JPEGE example: converted JPEG size=...
```

## 返回默认应用

```sh
tools/imde/bin/imde -D SDK_APP_DIR= configure
tools/imde/bin/imde build
```
