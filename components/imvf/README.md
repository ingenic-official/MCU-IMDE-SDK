# IMVF 组件

[English](README.en.md) | 中文

`imvf` 是可复用的视频流运行时。公共头文件位于 `include/`，实现和私有后端头文件位于 `src/`。组件使用当前 SDK 的 `im_camera` 和 `im_jpege` 中间件，不构建旧 SDK 或 `*_legacy.c` 后端。

首个迁移配置启用相机采集和 JPEGE。I2D、scaler、显示、IPU、OSD 和调试路径保持源码兼容，并在对应 SDK 中间件启用时通过 `CONFIG_IMVF_ENABLE_*` 符号选择。

应用应通过 `im_vf_subscribe()` 消费帧，不应直接调用相机采集函数。特定板卡的应用可以在启动图之前注册传感器。

## 通用帧与显示源模型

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

`im_vf_push_camera_frame()` 作为兼容包装保留。显示层 API 使用 `im_vf_image_t image` 表示静态或提供方缓冲区。

软件画布分配通过 `im_vf_display_cfg_t.allow_canvas_fallback` 显式启用，默认关闭。单个原生流层会复制到 FB 驱动自带的两个内部缓冲区中，因此相机/解码器内存在提交后可以立即释放。IPU PSRAM 输出使用两个槽位，并配合 FB 中间件的 next-pan 显示结束等待，避免复用仍在扫描的槽位。IMVF 不会每帧调用 `fb_disable_config()`；该函数只用于从外部层切回 FB 自有的缓冲区。

## 示例

每个示例都有自己的 defconfig，并作为独立固件镜像构建。当 `CONFIG_IMVF_BUILD_EXAMPLES=y` 且未提供 `SDK_APP_DIR` 时，组件聚合器选择 `components/imvf/examples` 作为应用入口：

```text
imde use-defconfig components/imvf/examples/defconfigs/imvf_cam_raw_defconfig
imde configure
imde build
```

其他示例 defconfig 位于同一目录。板级应用仍可覆盖 `SDK_APP_DIR`；组件发现与应用选择相互独立。示例使用当前公共的 `im_gpio.h` 和 `im_cache.h` API。LCD 电源稳压和背光操作由板级钩子实现，因为这些旧驱动接口不属于当前 SDK API。

### H.264 编码

使用 `examples/defconfigs/imvf_h264e_defconfig`。该配置启用 `CONFIG_IMVF_EXAMPLE_H264_ENCODE`，默认选择 minih264e。要使用 x264，请运行 `imde menuconfig`，将 `H.264 software encoder backend` 改为 `x264`（`CONFIG_IMVF_H264E_BACKEND_X264`）；选择 `minih264e`（`CONFIG_IMVF_H264E_BACKEND_MINIH264E`）可切回。每个后端都会自动启用其所需的第三方库。`examples/CMakeLists.txt` 选择 `im_vf_h264e_encode_normal.c` 作为共享的 720p I/P 使用示例。

普通示例 `im_vf_h264e_encode_normal.c` 从 `/mscblk1p0/ui_720p_90f.yuv` 读取 90 帧原始 1280x720 I420 数据，以 GOP=30（三个 I 帧和 87 个 P 帧）编码，并将完整码流保存到 `/mscblk1p0/output.h264`，两种后端均如此。所有帧复用同一个输入帧缓冲区；minih264e 使用 256 字节对齐分配。共享示例使用 I420 和 CAVLC（`cfg.entropy_mode = IM_VF_H264_ENTROPY_CAVLC`），两种后端均支持。`fps=10.0f` 设置码流时序，不控制编码节奏；请设为源帧率以获得正确播放速度。帧率四舍五入到 0.001 FPS；`29.97f` 表示 2997/100，不会自动转换为 30000/1001。

共享 defconfig 启用 128 位 AIE 加速和 FPU，并为中断和 RTOS 切换启用 AIE 与 FPU 上下文保存。

在普通示例的 `cfg` 中设置 `gop`，无需修改后端：

- `1`：全 I 帧；`>1`：I/P 关键帧间隔（例如 `30` 表示 1 个 I 帧加 29 个 P 帧）。
- `0` 或省略：保持默认值（普通模式 30，低内存模式 1）。
- 低内存模式仅支持全 I 帧；大于 1 的值会返回 `IM_VF_ERR_NOT_SUPPORTED`。

修改示例配置后，请重新编译并烧录固件。

仅适用于 x264 的内存优化 720p（1280x720）、30 帧全 I 示例 `im_vf_h264e_i_encode_optimize.c` 读取单张图像 `/mscblk1p0/ui_720p.yuv`，仅写入最终 I 帧。运行该示例时，在 `examples/CMakeLists.txt` 的 `CONFIG_IMVF_EXAMPLE_H264_ENCODE` 分支中选择 `im_vf_h264e_i_encode_optimize.c` 和入口 `example_im_vf_h264e_i_encode_optimize_start`，并选择 `CONFIG_IMVF_H264E_BACKEND_X264`。

两个示例都包含使用流程、错误处理和完成消息；普通示例还会报告编码 FPS。两者都使用 `im_vf_h264e.h`；x264 支持 CAVLC/CABAC，minih264e 要求 CAVLC。启用服务需要 `CONFIG_IMVF_ENABLE_H264_SW`。服务接受 I420/NV12，并在单个编码会话上使用 `open`、`encode_frame`、`close`。每次成功的编码调用同步返回一帧。低内存编码使用 `im_vf_h264e_open_low_memory`，并直接填充返回的 NV12 图像。普通模式使用双参数 `im_vf_h264e_open`，并向 `encode_frame` 提供自己的输入图像。必须在同一会话的下一次调用前消费借用的 Annex-B 帧。编码服务/后端位于 `src/encoder/jpeg` 和 `src/encoder/h264`。

## JPEG 软件解码

在 `examples/defconfigs/imvf_jpegd_defconfig` 中选择独立配置，以从 `examples/main.c` 运行文件输出示例。它使用与其他 IMVF 示例相同的 G32S103 SK SLT 板级/启动基线；实际硬件必须提供板级存储注册和挂载。

启用 `CONFIG_IMVF_ENABLE_JPEGD` 构建迁移后的 `im_vf_jpegd` 服务和 TurboJPEG 后端。SDK 第三方库 `code/third_party/jpeg-turbo` 会自动选择。支持七种输出格式和调用方拥有的对齐输出缓冲区；不使用 JPEGD 硬件中间件。配置、示例和限制见[解码与文件输出指南](examples/resource/README.md)。

## H.264 软件解码

启用 `CONFIG_IMVF_ENABLE_H264D` 选择 tinyh264 后端。公共 `im_vf_h264d.h` API 为每个 Annex B 码流提供 create/decode/reset/destroy。解码会推进输入帧的 `data`/`size`，并将打包的 I420 复制到调用方拥有的存储中。每次调用前将图像 `data_size` 设置为缓冲区容量；调用后，非零的 `data_size` 表示已有可用帧。同一实例上的调用必须串行化。示例见[SD 卡测试](examples/resource/H264_TEST.md)。
