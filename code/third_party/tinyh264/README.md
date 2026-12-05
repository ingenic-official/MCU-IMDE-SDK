# tinyh264 SDK 移植

上游：[udevbe/tinyh264](https://github.com/udevbe/tinyh264)，基于 h264bsd。
版本 `0.0.7`，提交 `524a702b6d98f8b9271238fdda9a064a1e6861e7`。
保留 [Apache-2.0 许可证](LICENSE) 和原源码版权声明。

## 编译和目录

启用 `CONFIG_THIRD_PARTY_TINYH264=y`，组件依赖名为 `tp_tinyh264`。
使用 SDK newlib/PSRAM 堆，要求关闭 `CONFIG_OS_FREERTOS_USE_HEAP4`。

- `native/`：原生解码器，26 个 C 文件和 29 个头文件。
- `port/`：SDK 解码封装和内存适配。
- `include/`：业务使用的公开接口，包含 `tinyh264_decoder.h` 即可。

原生修改集中在 `h264bsd_util.h` 的内存宏、`h264bsd_dpb.c` 的大小溢出检查，
以及 `h264bsd_decoder.c/.h` 的内存错误清理、错误码和内部解码入口声明。
内存适配使用 SDK `malloc/free`，保证 16 字节对齐，检查分配运算溢出并提供内存统计。
底层堆边界及锁沿用 SDK。

## 接口

| 接口 | 用途 |
| --- | --- |
| `tinyh264_decoder_config_default` | 获取默认配置 |
| `tinyh264_decoder_create` | 创建实例；NULL 配置使用默认值 |
| `tinyh264_decoder_decode` | 解码，返回已消耗字节数和一帧 I420 图像 |
| `tinyh264_decoder_reset` | 释放缓存并重建状态，保留配置 |
| `tinyh264_decoder_destroy` | 释放实例，允许 NULL |
| `tinyh264_memory_get_stats` | 查询本核解码器申请量、峰值和分配失败次数 |

默认最大可见尺寸 1024x768、1 个参考帧、单次输入最多 256 KiB；
可在创建前修改配置，具体声明和返回值见 [tinyh264_decoder.h](include/tinyh264_decoder.h)。

## 输入输出约定

- 支持 8 位 YUV420、Baseline/Constrained Baseline、CAVLC、I/P 帧。
- 输入为完整 NAL 的 Annex B 裸码流；网络分片需先拼包，MP4/AVCC 需先解封装/转换。
- 输入会复制到内部可复用缓存，不会修改调用方数据；reset/destroy 释放缓存。
- 返回 `TINYH264_FRAME_READY` 时先消费图像，再按 `*consumed_out` 前移并提交余下输入。
  补偿上一幅图像时可能消耗 0 字节，此时处理该图像并重试相同余下输入。
- 返回 `TINYH264_OK` 表示该输入已处理、暂时无图像；NULL 加 0 长度为空操作，不是流结束 flush。
- 输出固定为 I420/YUV420P。`width/height` 和 Y/U/V 地址已应用 SPS 裁剪，
  按各平面的 stride 逐行访问；图像指针在下一次 decode/reset/destroy 后失效，不可自行释放。
- 同一实例在任务上下文串行调用。码流或资源错误后需 reset/destroy；
  reset 后从 SPS/PPS/IDR 重新开始，详细错误处理见公开头文件。
- 内存统计包括解码器和内部输入缓存，不包括调用方输入、任务栈或 libc 管理开销，
  不能作为剩余 PSRAM。

## 板端验证

现有入口为 [IMVF H.264 example](../../../components/imvf/examples/im_vf_h264_decode.c)，
SD 卡输入、输出、素材来源和校验方法见
[H264_TEST.md](../../../components/imvf/examples/h264_samples/H264_TEST.md)。
