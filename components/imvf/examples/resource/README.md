# JPEG 软件解码示例

[English](README.en.md) | 中文

[im_vf_jpegd_example.c](../im_vf_jpegd_example.c) 使用 TurboJPEG 解码一张 JPEG，并将一个 RAW 文件保存到 SD 卡。API 见 [im_vf_jpegd.h](../../include/im_vf_jpegd.h)。

## 准备 SD 卡

将以下样本复制到 SD 卡根目录，不要重命名：

| 样本 | 尺寸 | 子采样 |
| --- | --- | --- |
| [jpeg_a.jpg](jpeg_a.jpg) | 320x240 | YCbCr 4:2:0 |
| [jpeg_b.jpg](jpeg_b.jpg) | 640x480 | YCbCr 4:2:2 |

样本由 libjpeg-turbo 2.0.4 的 `tjCompress2` 以质量 90 生成；尺寸和子采样已通过 `tjDecompressHeader3` 验证。彩条、网格和渐变可用于检查损坏、UV 顺序和颜色。

直接在 `im_vf_jpegd_example.c` 中设置路径（输出目录必须存在）：

```c
#define EXAMPLE_IM_VF_JPEGD_INPUT_FILE "/mscblk1p0/jpeg_b.jpg"
#define EXAMPLE_IM_VF_JPEGD_OUTPUT_DIR "/mscblk1p0"
```

`examples/main.c` 注册板级存储并启动所有已注册的 MSC 设备。JPEGD 示例最多等待 10 秒获取输入文件。板级存储连接和注册由 BSP 提供。

## 构建

在 SDK 根目录选择 G32S107 EVB/V1 [配置](../defconfigs/imvf_jpegd_defconfig) 并构建：

```sh
tools/imde/bin/imde use-defconfig components/imvf/examples/defconfigs/imvf_jpegd_defconfig
tools/imde/bin/imde configure
tools/imde/bin/imde build
```

或者保留可用的板级配置并启用：

```text
CONFIG_IMVF=y
CONFIG_IMVF_ENABLE_JPEGD=y
CONFIG_IMVF_BUILD_EXAMPLES=y
CONFIG_IMVF_EXAMPLE_JPEGD=y
CONFIG_MIDDLEWARE_MSC=y
CONFIG_DFS=y
```

TurboJPEG 和 OS API 会自动选择。不需要相机、LCD 或硬件 JPEGD。未覆盖 `SDK_APP_DIR` 时，`main.c` 通过 `IMVF_EXAMPLE_ENTRY()` 调用 `example_im_vf_jpegd_start()`。

在示例中选择输出格式（默认 RGB565），然后重新构建：

```c
#define EXAMPLE_IM_VF_JPEGD_OUTPUT_FORMAT IM_VF_FMT_RGB565
```

## 运行与验证

按板卡已验证的流程烧录并启动。成功时报告 `jpegd: PASS ret=0`；失败时报告 `jpegd: FAIL ret=<code>`。启动函数返回 0 只表示线程创建成功。

输出文件名为 `jpegd_001_<width>x<height>.<FORMAT>`，格式名大写。重复运行会覆盖同一文件。在电脑上查看默认输出：

```sh
ffplay -f rawvideo -pixel_format rgb565le -video_size 640x480 jpegd_001_640x480.RGB565
```

系统会自动检查尺寸、格式和长度；同时请检查图像内容和颜色。RAW 输出连续存储，没有行填充：

| 输出格式 | 640x480 时字节数 | ffplay pixel_format |
| --- | ---: | --- |
| `IM_VF_FMT_NV12` | 460800 | `nv12` |
| `IM_VF_FMT_NV21` | 460800 | `nv21` |
| `IM_VF_FMT_I420` | 460800 | `yuv420p` |
| `IM_VF_FMT_YUYV` | 614400 | `yuyv422` |
| `IM_VF_FMT_RGB565` | 614400 | `rgb565le` |
| `IM_VF_FMT_RGB888` | 921600 | `rgb24` |
| `IM_VF_FMT_ARGB8888` | 1228800 | `bgra`（小端） |

## 限制与内存

- 输入：YCbCr 4:2:0、4:2:2 或 4:4:4，宽高必须为偶数。
- 默认限制：输入 4 MiB、单边 4096、总像素 `1280 * 720`。
- 对不支持的图像，`get_info` 可能返回尺寸，但 `output_size` 和 `alignment` 为 0。
- 按报告的大小和对齐方式分配调用方拥有的输出缓冲区。只有所有消费者完成后才能复用或释放。共享解码器操作带锁。
- 每次成功的 `init` 都要与 `deinit` 配对。堆预算需覆盖输入、其内部副本、工作区、输出和库分配，而不仅是 RAW 载荷。

## SD JPEG + LVGL 照片

[im_vf_external_i2d_lvgl_cached.c](../im_vf_external_i2d_lvgl_cached.c) 使用本目录中的两张照片。

只需将 `photo_01.jpg` 和 `photo_02.jpg` 复制到 FAT32 SD 卡根目录。固件读取 `/mscblk1p0/photo_01.jpg` 和 `/mscblk1p0/photo_02.jpg`。

两个文件均为 640 x 480、baseline 彩色 JPEG、YCbCr 4:2:0、质量 90，且小于 1 MiB。两者都已使用 IMVF JPEGD 服务验证可生成 460800 字节的 NV12。当前示例将它们旋转 270 度。

- [photo_01.jpg](photo_01.jpg)：水果照片，由 https://github.com/opencv/opencv/blob/4.x/samples/data/fruits.jpg 中心裁剪并缩放。
- [photo_02.jpg](photo_02.jpg)：建筑照片，由 https://github.com/opencv/opencv/blob/4.x/samples/data/home.jpg 缩放。

来源为 OpenCV 示例图像；源仓库许可证见 [LICENSE-opencv.txt](LICENSE-opencv.txt)。这些照片是下载的样本，不是 AI 生成。
