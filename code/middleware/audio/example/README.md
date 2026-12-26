# Audio Core 示例

[English](README.en.md) | 中文

本应用使用 AIC、ES8311 和 PWMA 演示完整的录音和播放流程：

1. 使用 `main.c` 顶部配置的编译期格式和时长，通过 AIC + ES8311 采集单声道音频（当前为 192 kHz、24 位、10 秒）。
2. 等待 2 秒。
3. 通过 AIC + ES8311 播放采集到的 PCM。
4. 再等待 2 秒。
5. 当配置的采样率在 PWMA 适配器支持范围内时，通过 PWMA 播放同一 PCM。

示例在 `main/board_audio.c` 中自行管理板级设置。该文件包含引脚复用、ES8311 GPIO-I2C 总线、扬声器使能 GPIO、AIC/PWMA 适配器、DMA transport 和静态 Audio Core 设备表。它不包含也不链接所选 BSP 的 `board_audio` 实现。

```text
audio_init
ES8311 capture open -> start -> read configured duration -> stop -> close
wait 2 s
ES8311 playback open -> write -> drain -> stop -> close
wait 2 s
PWMA playback open -> write -> drain -> stop -> close (up to 48 kHz)
audio_deinit
```

格式和时长宏为 `AUDIO_EXAMPLE_SAMPLE_RATE_HZ`、`AUDIO_EXAMPLE_SAMPLE_WIDTH_BITS` 和 `AUDIO_EXAMPLE_CAPTURE_MS`。当前默认值为 192000 Hz、24 位、10 秒。示例支持 16、20 和 24 位采样；20/24 位采样遵循 Audio Core 约定，即每个 32 位小端容器保存一个采样。默认设置下录音缓冲区为 7,680,000 字节；AIC 和 PWMA 播放复用该录音，而不是分别分配完整的播放缓冲区。

PWMA 在当前适配器中支持 8 位和 16 位采样，采样率为 8 kHz、16 kHz、32 kHz、44.1 kHz 和 48 kHz。对于高于 48 kHz 的采样率或 8/16 位以外的位宽，示例完成 AIC + ES8311 采集和播放后记录跳过 PWMA 播放，并返回成功，而不是报告 PWMA 格式错误。

示例使用基础 `audio_stream_read()` 和 `audio_stream_write()` API。采集数据从采集 DMA ring 复制到录音缓冲区，播放数据逐 period 写入播放 DMA ring。录音和播放存储场景需要这两次数据搬运。示例不包含测试工程中的无限生命周期循环、ring guard、PCM 峰值/轨值统计、DMA 描述符快照、预热阶段或条件诊断代码。

## 构建

在 SDK 根目录执行：

```sh
tools/imde/bin/imde use-defconfig code/middleware/audio/example/audio_example_defconfig
tools/imde/bin/imde -D SDK_APP_DIR=code/middleware/audio/example configure
tools/imde/bin/imde build
```

defconfig 启用 AIC + ES8311 + PWMA，使用 `main/board_audio.c` 进行音频板级设置，并启用 SPL 镜像打包。即使 BSP 已保留部分相同引脚，也会应用示例引脚表。

## APE 播放示例（G32S107 EVB）

`ape_decoder/` 是独立应用。它从 microSD 读取 `/mscblk1p0/music.ape`，使用 MediaTek C 库解码，并通过 Audio Core 将 PCM 发送到 G32S107 EVB BSP 的 `pwma-playback` 设备。它使用有界输入和 PCM 缓冲区，而不是加载整个文件；不使用 IMAF。

将 `music.ape` 放在卡第一个 FAT 分区根目录，并在启动前插入卡。BSP 使用 MSC1，DFS 将该分区挂载到 `/mscblk1p0`。示例支持 APE 3.99 Fast/Normal 压缩、16 kHz、16 位、单声道；不做重采样或下混。

```sh
tools/imde/bin/imde use-defconfig code/middleware/audio/example/ape_decoder/ape_decoder_defconfig
tools/imde/bin/imde -D SDK_APP_DIR=code/middleware/audio/example/ape_decoder configure
tools/imde/bin/imde build
```

启动时播放一次。UART0（115200 波特）报告开始、完成或错误。MediaTek 移植抑制了解码器正常的静音消息。

### 将随附原始 PCM 转为 APE

在 PC 的 SDK 根目录，使用 FFmpeg 将原始 PCM 封装为 WAV，再使用 Monkey's Audio 命令行编码器（`mac`）生成 APE。FFmpeg 可解码 APE，但不提供 APE 编码器。

```sh
ffmpeg -f s16le -ar 16000 -ac 1 -i app/app_audio/res/pcm/mono_s16le_16000.pcm \
  -c:a pcm_s16le music.wav
mac music.wav music.ape -c2000
```

## 恢复默认应用

`SDK_APP_DIR` 会保留在构建缓存中。恢复默认 `main/core_v1/main.c` 应用：

```sh
tools/imde/bin/imde -D SDK_APP_DIR= configure
tools/imde/bin/imde menuconfig
tools/imde/bin/imde build
```

在 `menuconfig` 中选择所需 BSP 板卡，并关闭 `Application-provided audio board assembly`。默认应用无法使用示例的应用自有提供者，因为其 `board_audio.c` 和 `board_audio.h` 位于本示例目录下。
