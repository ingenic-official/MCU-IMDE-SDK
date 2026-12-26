# I2D 示例 —— 单帧旋转

[English](README.en.md) | 中文
本目录是一个 app 目录（`SDK_APP_DIR` 指到这里）。它把一张 **1280x1280** 的
图像**顺时针旋转 90°**，演示 I2D 的一次完整用法：准备两块帧缓冲，自己填一张
测试图案，调用一次阻塞式变换，再抽样比对输出，最后释放缓冲。全程不需要相机、
屏幕或其它外设。

## 一次运行做什么

```c
hal_i2d_config_default(&config);        /* 取默认参数 */
config.width  = 1280;                   /* 可改配置：分辨率 */
config.height = 1280;
config.format = HAL_I2D_FORMAT_ARGB8888;/* 可改配置：像素格式 */
config.rotate = HAL_I2D_ROTATE_90;      /* 可改配置：旋转方向 */

hal_i2d_layout_get(&layout);            /* 按上面的设置算出 stride 和缓冲大小 */
im_i2d_init(&dev, &dev_config);         /* 打开 I2D */
/* 填测试图案 -> 调用 im_i2d_process() 做一次旋转 -> 抽样比对 */
im_i2d_deinit(dev);                     /* 关闭 I2D */
```

输出校验：每行、每列各取 8 个点，把输出坐标反查回源坐标后逐字节比较。
全部一致打印 `verify=OK`，否则打印第一个不一致的位置和 `verify=MISMATCH`。

## 构建与烧录

在 SDK 根目录执行：

```sh
tools/imde/bin/imde use-defconfig i2d_example_defconfig
tools/imde/bin/imde -D SDK_APP_DIR=code/middleware/i2d/example configure
tools/imde/bin/imde build
```

`SDK_APP_DIR` 必须传，否则本示例不会被编译。

烧 **`build/artifacts/spl_with_zero.bin`**。串口 115200。

本示例不依赖板上的外设，任何能跑这份 SDK 的板子都可以；换板卡时在
`menuconfig` 里选对应的板级配置即可。

恢复默认应用：

```sh
tools/imde/bin/imde -D SDK_APP_DIR= configure
tools/imde/bin/imde build
```

## 预期日志

```text
I2D example: 1280x1280 ARGB8888 ROTATE_90 mirror=0 flip=0 -> 1280x1280, frame=6553600 B x2
I2D example done: verify=OK
I2D example finished
```

- `frame=6553600 B x2`：一帧 1280x1280 ARGB8888 是 6,553,600 字节，示例同时
  持有源、目的两帧。
- `verify=OK`：抽样比对通过；`verify=MISMATCH`：输出与预期不符，日志里会给出
  第一个不一致的坐标。
- 初始化、分配或变换失败时会打印 `ret=`，返回值非 0。

## 改分辨率、格式或旋转方向

只改 `main/i2d_single_transform.c` 开头的 **Tunables** 一段，其它代码会跟着
重新计算 stride 和缓冲大小：

| 宏 | 作用 |
| --- | --- |
| `EXAMPLE_I2D_WIDTH` / `EXAMPLE_I2D_HEIGHT` | 分辨率，8x8 至 3840x2160 |
| `EXAMPLE_I2D_FORMAT` | NV12 / RAW8 / RGB565 / ARGB8888 |
| `EXAMPLE_I2D_ROTATE` | 0° / 90° / 180° / 270° |
| `EXAMPLE_I2D_HORIZONTAL_MIRROR` / `_VERTICAL_FLIP` | 与旋转叠加的镜像、翻转 |
| `EXAMPLE_I2D_TIMEOUT_MS` | 单帧处理超时 |

各格式对宽高有对齐要求：NV12、RAW8 为 8 像素，RGB565、YUV422 为 4 像素，
ARGB8888 为 2 像素。

## 需要注意的几点

- **内存是主要限制。** 示例同时持有两帧，板上堆约 15.8 MB。默认的
  1280x1280 ARGB8888 两帧约 13.1 MB，放得下；4K ARGB8888 单帧就要约 31 MB，
  会返回 `IM_ERR_NO_MEMORY`，这与 I2D 的能力无关。
- **校验是抽样，不是逐像素。** 每行每列各取 8 个点，用来快速发现整块搬运
  错误；要全量比对需要自己写循环。
- **NV12 只校验 Y 平面。** 本示例的比对按每像素 1 字节处理，交错的 UV 平面
  不在校验范围内。
- **旋转方向约定与校验一致。** `ROTATE_90` 把源图左上角送到输出右上角。

## 文件说明

| 文件 | 作用 |
| --- | --- |
| [main/main.c](main/main.c) | 入口，只调用 `i2d_single_transform_run()`。 |
| [main/i2d_single_transform.c](main/i2d_single_transform.c) | 示例本体：可改配置、缓冲区、测试图案、一次变换、输出校验。 |
| [main/CMakeLists.txt](main/CMakeLists.txt) | 把上面两个源文件挂到固件目标上。 |
| [CMakeLists.txt](CMakeLists.txt) | 检查 `CONFIG_MIDDLEWARE_I2D` 是否打开，并引入 `main/`。 |
| [i2d_example_defconfig](i2d_example_defconfig) | 示例的 defconfig（打开 I2D 驱动与中间件）。 |
