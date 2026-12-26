# Camera Example —— GC0308 / GC032A（DVP）与 SC035（MIPI）出流示例

[English](README.en.md) | 中文
本目录是一个 app 目录（`SDK_APP_DIR` 指到这里），里面有三条结构相同的例程：
把 sensor 的画面搬进内存里的帧缓冲，一取一还，**帧直接丢弃**。没有 JPEG、
没有 USB、没有屏 —— 它们只证明「采集链路在出帧」，是一个最小底座。

帧拿到之后怎么用（编码后走 USB 显示、直接送屏），以及每一步为什么这样调用、
板子怎么接、怎么换一颗 sensor，都写在 API 文档里：

> [`docs/sdk/api/vic/middleware.html`](../../../../docs/sdk/api/vic/middleware.html)

本 README 只讲怎么把例子跑起来。

## 三条例程

| | 例程一 | 例程二 | 例程三 |
| --- | --- | --- | --- |
| 本体 | [gc0308_YUV422_640_480_DVP_ISP1.c](main/gc0308_YUV422_640_480_DVP_ISP1.c) | [sc035_RAW10_640_480_MIPI_ISP0_dmsc_Y.c](main/sc035_RAW10_640_480_MIPI_ISP0_dmsc_Y.c) | [gc032a_YUV422_640_480_DVP_ISP1.c](main/gc032a_YUV422_640_480_DVP_ISP1.c) |
| 目标板 | G32S103 SK SLT | G32S103 SK SLT | G32S103 gimbal |
| 接口 / index | DVP / CIM1 / **index 1** | MIPI / CIM0 / **index 0** | DVP / CIM1 / **index 1** |
| sensor 输出 | YUV422（打包） | RAW10 | YUV422（打包） |
| 相机输出 | `CAMERA_PIXEL_FORMAT_YUV422` | `CAMERA_PIXEL_FORMAT_NV12` | `CAMERA_PIXEL_FORMAT_YUV422` |
| DMSC | 旁路 | 在通路上（RAW → YUV420） | 旁路 |
| defconfig | [camera_example_gc0308_defconfig](camera_example_gc0308_defconfig) | [camera_example_sc035_defconfig](camera_example_sc035_defconfig) | [camera_example_gc032a_defconfig](camera_example_gc032a_defconfig) |

**一次只编、只跑其中一条**，由 defconfig 决定：入口 [main.c](main/main.c) 按
`CONFIG_DEVICE_SENSOR_*` 选调哪个入口函数，[main/CMakeLists.txt](main/CMakeLists.txt)
按同一个符号挑源文件，[CMakeLists.txt](CMakeLists.txt) 在配置阶段保证三个 sensor
符号**有且只有一个**，并检查 sensor 和目标板是否匹配。

三条通路的示意：

```text
例程一  GC0308 ──DVP YUV422──> CIM1 ──> VIC1 ──> ISP1（DMSC1 旁路）──> WDMA1 ──> 帧缓冲

例程二  SC035HGS ──MIPI RAW10──> CIM0（D-PHY RX → CSI）──> VIC0 ──> ISP0 ──> DMSC0 ──> WDMA0 ──> NV12 帧缓冲

例程三  GC032A ──DVP YUV422──> CIM1 ──> VIC1 ──> ISP1（DMSC1 旁路）──> WDMA1 ──> 帧缓冲
```

CIM0/CIM1 是芯片对外的两路相机接口，具体接 MIPI 还是 DVP 由板级设计决定：SK SLT
板 GC0308 接在 CIM1 上走 DVP，SC035 接在 CIM0 上走 MIPI（24 MHz MCLK 也由 CIM0
供出，`mclk_index = 0`）；gimbal 板只有一个 DVP 插座，接在 CIM1 上，模组为
GC032A。CSI 只有一份，不区分实例。

## 使用流程

```c
board_<sensor>_configure(...);                   /* BSP 给出接线：I2C、GPIO、MCLK */
camera_register_device(index, &ops, &port);      /* 登记驱动与接线 */
camera = camera_detect(index);                   /* 按号取设备句柄 */
camera_open(camera);                             /* 上电、配链路、分配帧缓冲 */
camera_set_format(camera, format);               /* 选输出格式 */
camera_get_status(camera, &status);              /* 读回实际几何 */

camera_start(camera);
while (...) {
    void *frame = camera_wait_frame(camera, 1000);
    if (frame == NULL) { /* 空取不一定是坏了，见下文 */ }
    /* 帧在这里使用，必须在 put 之前完成 */
    camera_put_frame(camera, frame);
}
camera_stop(camera);
camera_close(camera);
```

逐句解释见 API 文档 §12.7「代码走读：从上电到第一帧」。

## 构建与烧录

在 SDK 根目录执行，**三选一**：

```sh
# 例程一：GC0308 DVP（SK SLT 板）
tools/imde/bin/imde use-defconfig camera_example_gc0308_defconfig
tools/imde/bin/imde -D SDK_APP_DIR=code/middleware/camera/example configure
tools/imde/bin/imde build

# 例程二：SC035 MIPI（SK SLT 板）
tools/imde/bin/imde use-defconfig camera_example_sc035_defconfig
tools/imde/bin/imde -D SDK_APP_DIR=code/middleware/camera/example configure
tools/imde/bin/imde build

# 例程三：GC032A DVP（gimbal 板）
tools/imde/bin/imde use-defconfig camera_example_gc032a_defconfig
tools/imde/bin/imde -D SDK_APP_DIR=code/middleware/camera/example configure
tools/imde/bin/imde build
```

`SDK_APP_DIR` 必须传，否则只编 SDK 本身，本示例根本不会被编译。

烧 **`build/artifacts/spl_with_zero.bin`**（SPL + 负载），不要烧裸的 `g32s10_v1.bin`。
切换 defconfig 后要重新 configure。恢复默认应用前执行：

```sh
tools/imde/bin/imde -D SDK_APP_DIR= configure
tools/imde/bin/imde build
```

## 预期日志

串口 115200。先看到 `-------------start------------------`，然后是：

```text
# 例程一（GC0308）
GC0308 DVP example: status 640x480 fmt=5 line=1280 uv=0 size=614400 frames=3
GC0308 DVP example: frames=30
...
GC0308 DVP example: done frames=300 timeouts=0
GC0308 DVP example: -------------exit------------------- ret=0
```

```text
# 例程二（SC035）
SC035 MIPI example: status 640x480 fmt=4 line=640 uv=307200 size=460800 frames=3
SC035 MIPI example: frames=30
...
SC035 MIPI example: done frames=300 timeouts=0
SC035 MIPI example: -------------exit------------------- ret=0
```

```text
# 例程三（GC032A）
GC032A DVP[1]: chip id pid=0x23 ver=0x2a
GC032A DVP example: status 640x480 fmt=5 line=1280 uv=0 size=614400 frames=3
GC032A DVP example: frames=30
...
GC032A DVP example: done frames=300 timeouts=0
GC032A DVP example: -------------exit------------------- ret=0
```

- `fmt` 是 `CAMERA_PIXEL_FORMAT_*` 的枚举值（NV12 = 4，YUV422 = 5）。
- `line` / `uv` / `size` 应和上面两张格式一致，说明 `camera_set_format()` 生效了。
- `frames` 是帧池的块数（固定 3），不是已经取到的帧数。
- `timeouts` 是累计空取次数，不是失败次数；稳态通常为 0，偶尔几次也正常。
- 失败时每条路径都有自己的 `IM_LOGE`，末尾 `ret` 非 0。

## 硬件连接

| 项 | 例程一 | 例程二 | 例程三 |
| --- | --- | --- | --- |
| 板子 | G32S103 SK SLT | G32S103 SK SLT | G32S103 gimbal |
| sensor | GC0308，接 DVP 接口（CIM1） | SC035HGS，接 MIPI 接口（CIM0） | GC032A，接 DVP 接口（CIM1，FPC CON1） |
| 数据 | DVP 8bit + PCLK/HSYNC/VSYNC，接 CIM1 | MIPI 1 lane，接 CIM0 | DVP 8bit + PCLK/HSYNC/VSYNC，接 CIM1 |
| 控制 | I2C1 + 复位/待机 GPIO | I2C1 + XSHUTDN（**没有复位脚**） | I2C1（地址 0x21）+ 待机 PA01（**FPC 没有复位脚**） |
| MCLK | CIM1 供 24 MHz | CIM0 供 24 MHz | CIM1 供 24 MHz（PA10） |

这些都由 BSP 的 `board_gc0308_configure()` / `board_sc035_mipi_configure()` /
`board_camera_configure()` 交给中间件，示例不碰引脚和 I2C 地址。换自己的
板子时看 API 文档 §9.5「板级接入」，里面有引脚表、BSP 写法和检查清单。

gimbal 板额外注意：摄像头 VCC_2V8 由 CAM_PWR（PA00）控制，
`board_camera_configure()` 会先打开这个电源；唯一合法 camera index 是
CIM1（1），传 0 会返回 `IM_ERR_INVALID_PARAM`。

## 需要注意的几点

- **帧缓冲归中间件所有。** 应用只使用 `camera_wait_frame()` 返回的地址，用完必须
  `camera_put_frame()`；对帧的处理（编码、送屏）都要在归还之前完成。
- **帧池只有 3 帧。** 消费慢会占满帧池，之后只能空取。空取不等于链路坏了，
  用「连续空取次数」判断，不要因为单次空取就认为链路坏了。
- **失败路径不要再调 `camera_close()`。** `camera_open()` 内部已经收尾；ISP 时钟
  是两颗 ISP 共用的，多关一次会把另一路也关掉。
- **例程一、例程三的 YUV422 落盘顺序就是 YUYV**。中间件已在 WDMA 上把
  `dump_data_order` 置 1，帧缓冲内容与 `output_yuv422_byte_order` 的声明一致，
  可以直接按 YUYV 送屏或编码（见 API 文档 §6.7）。
- **别拿帧率当判据。** 板子给 sensor 的 MCLK 不一定等于标称值，帧率会跟着变，
  「300 帧」不保证刚好 10 秒。

帧的两种下游用法（JPEGE → USB UVC、fb → DPU 直显）和完整代码见 API 文档
§12.8、§12.9。

## 文件说明

| 文件 | 作用 |
| --- | --- |
| [CMakeLists.txt](CMakeLists.txt) | 配置自检（板级 / 采集链 / 三个 sensor 有且只有一个 / sensor 与目标板匹配 / RAW 档位），并引入 `main/`。 |
| [camera_example_gc0308_defconfig](camera_example_gc0308_defconfig) | 例程一的 defconfig。 |
| [camera_example_sc035_defconfig](camera_example_sc035_defconfig) | 例程二的 defconfig。 |
| [camera_example_gc032a_defconfig](camera_example_gc032a_defconfig) | 例程三的 defconfig。 |
| [main/main.c](main/main.c) | 入口外壳：按 defconfig 选一条例程，打印 start / exit 行。 |
| [main/CMakeLists.txt](main/CMakeLists.txt) | 把 `main.c` 和选中的那条例程挂到固件目标上。 |
| [main/gc0308_YUV422_640_480_DVP_ISP1.c](main/gc0308_YUV422_640_480_DVP_ISP1.c) | 例程一本体，对外符号 `gc0308_YUV422_640_480_DVP_ISP1_run()`。 |
| [main/sc035_RAW10_640_480_MIPI_ISP0_dmsc_Y.c](main/sc035_RAW10_640_480_MIPI_ISP0_dmsc_Y.c) | 例程二本体，对外符号 `sc035_RAW10_640_480_MIPI_ISP0_dmsc_Y_run()`。 |
| [main/gc032a_YUV422_640_480_DVP_ISP1.c](main/gc032a_YUV422_640_480_DVP_ISP1.c) | 例程三本体，对外符号 `gc032a_YUV422_640_480_DVP_ISP1_run()`。 |
