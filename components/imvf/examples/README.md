## 公共头文件

[English](README.en.md) | 中文

应用可以继续使用 `#include "im_vf.h"` 作为单一 SDK 入口，也可以单独包含各模块。模块头文件是自包含的，不包含总入口头文件。所有头文件都在需要处提供 C/C++ linkage 保护。

| 头文件 | 内容 |
| --- | --- |
| `im_vf_types.h` | 共享错误码、图像/几何类型和不透明句柄 |
| `im_vf_frame.h` | 帧、图像辅助函数以及 retain/release |
| `im_vf_camera.h` | 相机配置、状态、句柄和传感器控制 |
| `im_vf_i2d.h` | I2D 配置以及独立 init/process/deinit |
| `im_vf_scaler.h` | Scaler 配置以及独立 init/process/deinit |
| `im_vf_display.h` | 层/源/provider 配置、合成和显示控制 |
| `im_vf_graph.h` | 组合流/Graph 配置、订阅和统计 |
| `im_vf_capability.h` | 编译能力查询；现有保留的 H264 条目仍在此 |
| `im_vf_debug.h` | 现有调试 API，保留现有调试特性保护 |
| `im_vf_osd.h` | 独立图像绘制和提交到显示的 OSD |
| `im_vf_jpege.h` / `im_vf_jpegd.h` | JPEG 编码/解码 |
| `im_vf_img_circular_buffer.h` | 图像环形缓冲区 |
| `im_vf_lvgl.h` | 与版本无关的 LVGL 适配器，依赖显示类型 |
| `im_vf_config.h` | 静态构建限制和默认值 |

例如，独立传感器控制只需要 `im_vf_camera.h`，独立旋转只需要 `im_vf_i2d.h`，采集/显示管线可按需包含 `im_vf_graph.h` 以及 `im_vf_jpege.h` 或 `im_vf_lvgl.h`。不要依赖 `im_vf_capability.h` 间接声明处理或 Graph API；请包含其所属模块或使用 `im_vf.h`。

`im_vf_display_fb.h` 有意保持独立：它包含 SDK 的 `fb.h` 以集成借用的帧缓冲句柄。总入口和其他公共头文件不引入 Camera、FB 或上游 LVGL SDK 头文件依赖。

这是一次声明/包含关系重组：公共函数签名、类型名、枚举值、结构体字段和布局保持不变。无论启用了哪些功能，公共模块配置类型都可见。运行时可用性仍由 Kconfig 和现有 stub 决定；头文件可见并不启用模块。环形缓冲区保留现有构建选项，没有禁用实现。调试声明保护保持不变。

以下示例直接使用模块头文件；`examples/main.c` 保留总入口，以演示单头文件入口仍然受支持。

## 示例

每个示例都有自己的 defconfig，并作为独立固件镜像构建。当 `CONFIG_IMVF_BUILD_EXAMPLES=y` 且未提供 `SDK_APP_DIR` 时，组件聚合器选择 `components/imvf/examples` 作为应用入口。

先在当前 shell 中从 SDK 工作区根目录加载 imde 构建工具。每个新终端在开始构建前运行一次：

```bash
source tools/imde/env.sh
```

然后选择每个 defconfig 并构建其固件镜像。常用示例配置包括：

```bash
# 1. imvf_cam_raw_defconfig
imde use-defconfig components/imvf/examples/defconfigs/imvf_cam_raw_defconfig
imde configure
imde build

# 2. imvf_cam_jpege_defconfig
imde use-defconfig components/imvf/examples/defconfigs/imvf_cam_jpege_defconfig
imde configure
imde build

# 3. imvf_cam_i2d_defconfig
imde use-defconfig components/imvf/examples/defconfigs/imvf_cam_i2d_defconfig
imde configure
imde build

# 4. imvf_cam_multi_stream_defconfig
imde use-defconfig components/imvf/examples/defconfigs/imvf_cam_multi_stream_defconfig
imde configure
imde build

# 5. imvf_cam_dual_raw_uvc_defconfig
imde use-defconfig components/imvf/examples/defconfigs/imvf_cam_dual_raw_uvc_defconfig
imde configure
imde build

# 6. imvf_cam_i2d_display_jpege_defconfig
imde use-defconfig components/imvf/examples/defconfigs/imvf_cam_i2d_display_jpege_defconfig
imde configure
imde build

# 7. imvf_cam_i2d_display_osd_defconfig
imde use-defconfig components/imvf/examples/defconfigs/imvf_cam_i2d_display_osd_defconfig
imde configure
imde build

# 8. imvf_cam_i2d_scaler_display_defconfig
imde use-defconfig components/imvf/examples/defconfigs/imvf_cam_i2d_scaler_display_defconfig
imde configure
imde build

# 9. imvf_cam_i2d_ipu_display_defconfig
imde use-defconfig components/imvf/examples/defconfigs/imvf_cam_i2d_ipu_display_defconfig
imde configure
imde build

# 10. imvf_cam_i2d_ipu_ui_overlay_defconfig
imde use-defconfig components/imvf/examples/defconfigs/imvf_cam_i2d_ipu_ui_overlay_defconfig
imde configure
imde build

# 11. imvf_cam_i2d_lvgl_defconfig
imde use-defconfig components/imvf/examples/defconfigs/imvf_cam_i2d_lvgl_defconfig
imde configure
imde build

# 12. imvf_image_lvgl_defconfig
imde use-defconfig components/imvf/examples/defconfigs/imvf_image_lvgl_defconfig
imde configure
imde build

# 13. imvf_provider_lvgl_defconfig
imde use-defconfig components/imvf/examples/defconfigs/imvf_provider_lvgl_defconfig
imde configure
imde build

# 14. imvf_lvgl_display_defconfig
imde use-defconfig components/imvf/examples/defconfigs/imvf_lvgl_display_defconfig
imde configure
imde build

# 15. imvf_external_i2d_lvgl_defconfig
imde use-defconfig components/imvf/examples/defconfigs/imvf_external_i2d_lvgl_defconfig
imde configure
imde build

# 16. imvf_external_i2d_lvgl_copy_defconfig
imde use-defconfig components/imvf/examples/defconfigs/imvf_external_i2d_lvgl_copy_defconfig
imde configure
imde build

# 17. imvf_external_i2d_lvgl_cached_defconfig
imde use-defconfig components/imvf/examples/defconfigs/imvf_external_i2d_lvgl_cached_defconfig
imde configure
imde build

# 18. imvf_jpegd_defconfig
imde use-defconfig components/imvf/examples/defconfigs/imvf_jpegd_defconfig
imde configure
imde build

# 19. imvf_h264_i2d_lvgl_defconfig
imde use-defconfig components/imvf/examples/defconfigs/imvf_h264_i2d_lvgl_defconfig
imde -D SDK_APP_DIR=components/imvf/examples configure
imde build
```

H.264/LVGL 示例循环读取 `/mscblk1p0/640x480.h264`：tinyh264 解码 I420，生产者转换为 NV12，I2D 旋转 270 度，然后 IPU 将其与 480x854 LCD 上的动态 LVGL 层合成。完整 defconfig 启用 SD 文件系统、解码器和显示依赖。输入必须为 640x480 Baseline/CAVLC Annex B H.264，最多一个参考帧，无 B 帧，文件大小不超过 1536 KiB。通过 `CONFIG_IMVF_H264_LVGL_EXAMPLE_INPUT_FILE` 和 `CONFIG_IMVF_H264_LVGL_EXAMPLE_FPS`（此 defconfig 为 25 FPS）设置输入路径和播放帧率。

其他示例 defconfig 位于同一目录。板级应用仍可覆盖 `SDK_APP_DIR`；组件发现与应用选择相互独立。示例使用当前公共的 `im_gpio.h` 和 `im_cache.h` API。LCD 电源稳压和背光操作由板级钩子实现，因为这些旧驱动接口不属于当前 SDK API。

### RAW8 采集

`im_vf_cam_raw.c` 示例跟随 Camera 驱动的输出格式，并使用现有的 `EXAMPLE_IM_VF_CAM_RAW_SAVE_YUV` 开关保存帧。进行 RAW8 采集时，保持目标板配置，并在配置/构建固件前启用传感器的 RAW8 输入：

```text
CONFIG_DEVICE_SENSOR_GC0308_DVP_RAW8=y
```

传感器输入和 Camera 输出分别选择。在 `code/devices/camera/gc0308/sensor_gc0308.c` 中，于 `gc0308_dvp_output_sensor_attr()` 内设置 `sensor_attr->output_pixel_format = CAMERA_PIXEL_FORMAT_RAW8`。示例不会覆盖该格式。现有相机 1、订阅者、5 fps 交付限制和无显示管线保持不变。确保 SD 卡挂载在 `/mscblk1p0`。首帧日志报告格式、尺寸、stride 和载荷大小；保存日志打印文件路径和写入字节数。每个交付帧都保存为 `im_vf_cam_raw_f<sequence>_<width>x<height>_<format>.raw`（RAW8，包括行填充）或其他格式的 `.yuv`，sequence 按每个交付帧递增一次。保存失败会记录日志并跳过其 sequence 号。

恢复原始相机输出时，将驱动输出格式改回 `CAMERA_PIXEL_FORMAT_NV12`。将 `EXAMPLE_IM_VF_CAM_RAW_SAVE_YUV` 设为 `0` 可禁用保存。

# IMVF 组件

`imvf` 是可复用的视频流运行时。公共头文件位于 `include/`，实现和私有后端头文件位于 `src/`。组件使用当前 SDK 的 `im_camera` 和 `im_jpege` 中间件，不构建旧 SDK 或 `*_legacy.c` 后端。

首个迁移配置启用相机采集和 JPEGE。I2D、scaler、显示、IPU、OSD 和调试路径保持源码兼容，并在对应 SDK 中间件启用时通过 `CONFIG_IMVF_ENABLE_*` 符号选择。

应用应通过 `im_vf_subscribe()` 消费帧，不应直接调用相机采集函数。特定板卡的应用可以在启动图之前注册传感器。

## 通用帧与显示源模型

当前公共 Graph 模型使用一个 SDK 拥有的静态 Graph 槽位。通过 `im_vf_graph_create()` 获取，通过 `im_vf_graph_destroy()` 释放；不要分配、释放或复制 `im_vf_graph_t`。槽位使用期间再次创建会返回 `IM_VF_ERR_BUSY`。复制句柄不会创建另一个所有者；成功销毁后应丢弃所有副本。一个 Graph 可以包含多个相机/生产者流，但当前平台一次只允许一个活动显示 Graph。

```c
im_vf_graph_t *graph = NULL;
int ret = im_vf_graph_create(&graph);
if (ret == IM_VF_OK)
    ret = im_vf_graph_init(graph, &cfg);
if (ret == IM_VF_OK)
    ret = im_vf_graph_start(graph);

/* On exit, destroy performs stop/deinit. On failure, keep graph and retry. */
if (graph != NULL) {
    int destroy_ret = im_vf_graph_destroy(&graph);
    if (destroy_ret != IM_VF_OK) {
        /* Keep the owning context and graph handle; retry cleanup later. */
    }
}
```

`im_vf_graph_deinit()` 释放运行时资源但保留静态槽位，允许同一句柄再次初始化。`destroy()` 是最终释放；只有清理成功后才把句柄设为 NULL。

相机帧在 `image.frame_id` 中保留 SDK 的 `sequence`，在 `image.timestamp` 中保留其 `timestamp_us`。时间戳是帧完成时间（自启动以来的微秒数），不一定是传感器曝光时间。IMVF 在出队时不重新编号帧或替换时间戳。帧 ID 可能为零、跳号、回绕，或在采集恢复时重新开始；它们不是不同相机之间共享的全局 ID。应用侧排序检查必须考虑这些语义。

Camera 后端通过公共 `camera_wait_frame_info()` 中间件 API 返回完整的 SDK `camera_frame_info_t`。SDK 的对齐缓冲区容量（`size`）不替代 IMVF 的图像载荷 `data_size`；现有格式、stride 和 UV 布局仍来自 Camera 状态。像素缓冲区所有权不变：最后一个 RAW 引用通过 `camera_put_frame()` 归还 `vaddr`。

Graph I2D/scaler 输出、复制的订阅和视频缓存继承输入元数据。所有图像环形缓冲区写入器都保留它；读取接受 ID 0。`write_latest()` 可能丢弃待处理的旧图像而不重新编号。独立 I2D/scaler API 保持其现有元数据行为，纯 IMAGE/PROVIDER 显示输出保留其显示生成的 ID 和时间戳。

### 相机运行时控制

在 `im_vf_graph_start()` 打开相机后，获取现有借用的 SDK 句柄并使用同步控制：

```c
void *camera_handle = im_vf_camera_get_handle(graph, camera_id);
uint32_t fps;
int ret;

if (camera_handle == NULL)
    return IM_VF_ERR_BAD_STATE;
ret = im_vf_camera_set_fps(camera_handle, 20U);
if (ret != IM_VF_OK)
    return ret;
ret = im_vf_camera_get_fps(camera_handle, &fps);
if (ret != IM_VF_OK)
    return ret;
```

同一句柄支持 `im_vf_camera_set_gain/get_gain` 和 `im_vf_camera_set_exposure/get_exposure`。值使用 SDK/传感器单位原样传递。传感器能力和范围检查仍位于 SDK 中；FPS 读回报告传感器配置，而不是实测交付速率。Getter 输出仅在成功时可用。空句柄/输出参数返回 `IM_VF_ERR_INVALID_ARG`；SDK 失败会记录原始状态并返回 `IM_VF_ERR_DRIVER`。未构建 Camera 时返回 `IM_VF_ERR_NOT_SUPPORTED`。

调用方必须在每次调用期间保持 Camera 存活，并在 Graph 销毁前完成控制。成功 deinit/destroy 后不要保留句柄；应用下次打开 Graph 时重新获取。SDK 串行化传感器访问；这些包装器不增加锁或 Graph 所有权检查。它们不打开/启动相机、不把值持久化到 Graph 配置、不改变显示或订阅 FPS，也不暂停自动曝光。应用需协调手动增益/曝光与 AE。运行时控制使用 `uint32_t`，不改变现有初始 `camera.fps` 配置布局。

`frame_source` 有意不设计为显示私有对象。相机采集、MJPEG/H264 解码、本地文件播放和应用生成的图像都填充同一个非拥有的 `im_vf_frame_t` 描述符，并调用：

```c
im_vf_frame_init(&frame);
frame.stream_id = 0;
frame.frame_type = IM_VF_FRAME_CAM_RAW;
frame.image.format = IM_VF_FMT_NV12;
frame.image.width = width;
frame.image.height = height;
frame.image.stride[0] = stride;
frame.image.stride[1] = stride;
frame.image.vaddr[0] = y;
frame.image.vaddr[1] = uv;
frame.image.data_size = im_vf_img_calc_size(IM_VF_FMT_NV12,
                                             width, height, stride);
im_vf_graph_submit_frame(graph, &frame);
```

`im_vf_push_camera_frame()` 作为兼容包装保留。显示层 API 使用 `im_vf_image_t image` 表示静态或 provider 缓冲区。

每个启用的层只有一个源，由 `layer.source.type` 显式选择。零初始化的源为 INVALID。不存在旧源字段或配置优先级规则。源使用匿名 union，从 C11 和 C++11 可用：

```c
im_vf_display_layer_cfg_t *layer = &cfg.displays[0].layers[0];
layer->layer_id = 0;
layer->enable = true;
layer->source.type = IM_VF_DISPLAY_SOURCE_STREAM;
layer->source.stream.stream_id = 1;
layer->source.stream.frame_type = IM_VF_FRAME_I2D;

/* A static non-owning image: keep its pixels valid for all display reads. */
layer = &cfg.displays[0].layers[1];
layer->layer_id = 10;
layer->enable = true;
layer->source.type = IM_VF_DISPLAY_SOURCE_IMAGE;
layer->source.image = image;

/* Alternatively use a provider for dynamically changing pixels. */
layer->source.type = IM_VF_DISPLAY_SOURCE_PROVIDER;
layer->source.provider.instance = &adapter.provider;
layer->source.provider.policy = IM_VF_BUFFER_BORROW;
```

SOURCE_STREAM 选择 `source.stream.stream_id`，不受 `im_vf_display_bind_stream()` 影响。要跟随显示当前流，配置 SOURCE_DISPLAY_STREAM：

```c
cfg.displays[0].source_stream_id = 1;
layer = &cfg.displays[0].layers[0];
layer->source.type = IM_VF_DISPLAY_SOURCE_DISPLAY_STREAM;
layer->source.stream.frame_type = IM_VF_FRAME_I2D;
```

SOURCE_DISPLAY_STREAM 忽略本地 `source.stream.stream_id`，并在 `im_vf_display_bind_stream()` 切换时跟随 `display.source_stream_id`。两种源类型都通过 `source.stream.frame_type` 选择 INPUT、I2D 或 SCALED。没有单独的选择字段或保留流 ID。仅包含 SOURCE_STREAM 层的显示不需要配置 `display.source_stream_id`。相机和外部解码/文件/生成流使用相同源模型；transport 和解码仍由生产者负责。

IMAGE 像素是借用的，不会因源描述符而变为可写。`im_vf_display_update_layer_buffer()` 只在 Graph 停止时替换 IMAGE；它会拒绝两种 stream 源类型和 PROVIDER，而不改变源类型。PROVIDER BORROW 保持读租约直到硬件完成。COPY_ON_UPDATE 保留现有私有缓存，并在复制后释放生产者。provider NO_UPDATE 可以复用现有 COPY 缓存；BORROW 必须获取新的读租约，不能复用已释放的指针。逐帧图像描述符与源配置分离。

ARGB8888 输入使用 straight、非预乘的逐像素 alpha。其他输入格式不透明。混合参数是内部组件策略，不是公共层设置。当前 IMVF API 不暴露预乘外部输入和自定义逐层不透明度。层顺序仍遵循 `layer_id`，独立于源类型以及 IPU 背景/channel0 选择。

这是未发布组件的源/ABI 破坏性清理；请重新构建所有消费者。现有 IMVF 显示示例、IMAE 示例和 smart-track 应用已一起迁移。

软件画布分配通过 `im_vf_display_cfg_t.allow_canvas_fallback` 显式启用，默认关闭。单个原生流层会复制到 FB 驱动自带的两个内部缓冲区中，因此相机/解码器内存在提交后可以立即释放。IPU PSRAM 输出使用两个槽位，并配合 FB 中间件的 next-pan 显示结束等待，避免复用仍在扫描的槽位。IMVF 不会每帧调用 `fb_disable_config()`；该函数只用于从外部层切回 FB 自有的缓冲区。

软件 OSD 默认在 IPU 完成之后、FB 提交之前在自有输出上绘制。Graph 准备只排队输出和一个小几何描述符。现有 `imvf_display` 工作线程在 OSD 互斥锁下快照最新启用的框列表，解锁、绘制并提交。它绝不为 OSD 保留 UI 或视频输入。普通 FB 渲染使用同一延迟阶段；独立同步 FB 调用在同步 pan 前完成绘制。没有新的公共配置或逐帧框队列/分配。

私有构建宏 `IM_VF_DISPLAY_OSD_DRAW_ON_FB` 默认为 `1`。使用 `-DIM_VF_DISPLAY_OSD_DRAW_ON_FB=0` 构建组件可恢复之前的绘制位置和显式 IPU OSD staging 权限。该开关作用于整个组件；不是运行时逐显示选项。使用默认值时，`enable_osd=true` 不再仅因 OSD 而要求 `allow_canvas_fallback=true`。Grey/GREY 转换和不支持的几何尺寸仍可能需要 staging 及其现有权限。不支持的 native 输出布局保留现有 Graph 输出池回退；BUSY 绝不分配另一个池。

居中全宽 NV12 视频路径（可选叠加一个完全包含的 ARGB8888 UI）将 IPU 输出直接写入完整 LCD 输出缓冲区的对应区域。显示工作线程在 OSD 前填充顶部/底部黑边。小 UI 示例使用 480x640 背景、channel0 位于 (40,74)，输出区域为 480x854 NV12 图像中的 (0,106,480,640)。当可以借用 native FB 存储时，这避免了 614880 字节的几何 staging 分配。全屏 ARGB UI 合成同样避免 OSD 专用的 460800 字节 NV12 视频 staging。其他格式/几何、UI 超出视频范围以及 grey staging 保留旧回退。DISPLAY 消费者的输出大小和格式不变。

业务可见差异：输出 OSD 位于已合成 UI 之上；不透明控件/弹窗可能被框覆盖。OSD 在提交时使用最新列表，因此 update/clear/disable 可以影响已经准备的帧。列表没有帧 ID，不保证算法/帧匹配。色彩空间转换后绘制可能改变调色板像素，不同于转换前绘制。保留旧裁剪域：全屏 UI 合成为视频局部，原全屏几何 staging 和普通 FB 复制为完整输出。NV12/NV21/GREY/RGB565/ARGB8888/YUYV 绘制无分配；YUYV 使用打包的 Y0,U,Y1,V 组。裁剪边界绝不写裁剪外的共享 chroma。现有 RAW/I2D/SCALED 算法/JPEG/UVC 输入、provider 策略、grey 处理、刷新请求、槽位背压和 LVGL 交接约定保持不变。IPU 工作仍可运行在输入路径上；此改动移动 OSD，不移动 IPU 调度。真实像素/alpha、缓存边界、弹窗重叠和时序需要板级验证。IPU_DPU 和 IPU_FB_CONTINUOUS 仍不支持。

## 通用层与 LVGL 集成

`imvf_external_i2d_lvgl_cached` 使用真实 SD JPEG 输入：JPEGD -> NV12 -> I2D -> 带动态 LVGL UI 的硬件 IPU。两个所需 SD 文件、尺寸、构建命令和板级检查见 `JPEG_LVGL_TEST.md`（当前仓库快照未包含该文件）。示例直接调用现有 JPEGD/Graph API 并复用公共 LVGL GUI 循环；它没有单独的 JPEG 源包装器或 UI 定时器。

七个独立示例覆盖仅 LVGL、相机、外部 STREAM、IMAGE、PROVIDER、显式 UI 复制和视频缓存。每种模式都有自己的源文件和 defconfig，上电后自动启动，无需模式切换或自定义测试命令。

`CONFIG_IMVF_ENABLE_LVGL` 构建 `im_vf_lvgl.h` 及其可选显示适配器。通过现有中间件版本选择 LVGL8 或 LVGL9。示例文件和 defconfig 名称使用版本中立的 `lvgl`；集成 API 和 provider 也与版本无关。不修改上游 LVGL 源码。

适配器的 init 只构造 provider。使用 `&adapter.provider` 配置 provider 层，并将受管显示的 `start_suspended = true`，然后：

```c
im_vf_graph_init(graph, &cfg);
im_vf_graph_start(graph);
im_vf_lvgl_adapter_set_route(&adapter, IM_VF_LVGL_ROUTE_GRAPH, 3000);
/* Start/continue the GUI loop; handoff does not wait for its first frame. */
```

检查每个返回值。退出时先返回 `IM_VF_LVGL_ROUTE_DIRECT`，再停止/反初始化 Graph，并反初始化适配器。Graph stop/deinit 在存在活动受管输出借用时拒绝操作，且不改变其生命周期状态。LVGL panel 拥有已打开的 FB；IMVF 借用呈现权，绝不关闭该借用。切换 DIRECT 只排空显示工作：采集、编码和算法可以继续。同步切换应在应用控制线程中运行，绝不能在 GUI 锁内或 Graph/provider 回调内运行。不添加 SDK 控制线程。硬件调用保留其中间件 stop/pan 超时边界；软件等待共享调用方的绝对截止时间。

共享 UI 使用两个 FULL ARGB8888 缓冲区。每次合成都会重新获取最新完整 UI 的读租约，即使内容未变。BORROW 不增加第三份 UI 分配；COPY_ON_UPDATE 仍可选。在 480x854 下，两个 UI 缓冲区占用 3,279,360 字节，UI 复制模式额外占用 1,639,680 字节。两个 native FB 槽位是首选 IPU 输出；只有当其布局/对齐/所有权无法使用 native 槽位时才分配额外输出池。视频缓存保持独立。在暂停的 STREAM 上进行独立 UI 刷新需要显式缓存的视频图像。

当前 Graph 显示支持阻塞 FB 和 IPU_FB_SINGLE。其他 IPU/FB 组合继续返回 NOT_SUPPORTED。其未来后端必须持有 provider token 直到读取真正退役，并在返回 native 输出前排空；LVGL/provider API 不编码这些后端组合。失败交接会保留已完成阶段以便重试。硬件 FB stop 失败会被隔离直到复位，因为当前驱动即使 stop 失败也会清除其 enabled 标志；重复 disable 无法证明内存安全。

两个 LVGL 版本仍需要板级验证：测试每个独立 profile、移动视频上的不变 UI、独立 UI 刷新、重复 DIRECT/GRAPH 交接以及 stop/deinit 清理。主机检查不能证明 LCD 时序、无撕裂/欠载或硬件上的 DMA/cache 正确性。

## JPEG 软件解码

在 `examples/defconfigs/imvf_jpegd_defconfig` 中选择独立配置，以从 `examples/main.c` 运行文件输出示例。它使用与其他 IMVF 示例相同的 G32S103 SK SLT 板级/启动基线；实际硬件必须提供板级存储注册和挂载。

启用 `CONFIG_IMVF_ENABLE_JPEGD` 构建迁移后的 `im_vf_jpegd` 服务和 TurboJPEG 后端。SDK 第三方库 `code/third_party/jpeg-turbo` 会自动选择。支持七种输出格式和调用方拥有的对齐输出缓冲区；不使用 JPEGD 硬件中间件。配置、示例和限制见[解码与文件输出指南](resource/README.md)。

## 外部图像数据输入

`im_vf_external_input.c` 使用 `im_vf_graph_submit_frame()` 提交一张内嵌图像，通过 `IM_VF_FRAME_INPUT` 订阅接收，然后销毁 Graph 并释放生产者引用。它不使用相机、显示、SD 卡、文件 I/O 或运行时转换。

选择方式有两种：应用 `defconfigs/imvf_external_input_defconfig`（`tools/imde/bin/imde use-defconfig components/imvf/examples/defconfigs/imvf_external_input_defconfig`），或保留板卡可用配置并在现有 IMVF 示例选择中选择 `CONFIG_IMVF_EXAMPLE_EXTERNAL_INPUT=y`，同时设置 `CONFIG_IMVF_BUILD_EXAMPLES=y`。选择示例只替换镜像入口；不要替换板卡的启动、内存或传感器配置。

默认样本为 `resource/input_640x480_raw10.bin`：640x480 RAW10、stride 1280、614400 字节，小端两字节容器，低 10 位有效。它只在选择本示例时链接，因此其他示例镜像不携带这 614400 字节 blob。见[样本说明](#external-input-sample)以及 `defconfigs/imvf_external_input_defconfig` 中的现成镜像入口。

### 外部输入样本

`resource/input_640x480_raw10.bin` 由 `im_vf_external_input.c` 嵌入；它不是 JPEG 解码器输入，也无需复制到 SD 卡。来源是在 #24 板上通过 IMVF 采集的 640x480 GC0308 RAW8 帧（`im_vf_cam_raw_f000001_640x480_RAW8.raw`，307200 字节）。

每个 RAW8 字节离线转换为 `RAW10 = RAW8 << 2`，存储为小端 16 位值，高 6 位为零。生成文件为单平面、640x480、stride 1280、614400 字节。这是 IMVF 的 `IM_VF_FMT_RAW10` 容器布局，不是打包 MIPI RAW10（4 像素/5 字节）。转换不增加传感器精度，也不改变 Bayer 顺序。固件直接使用生成的字节，不进行转换或文件 I/O。

测试其他图像格式时，将数据放入 `resource/` 并修改 `im_vf_external_input.c` 顶部的文件路径：

```c
IM_INCBIN(example_input,
          "../components/imvf/examples/resource/input_640x480_raw10.bin");
```

同时更新同一文件中的 `s_input_image`：宽度、高度、格式、各平面 stride 和地址。不需要 CMake 或 Kconfig 样本选择。这些是现有 `im_vf_image_t` 字段，不是新的样本接口。例如连续 NV12 的 plane 1 从 `example_inputData + stride[0] * height` 开始，并拥有自己的 stride。嵌入文件必须包含所有描述的平面和行填充。字节数取自嵌入文件；IMVF 验证布局。`IM_INCBIN` 也是 MSCALER、IPU 和 JPEGD 示例使用的 SDK 辅助工具。相对路径遵循其默认 SDK `build/` 约定。修改二进制样本内容后，重新构建示例对象以嵌入新字节；二进制文件不是 C 预处理器依赖。

启动时检查 IMVF 输入日志和示例的 `received` 日志，确认格式、尺寸、stride 和字节数符合预期。不支持或无效的输入会报告提交错误码和布局。这验证外部提交和引用交付，不验证图像处理或真实 RAW10 传感器/DMA 采集路径。它不执行像素比较或文件导出。

## Graph 输出缓冲区与显示工作线程

Graph 输入处理可以同步准备输出（CPU 复制/OSD 或单次 IPU），但绝不等待 FB pan。单个 `imvf_display` 工作线程通过现有阻塞 FB API 呈现自有结果。它还处理仅 UI 刷新以及生产者无法获取合成锁或输出时的待处理准备。没有独立刷新设置的显示使用同一工作线程；没有显示的 Graph 不创建它。

Native FB 有两个永久 `im_vf_frame_t` 描述符。它们的引用计数覆盖写入者、排队结果、待处理/当前扫描以及 DISPLAY 观察者。槽位间距遵循 `fb_info.bytes_per_frame`；实际格式、尺寸和平面 stride 属于每个输出。Prepare/acquire 使用短状态保护，独立于阻塞 FB IO。预热和普通 FB 复制使用同一租约。当读取者仍保留槽位时，将 FB 返回 native LVGL 或关闭它会返回 BUSY。

预览队列最多包含一个可替换结果。选中的 STREAM 阶段在准备延迟时保留有界的最新输入引用；未选中的阶段不保留。这不会分配另一个完整视频副本，但会消耗源池槽位直到释放。源池需要足够容量容纳算法消费者、一个待处理显示输入和一个写入者。`cache_display_frame` 为每个选定布局显式增加一个副本以支持仅 UI 刷新。缓存写入和 IPU 读取共享合成锁；只有自有输出被排队。UI 租约在确认单次输入消费后、FB 等待前释放。不确定的 IPU stop 保留输入和目标。

BUSY 不分配回退池。不支持的 native 布局使用 Graph 的两个有界布局池；固定的旧布局不会重建。选择回退时仍存在 native FB 分配。软件画布和 IPU staging 权限/格式限制保持不变。连续 IPU 和 IPU_DPU/IPU_LCD 仍不支持。此改动不修改 FB 驱动，也不解决此前讨论的 EOD 边界行为。

`im_vf_graph_get_memory_info()` 只在 `fb_capacity_bytes` 中统计 native 容量；`ipu_output_bytes` 统计额外 Graph 输出池。正常 native 复用报告 `ipu_output_bytes=0`，默认 DISPLAY 观察使用帧引用而非额外快照对。缓慢保留的观察者施加背压；当预览连续性比借用输出存储更重要时，请使用应用复制。DISPLAY 回调现在在显示工作线程上运行，而 RAW/I2D/SCALED 回调仍在生产者路径上。输入提交成功不报告后续 FB 失败；请使用现有 `presented/failures/last_error` 字段。
