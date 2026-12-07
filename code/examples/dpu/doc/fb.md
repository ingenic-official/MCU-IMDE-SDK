# G32S10 DPU FB（Framebuffer）示例说明

## 1. 文档范围

本文说明 `code/examples/dpu` 中的三个 framebuffer 示例：

| 示例 | 屏幕 | 接口 | 参考连接器 |
| --- | --- | --- | --- |
| `example_kwh035_fb` | KWH035，320 x 480 | 8 位 8080 SLCD | G32S107 SK full 6#，CON5 |
| `example_tft070_v50a03t_fb` | tft070_v50a03t，1024 x 600 | 24 位并行 RGB | G32S107 SK full 6#，CON6 |
| `example_tft050_v30a21c_fb` | tft050_v30a21c，1024 x 600 | 2 lane MIPI DSI | G32S107 EVB，CON5 |

三个示例都只通过 `fb.h` 提供的接口显示画面。示例代码不调用 HAL，也不直接操作
DPU 寄存器、描述符、DSI packet 或屏幕初始化表。FB 后端会按照 `lcd_panel_t`
选择 TFT、SLCD 或 DSI 通路，并在内部调用驱动层完成硬件配置。

调用关系如下：

```text
application
  -> fb_dpu_register()
  -> fb_open() / fb_get_info()
  -> 填写内部 framebuffer
  -> fb_enable()
  -> fb_pan_display()
  -> fb_disable() / fb_close()
```

本文只说明 FB 示例，不包含 HAL 或 LL 示例。

## 2. 示例结构

每个示例目录只保留三个文件：

| 文件 | 作用 |
| --- | --- |
| `board_display.c` | 当前板卡的 GPIO、pinmux、屏幕控制引脚和背光 |
| `dpu_fb_example.c` | `main()`、图片加载、双缓冲、提交和日志 |
| `CMakeLists.txt` | 选择源文件、图片和当前屏幕驱动 |

公共目录只保留 `board_display.h`。图片读取和镜像生成代码直接写在各示例的
`dpu_fb_example.c` 中。

目录结构：

```text
code/examples/dpu/
  common/
    board_display.h
  defconfigs/
    example_kwh035_fb_defconfig
    example_tft070_v50a03t_fb_defconfig
    example_tft050_v30a21c_fb_defconfig
  example_kwh035_fb/
    CMakeLists.txt
    board_display.c
    dpu_fb_example.c
  example_tft070_v50a03t_fb/
    CMakeLists.txt
    board_display.c
    dpu_fb_example.c
  example_tft050_v30a21c_fb/
    CMakeLists.txt
    board_display.c
    dpu_fb_example.c
```

切换屏幕时同时选择对应的示例目录和 defconfig。公共显示流程不依赖固定板型号。

## 3. 分层边界

FB 示例只处理应用侧内容：

1. 配置当前应用使用的 GPIO 和 pinmux。
2. 返回当前屏幕的 `lcd_panel_t`。
3. 控制背光。
4. 向 FB 缓存写入图片。
5. 切换 framebuffer 并检查返回码。

以下工作由 FB 驱动完成：

1. 根据 `lcd_panel_t.interface` 选择 TFT、SLCD 或 DSI。
2. 初始化 DPU、DSI 或 D-PHY TTL 通路。
3. 根据面板 timing 配置像素时钟。
4. 生成并提交 DPU 描述符。
5. 等待 `DISPLAY_END`。
6. 对 SLCD 等待寄存器接口排空。

示例的 `board_display.c` 只处理板级资源，不需要调用以下 HAL 接口：

```text
hal_dpu_pinmux_init()
hal_dsi_ttl_mode_init()
hal_dsi_ttl_mode_deinit()
```

并行 TFT 和 SLCD 所需的数据、控制 pinmux 直接写在各自的
`im_gpio_pinmux_config_t s_pinmux[]` 中。D-PHY TTL 的初始化和反初始化由
`fb_dpu_g32s10.c` 根据屏幕接口自动处理。

## 4. 板级接口

公共接口定义在 `common/board_display.h`：

```c
typedef struct {
    error_code_t (*init)(void);
    const lcd_panel_t *(*panel_get)(void);
    error_code_t (*backlight_set)(bool enabled);
} board_display_config_t;
```

`init()` 完成当前示例的 pinmux 和屏幕控制引脚绑定，可以重复调用。

`panel_get()` 返回当前示例使用的屏幕描述。屏幕的 timing、接口、输出格式和初始化
表由对应 LCD 驱动提供，示例可以直接复用，无需复制面板描述。

`backlight_set(true)` 打开背光，`backlight_set(false)` 关闭背光。

每个示例在 `board_display.c` 末尾导出：

```c
const board_display_config_t board_display_config;
```

`dpu_fb_example.c` 的 `main()` 通过这个对象获取板级资源和屏幕描述。

## 5. 三个示例的硬件配置

### 5.1 公共条件

| 项目 | 要求 |
| --- | --- |
| 调试串口 | UART0，115200 bps，8N1 |
| framebuffer | `CONFIG_MIDDLEWARE_FB=y` |
| DPU 驱动 | `CONFIG_DRIVER_DPU=y` |
| DSI 驱动 | `CONFIG_DRIVER_DSI=y` |
| 应用入口 | `SDK_APP_DIR` 指向对应示例目录 |

在本组示例使用的 G32S107 板级连接中，KWH035 和 TFT070 不是 MIPI DSI 协议屏，
但显示通路会使用 D-PHY TTL 输出，因此仍需启用 DSI 驱动。

### 5.2 KWH035 SLCD

| 项目 | 配置 |
| --- | --- |
| 分辨率 | 320 x 480 |
| 接口 | 8 位 8080 DBI / SLCD |
| 屏幕输出 | RGB565 |
| framebuffer | ARGB8888，两帧 |
| 片选 CS | PA18，GPIO 输出 |
| 数据 D6 / D7 | PA00 / PA01，function 0 |
| 命令 / 数据 DC | PA19，function 0 |
| 写使能 WR | PA20，function 0 |
| TE | PA21，function 2，仅在启用 KWH035 TE 时配置 |
| 复位 RST | PB14，低有效 |
| 背光 BL | PB15 |
| 电源控制 | PC02 |

TE、DBI 位宽、初始化表和刷新时序来自 KWH035 屏幕驱动及其 defconfig。示例只负责
板级 pinmux 和背光。

### 5.3 TFT070 并行 RGB

| 项目 | 配置 |
| --- | --- |
| 分辨率 | 1024 x 600 |
| 接口 | 24 位并行 RGB |
| framebuffer | ARGB8888，两帧 |
| 数据 D6 至 D23 | PA00 至 PA17，function 0 |
| PCLK | PA18，function 0 |
| VSYNC | PA19，function 0 |
| HSYNC | PA20，function 0 |
| DE | PA21，function 0 |
| 复位 RST | PB14，低有效 |
| 背光 BL | PB15 |
| 电源控制 | PC02 |

并行数据和数据使能使用高速 slew。D0 至 D5 由 D-PHY 内部复用，不需要 GPIO
pinmux。

### 5.4 TFT050 MIPI DSI

| 项目 | 配置 |
| --- | --- |
| 分辨率 | 1024 x 600 |
| 接口 | 2 lane MIPI DSI，RGB888 |
| framebuffer | ARGB8888，两帧 |
| 复位 RST | PD01 |
| 背光 / boost | PD00 |
| LCD_3V3 | PB06 |

TFT050 不配置 DPU 并行数据 pinmux。DSI lane 数、byte clock、视频模式和初始化表
由屏幕驱动及当前 defconfig 提供。

## 6. FB 接口说明

### 6.1 注册和打开

```c
error_code_t fb_dpu_register(const lcd_panel_t *panel);
error_code_t fb_open(const char *name, fb_handle_t **handle_out);
error_code_t fb_get_info(fb_handle_t *handle, fb_info_t *info);
```

`fb_dpu_register()` 把当前屏幕注册为 DPU framebuffer 设备。

`fb_open()` 使用 `CONFIG_MIDDLEWARE_FB_DPU_NAME` 打开设备并返回独占句柄。

`fb_get_info()` 返回内部 framebuffer 信息：

| 字段 | 含义 |
| --- | --- |
| `width` | 可见宽度，单位像素 |
| `height` | 可见高度，单位像素 |
| `format` | 像素格式，三个示例使用 ARGB8888 |
| `bytes_per_line` | 每行字节数，也就是 stride |
| `bytes_per_frame` | 单帧字节数 |
| `frame_count` | 内部帧数，示例使用两帧 |
| `fb_mem` | 第一帧起始地址 |

第 `i` 帧地址：

```c
uint8_t *frame = (uint8_t *)info.fb_mem +
                 (size_t)i * info.bytes_per_frame;
```

每行像素跨度：

```c
uint32_t stride = info.bytes_per_line / sizeof(uint32_t);
```

图片复制和镜像生成都按 `stride` 换行，不把可见宽度直接当作下一行偏移。

### 6.2 启动和提交

```c
error_code_t fb_enable(fb_handle_t *handle);
error_code_t fb_pan_display(fb_handle_t *handle, uint32_t frame_index);
error_code_t fb_disable(fb_handle_t *handle);
error_code_t fb_close(fb_handle_t *handle);
```

`fb_enable()` 初始化和启动显示硬件，但不会自动提交第一帧。

`fb_pan_display()` 完成以下工作：

1. 检查帧索引。
2. 等待上一帧扫描结束。
3. 配置当前帧的描述符。
4. 提交给 DPU。
5. 等待新的 `DISPLAY_END`。
6. 对 SLCD 等待 DBI 寄存器接口排空。

`fb_disable()` 停止显示硬件。`fb_close()` 关闭句柄；如果设备仍处于 enabled
状态，`fb_close()` 会返回 `IM_ERR_BUSY`。

### 6.3 可选接口

本组示例不调用外部图层接口：

```text
fb_set_config()
fb_enable_config()
fb_disable_config()
```

应用已有自己的图像地址时，可以使用这些接口切换到外部图层。外部缓存在
`fb_disable()` 完成前必须保持有效。

用于诊断帧结束次数的接口：

```c
error_code_t fb_get_frame_end_count(fb_handle_t *handle, uint64_t *count);
```

该计数只用于观察 `DISPLAY_END` 是否持续发生，不直接等同于面板刷新率。

## 7. 启动流程

三个示例使用相同的 `main()` 流程：

1. 调用 `board_display_config.init()`。
2. 调用 `panel_get()` 取得当前屏幕描述。
3. 调用 `fb_dpu_register(panel)`。
4. 调用 `fb_open()`。
5. 调用 `fb_get_info()`。
6. 向两帧缓存写入原图和水平镜像。
7. 对两帧执行 cache clean。
8. 调用 `fb_enable()`。
9. 调用 `fb_pan_display(handle, 0)` 提交原图。
10. TFT050 等待 300 ms。
11. 打开背光。
12. 每秒切换原图和镜像。

示例直接使用 FB 返回的 ARGB8888 双缓冲信息。屏幕信息、帧缓存和描述符由 FB
驱动统一维护。

## 8. 图片和镜像

KWH035 使用 320 x 480 的 ARGB8888 图片，TFT070 和 TFT050 使用 1024 x 600 的
ARGB8888 图片。

CMake 为当前示例传入：

```text
DPU_FB_PHOTO_PATH
```

示例文件使用 `IM_INCBIN()` 把对应资源编入固件。读取代码直接位于
`dpu_fb_example.c`：

```c
IM_INCBIN(dpu_fb_photo,
          IM_INCBIN_STRINGIFY(DPU_FB_PHOTO_PATH));
```

`dpu_fb_draw_photo()` 有两种输出：

1. 原图：逐行复制图片。
2. 镜像：每行从右向左复制，生成水平镜像。

frame 0 写入原图，frame 1 写入镜像。两帧只生成一次，随后通过
`fb_pan_display()` 反复切换，不需要在每帧之间重画整张图片。

## 9. 双缓冲

示例使用两块 framebuffer：

```text
frame 0：原图
frame 1：水平镜像
```

主循环：

```c
os_msleep(DPU_FB_SWITCH_INTERVAL_MS);
shown ^= 1U;
ret = fb_pan_display(handle, shown);
```

切换周期为 1000 ms。原图和镜像都已经写完并完成 cache clean，运行过程中不修改
正在显示的缓存，可以避免画面只更新一半。

TFT 和 DSI 在帧边界切换新地址。SLCD 在切换描述符前等待上一帧结束，并等待 DBI
接口排空。

## 10. Cache 一致性

CPU 写入 framebuffer 后，像素可能仍在 D-Cache 中。DPU 通过 DMA 读取主存，因此
必须执行：

```c
sys_cache_data_clean_by_addr(info.fb_mem,
                             (size_t)info.bytes_per_frame *
                             info.frame_count);
```

这一步在两帧图片和镜像生成完成后执行一次。示例运行期间像素内容保持不变，所以
不需要每帧重复 clean。

如果应用需要在运行期间更新 framebuffer，应在提交前 clean 被修改的范围，或者
clean 整个即将提交的帧。

## 11. 背光

流程为先提交首帧，再打开背光：

```text
fb_enable()
  -> fb_pan_display(0)
  -> TFT050: os_msleep(300)
  -> backlight_set(true)
```

TFT050 在 DSI 首帧稳定后打开背光。KWH035 和 TFT070 在首帧提交完成后直接打开
背光。

关闭背光时 DPU 仍可能正常扫描，因此串口打印示例日志不能代替背光和屏幕状态检查。

## 12. 编译

以下命令在 SDK 根目录执行。

### 12.1 KWH035

```sh
tools/imde/bin/imde use-defconfig \
  code/examples/dpu/defconfigs/example_kwh035_fb_defconfig
tools/imde/bin/imde \
  -D SDK_APP_DIR=code/examples/dpu/example_kwh035_fb \
  configure --fresh
tools/imde/bin/imde build
```

### 12.2 TFT070

```sh
tools/imde/bin/imde use-defconfig \
  code/examples/dpu/defconfigs/example_tft070_v50a03t_fb_defconfig
tools/imde/bin/imde \
  -D SDK_APP_DIR=code/examples/dpu/example_tft070_v50a03t_fb \
  configure --fresh
tools/imde/bin/imde build
```

### 12.3 TFT050

```sh
tools/imde/bin/imde use-defconfig \
  code/examples/dpu/defconfigs/example_tft050_v30a21c_fb_defconfig
tools/imde/bin/imde \
  -D SDK_APP_DIR=code/examples/dpu/example_tft050_v30a21c_fb \
  configure --fresh
tools/imde/bin/imde build
```

切换示例时必须同时切换 defconfig 和 `SDK_APP_DIR`。构建缓存会保留上一次的应用
目录，建议使用全新的构建目录或执行干净配置。

配置要求：

| 配置 | KWH035 | TFT070 | TFT050 |
| --- | --- | --- | --- |
| `CONFIG_MIDDLEWARE_FB` | 必需 | 必需 | 必需 |
| `CONFIG_DRIVER_DPU` | 必需 | 必需 | 必需 |
| `CONFIG_DRIVER_DSI` | 必需，TTL | 必需，TTL | 必需，DSI |
| `CONFIG_DEVICE_LCD_KWH035` | 必需 | 不需要 | 不需要 |
| `CONFIG_DEVICE_LCD_TFT070_V50A03T` | 不需要 | 必需 | 不需要 |
| `CONFIG_DEVICE_LCD_FW050TFT_V30A21C` | 不需要 | 不需要 | 必需 |

CMake 只检查当前示例需要的功能和屏幕驱动，不检查固定板型号。

恢复默认应用：

```sh
tools/imde/bin/imde -D SDK_APP_DIR= configure
tools/imde/bin/imde build
```

## 13. 烧录和预期现象

烧录文件：

```text
build/artifacts/spl_with_zero.bin
```

串口使用 UART0，115200 8N1。

正常运行现象：

1. 屏幕显示与分辨率一致的风景图。
2. 约 1 秒后切换成同一张图的水平镜像。
3. 原图和镜像持续交替。
4. 画面、颜色和边界完整。
5. 长时间运行没有错误日志。

参考日志：

```text
fb example: kwh035 320x480 interface=SLCD, landscape and mirror
fb example: tft070_v50a03t 1024x600 interface=RGB, landscape and mirror
fb example: fw050tft_v30a21c 1024x600 interface=DSI, landscape and mirror
```

时间戳和行号会随构建变化。

## 14. 像素时钟

FB 驱动根据面板驱动中的刷新率和 timing 计算目标像素时钟。串口常见日志：

```text
dpu: panel pixel clock want=18432000Hz got=18181818Hz
dpu: panel pixel clock want=52284960Hz got=50000000Hz
dpu: panel pixel clock want=57142858Hz got=57142857Hz
```

`want` 是面板 timing 计算出的目标值，`got` 是当前时钟树整数分频后实际可得到的
值。两者不要求完全相等。画面稳定、`fb_pan_display()` 持续返回成功且没有 underrun
时，该差异本身不表示失败。

## 15. 常见问题

### 15.1 串口有日志但屏幕全黑

依次检查：

1. 背光是否打开。
2. 屏幕电源、复位和连接器方向。
3. 当前 defconfig 是否启用了对应屏幕驱动。
4. 当前示例的 GPIO 和 pinmux 是否与实际板卡一致。
5. `fb_pan_display()` 是否持续成功。
6. 是否存在 DSI、DPU、描述符或 underrun 错误。

### 15.2 原图和镜像没有切换

检查 `fb_pan_display()` 的返回值、`DISPLAY_END` 是否持续到达，以及主循环是否仍在
运行。SLCD 超时还应检查 TE、DBI 写时序和屏幕状态。

### 15.3 画面撕裂

当前示例运行期间不修改 framebuffer。若应用需要动态更新画面，应只修改未显示的帧，
并在提交前完成对应 cache clean，避免在 DPU 扫描当前帧时修改该帧。

### 15.4 颜色异常

示例按标准 RGB 顺序生成和显示图片，不进行软件 R/B 交换或颜色补偿。若目标板
颜色异常，请检查连接器、排线、数据通道和屏幕方向。

### 15.5 `fb_open()` 返回 `IM_ERR_NO_MEMORY`

检查 PSRAM 容量、两帧 ARGB8888 缓存、行尾对齐和其它模块的 PSRAM 占用。

### 15.6 `fb_pan_display()` 超时

检查：

1. `fb_enable()` 是否成功。
2. 帧索引是否有效。
3. `DISPLAY_END` 是否持续到达。
4. DSI 是否进入视频模式。
5. DPU 和面板像素时钟是否正常。
6. 描述符和 framebuffer 地址是否有效。

### 15.7 持续 underrun

检查 PSRAM 上是否有其它大流量模块、burst 是否被修改、cache clean 是否遗漏，以及
DPU 读取缓存是否与显示 timing 匹配。

## 16. 移植到目标板

更换底板时只修改当前示例的 `board_display.c`：

1. 修改 `s_pinmux[]` 中的 GPIO、function、pull 和 slew。
2. 修改复位、电源和背光 GPIO。
3. 调用对应屏幕驱动的 `set_pins()`。
4. 保持 `board_display_config` 三个接口不变。

更换屏幕或分辨率时还需要：

1. 选择新的屏幕驱动和 `CONFIG_DEVICE_LCD_*`。
2. 创建新的 defconfig。
3. 准备与分辨率一致的 ARGB8888 图片。
4. 修改示例中的图片宽度和高度宏。
5. 修改 CMake 中的 `DPU_FB_PHOTO_PATH`。

当前图片尺寸固定为 320 x 480 或 1024 x 600。示例不提供缩放、旋转、YUV 转换和
运行时分辨率适配。

## 17. 适用范围

1. 示例只使用 ARGB8888 内部 framebuffer。
2. 示例固定使用两帧缓存。
3. 示例显示风景图和水平镜像，并通过双缓冲持续交替。
4. 示例启动后持续循环显示，可通过串口日志和屏幕状态确认运行情况。
5. 图片尺寸与应用中定义的宽度、高度保持一致。
6. 目标板的板级差异由各自的 `board_display.c` 实现。

## 18. 快速检查

1. defconfig、`SDK_APP_DIR` 和屏幕是否对应。
2. `board_display.c` 是否没有 HAL 调用。
3. 并行屏幕的数据和控制 pinmux 是否与实物连接一致。
4. 两帧是否分别写入原图和镜像。
5. 两帧是否完成 cache clean。
6. 是否先提交首帧再打开背光。
7. `fb_pan_display()` 是否持续成功。
8. 原图、镜像和颜色是否正常。
9. 串口是否存在 DSI、描述符、超时或 underrun 错误。
