# Opus 编解码示例

示例演示 Opus 音频编解码，并通过 SDK 日志输出帧数、数据量和耗时。

| 示例 | `SDK_APP_DIR` | 功能 |
| --- | --- | --- |
| 内存测试 | `code/third_party/opus/example` | 生成 16 kHz 单声道信号，以 24 kbps、complexity=5 连续编解码 100 帧，无需 SD 卡 |
| SD 文件测试 | `code/third_party/opus/example/sd_file` | 读取 8 kHz 单声道 PCM，以 16 kbps、complexity=0 编码后写入文件，再读回并解码 |

两个示例均在 32 KiB 栈的工作线程中执行，需要启用 Opus、V1、FreeRTOS 和浮点上下文保存。示例通过应用目录选择，无需额外的示例 Kconfig 开关。

## 构建

在 SDK 根目录加载适合目标板卡的 defconfig，启用以下配置：

```text
CONFIG_THIRD_PARTY_OPUS=y
CONFIG_BUILD_CORE_V1=y
CONFIG_OS_BACKEND_FREERTOS=y
CONFIG_ENABLE_FPU=y
CONFIG_SAVE_FPU_CONTEXT=y
```

SD 示例还需要 `CONFIG_DFS=y`、`CONFIG_DFS_ELMFAT=y` 和 `CONFIG_MIDDLEWARE_MSC=y`。所选 BSP 必须提供 `board_msc_register_devices()`，并配置正确的存储设备接线。烧录前确认 SPL 与板卡的存储及 PSRAM 参数匹配。

内存测试：

```sh
python3 tools/imde/imde.py use-defconfig code/third_party/opus/example/g32s107_evb_opus_codec_defconfig
python3 tools/imde/imde.py --no-preset -B build-opus-codec -D SDK_APP_DIR=code/third_party/opus/example configure
python3 tools/imde/imde.py --no-preset -B build-opus-codec build
```

SD 文件测试：

```sh
python3 tools/imde/imde.py use-defconfig code/third_party/opus/example/sd_file/g32s107_evb_opus_sd_test_defconfig
python3 tools/imde/imde.py --no-preset -B build-opus-sd -D SDK_APP_DIR=code/third_party/opus/example/sd_file configure
python3 tools/imde/imde.py --no-preset -B build-opus-sd build
```

固件位于对应构建目录的 `artifacts/` 下。

## 计算精度

`CONFIG_THIRD_PARTY_OPUS_FLOAT32` 默认关闭：关闭时使用 SILK 的 double 计算，开启时对部分 SILK 编码分析使用 float32。公开 Opus 接口及 PCM 数据类型保持一致。示例启动日志会输出所选精度。

```text
# 使用 float32
CONFIG_THIRD_PARTY_OPUS_FLOAT32=y

# 使用 double（与上面的设置二选一）
# CONFIG_THIRD_PARTY_OPUS_FLOAT32 is not set
```

切换配置后重新配置并构建。float32 会改变计算精度，编码结果不保证与 double 逐字节相同。性能比较应使用相同输入、编码参数、CPU 频率和编译优化等级。

## SD 文件准备与结果

1. 使用 FAT32 分区，并在上电前插入 SD 卡。`opus_encoder_decoder_example.c` 中的 `OPUS_TEST_SD_MOUNT` 默认是 `/mscblk1p0`，应与 BSP 的实际挂载点一致。
2. 将 `mono_s16le_8000.pcm` 放到分区根目录。输入须为 8 kHz、单声道、16 位有符号小端 PCM，无 WAV 文件头。可用 FFmpeg 转换：

   ```sh
   ffmpeg -i input.wav -ar 8000 -ac 1 -c:a pcm_s16le -f s16le mono_s16le_8000.pcm
   ```

3. 测试按 160 样本一帧（20 ms，320 字节）编码，最后不足一帧时补零，然后读回码流并解码。

测试在分区根目录生成以下文件，同名文件会被覆盖：

- `mono_s16le_8000.opus`：每条记录为 `[u16 小端包长][Opus 包]`，不是 Ogg 容器，不能作为普通 `.opus` 文件直接播放。
- `mono_s16le_8000_dec.pcm`：8 kHz、单声道 S16LE 解码结果。可使用 `ffplay -f s16le -ar 8000 -ac 1 mono_s16le_8000_dec.pcm` 播放。

正常完成时，日志依次显示 `opus: encode done`、`opus: decode done` 和 `opus: sd file test done`。`pure_encode_us / frames` 和 `pure_decode_us / packets` 分别表示平均每帧编解码耗时，不含文件读写。

输出未裁掉 Opus 编解码延迟及末帧补零，不用于与输入 PCM 逐样本相等比较。完整帧输入的解码字节数与输入相同；有尾帧时向上取整到 320 字节。内存测试正常结束时显示 `OPUS SUMMARY frames=100/100`。
