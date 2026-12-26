# IM_AF 音频组件

[English](README.en.md) | 中文

这是 IMDE SDK Audio Middleware API 的 IMAF 音频组件。

公共 Player/Cap API 使用 PCM 帧和 `im_af_frame_info_t`。Cap 负责流读取、cap/loop 时间戳配对、恢复以及可选的 3A 处理。应用通过 cap 回调接收结果帧，不直接访问 `im_af_device_read()`。

Cap 输出路由通过 `im_af_cap_cfg_t::cap_output_mask` 选择。`IM_AF_CAP_OUTPUT_CAP`、`IM_AF_CAP_OUTPUT_LOOP` 和 `IM_AF_CAP_OUTPUT_PROCESSED` 可以组合。组合掩码使用 `im_af_cap_subscribe_outputs()`；其回调会为每个借出的帧标识路由。旧版 `im_af_cap_subscribe()` API 仅用于单个选定路由。掩码为 0 时保持 stage-0 默认行为：未启用 3A 时输出原始 cap，启用 3A 时输出处理后的结果。

Audio Device Controller 负责设备选择、格式仲裁和带引用计数的 SDK 生命周期。后端负责流 I/O 和周期处理。Cap 侧的 3A 处理由组件内置的 3A 实现提供。应用只通过 `im_af_cap_cfg_t::audio_3a` 启用它；底层算法库仍是内部构建依赖。

Player 的 PCM 输入由共享 `format_convert` 管线规范化。该管线将采样位宽转换、声道转换和采样率转换作为独立阶段；采样率转换由基于 `af_resample` 的 Player 采样率转换包装器实现。因此 WAV/原始 PCM、解码后的 MP3 和可混音输入共享同一输出格式路径。

`volume/`、`decoder/`、`encoder/` 和 `format_convert/` 目录是与 `player/`、`cap/` 同级的公共能力层。它们的公共头文件无需初始化 Player 或 Cap 即可使用。解码器返回原生 S16LE PCM，并在流头可用后报告其格式；需要其他 PCM 格式的调用方使用 `format_convert`。Opus 编码器为每个完整 PCM 帧返回一个独立数据包，不写文件也不添加 Ogg 容器。公共 `im_af_ogg_demuxer` 和 `im_af_ogg_muxer` 能力可在 Ogg 页和数据包之间转换，不执行文件 I/O。音量能力对调用方拥有的 PCM 缓冲区应用软件增益；Player 和 Cap 保留按路由选择硬件音量的 API，并在硬件不可用时回退到该软件实现。因此 Cap 仍只暴露 PCM 路由；应用可以将这些帧送入编码器，并选择直接传输数据包或通过 Ogg muxer 封装。

`CONFIG_IMAF_DECODER` 启用解码器门面和 Player 解码运行时；`CONFIG_IMAF_MP3_DECODER` 和 `CONFIG_IMAF_OPUS_DECODER` 选择具体编解码器实现。类似地，`CONFIG_IMAF_ENCODER` 启用编码器门面，`CONFIG_IMAF_OPUS_ENCODER` 选择 Opus 编码器实现。

启用 `CONFIG_IMAF_OPUS_DECODER` 后，Player 还支持标准 Ogg Opus 文件和 Ogg Opus 流。解码器始终以 48 kHz S16LE 创建 Opus 实例；现有格式转换管线将该 PCM 适配到配置的 Player 输出（默认 16 kHz 单声道 S16LE）。对于已经携带数据包边界的传输格式，将 `im_af_player_stream_cfg_t::opus_framing` 设为 `IM_AF_OPUS_FRAMING_CUSTOM`。自定义流以带版本的 `IMOP` 头开始，之后重复使用小端 `[u16 packet_bytes][packet]` 记录。该分帧方式是 IMAF 传输格式，不是标准 Ogg Opus 文件；面向通用播放器的文件请使用 `IM_AF_OPUS_FRAMING_OGG`。初始化 Player 时，应用还必须启用 `im_af_player_cfg_t::enable_decoder` 和 `enable_fmt_conv`；功能虽已编译，但这些运行时能力默认不启用。

`common/src/im_af_stream.c` 和 `common/src/legacy/im_af_legacy_adapter.c` 仅用于兼容旧 SDK 源码。IMDE CMake 构建不会编译它们；当前适配器是 `common/src/im_af_device.c`，它将 IMAF 格式和角色显式映射到 `audio_stream_*` 和板级音频设备表。

`IM_AF_STOP_MODE_DROP` 通常立即停止并丢弃待处理数据。Player EOS 和文件 EOF 在报告 `IM_AF_PLAYER_COMPLETED` 之前会使用 Player 后端的软件排空路径。

使用 AIC 参考路径时，请在开始播放前启动 CAP/LOOP。启动 LOOP 后，即使 Player 尚未打开文件，AIC TX 和 PWMA 也会从初始静音开始运行。一个工作线程向两个环形缓冲区提交相同数量的静音帧；Player 向两者发送相同 PCM。EOF 等待最后一个 PCM 位置，而不是等待环形缓冲区为空。停止/暂停会保留已排队帧。停止 LOOP 会结束空闲保活。未运行 LOOP 时，播放使用正常的启动/停止流程。等量提交不会锁定硬件采样时钟。

旧 `audio` 服务与 IM_AF 是互斥的 Kconfig 选项；一个固件镜像只能启用其中一个。

## 实时流缓冲

使用 `im_af_player_open_stream()` 为每个网络流选择策略。对于 16 kHz 单声道 S16LE，3200 字节恢复阈值对应 100 ms：

```c
im_af_player_stream_cfg_t stream;
im_af_player_task_cfg_t task_cfg;
ret = im_af_player_task_cfg_set_default(&task_cfg);
if (ret != IM_AF_OK) {
    return ret;
}
task_cfg.name = "im_af_live_stream";
ret = im_af_player_stream_cfg_set_default(&stream);
if (ret != IM_AF_OK) {
    return ret;
}
stream.stream_type = IM_AF_PLAYER_STREAM_TYPE_PCM;
stream.pcm_input_format = cfg.output_format;
stream.resume_threshold_ms = 100u;
stream.overflow_policy = IM_AF_PLAYER_OVERFLOW_DROP_NEW;
stream.underflow_policy = IM_AF_PLAYER_UNDERFLOW_SILENCE;
ret = im_af_player_open_stream(&stream, &task_cfg, &handle);
if (ret != IM_AF_OK) {
    return ret;
}
```

`im_af_player_task_cfg_set_default()` 启用 `auto_start` 和 `auto_close`。对于有限流，在最后一次写入后调用 `im_af_player_set_eos()` 并等待完成；任务随后会自动释放自身。

恢复阈值会按队列格式向上取整到完整 PCM 帧。启动仍使用 `im_af_player_cfg_t.stream_start_threshold_ms`。恢复阈值为 0 时使用启动阈值，且该值必须能容纳在 PCM 队列中。发生饥饿后，播放会等待恢复阈值以及至少一个消费者块的数据（当队列小于该块时，等待队列满）。

对于零初始化结构体，策略为 `OVERFLOW_BLOCK` 和 `UNDERFLOW_WAIT`；`im_af_player_stream_cfg_set_default()` 有意使用 `UNDERFLOW_SILENCE`。溢出策略作用于 `im_af_player_write()` 写入的队列：

- `BLOCK` 使用写超时；超时为 0 时立即返回 `IM_AF_ERR_NOT_READY`。
- `DROP_NEW` 忽略超时，以 `IM_AF_ERR_OVERFLOW` 拒绝整个新块。应用可以丢弃该块并继续送入。
- `DROP_OLD` 淘汰足够多的最旧完整 PCM 帧以接收新块。MP3 字节输入不支持该策略；打开时返回 `IM_AF_ERR_UNSUPPORTED`，因为任意淘汰可能破坏编码帧。

写入始终是全有或全无，且不能超过队列容量。使用缓冲阈值时，请在阈值之上为即将到来的写块留出空间，使被阻塞的生产者可以重新填满队列。

欠载策略作用于播放消费的 PCM 队列，包括解码后的 MP3 和每个实时混音输入：

- `WAIT` 保留部分已排队 PCM，直到恢复后继续播放。
- `SILENCE` 补齐第一个短块，之后输出零块，同时保留传入 PCM 直到恢复。其他混音输入继续正常运行。
- `STOP` 停止该任务并发送 `IM_AF_PLAYER_EVENT_STOPPED`。待处理或之后的输入写入返回 `IM_AF_ERR_BAD_STATE`。

EOS 会绕过恢复缓冲，播放剩余样本并完成；绝不会产生无限静音。文件播放保持现有行为。

## 示例

启用 `CONFIG_IMAF_BUILD_EXAMPLES`，并在 "IMAF example selection" 选择项中选择一个条目。未提供 `SDK_APP_DIR` 时，会自动选择示例应用目录。`example/` 下的布局为：

- `main.c`：唯一入口。当 `CONFIG_MIDDLEWARE_MSC=y` 时启动 SD 卡，并调用 `IMAF_EXAMPLE_ENTRY()`；该宏由 `example/CMakeLists.txt` 根据所选 `CONFIG_IMAF_EXAMPLE_*` 符号填写。
- `player/`、`cap/`、`duplex/`、`uac/`：按类别分组的示例本身。
- `common/`：SD 卡钩子（`im_af_example_board.c`）以及声明所有入口的共享头文件 `im_af_examples.h`。
- `defconfigs/`：每个可选示例一个 `imaf_<example>_defconfig`，仅启用该示例所需功能。
- `resource/`：卡示例读取的 PCM、WAV、MP3、Opus 和 APE 文件，以及打包进 resource fs 供 3A 示例使用的 `voxa.ini`。

只编译所选示例源文件，因此切换示例不会引入不需要的解码器、混音器、3A 或文件系统。例如，使用以下命令构建一个卡示例：

```sh
tools/imde/bin/imde use-defconfig components/imaf/example/defconfigs/imaf_play_mp3_file_defconfig --reconfigure
tools/imde/bin/imde build
```

APE 文件示例请改用 `components/imaf/example/defconfigs/imaf_play_ape_file_defconfig`。

固件镜像为 `build/artifacts/g32s10_v1.bin`，其中已前置 SPL。

`imde menuconfig` 可以交互式修改选择（`Components` → `IMAF` → `Build IMAF examples` → `IMAF example selection`）；之后请运行 `imde configure`（或 `use-defconfig --reconfigure`）再编译。切换示例时，还要清除先前应用可能留在 `build/CMakeCache.txt` 中的 `SDK_APP_DIR` 缓存项，或运行 `imde fullclean`；否则旧的应用程序目录会优先于示例目录。

添加示例需要添加其源文件、`im_af_examples.h` 声明、Kconfig 条目、`example/CMakeLists.txt` 分支和 defconfig。

卡示例在 `main.c` 中自行启动 SD 控制器，因此无需手动挂载；卡中只需包含示例读取的文件。运行时卡根目录为 `/mscblk1p0`；请从 `example/resource/` 将文件复制到该目录。除非表格另有说明，输出写入卡根目录。

| 示例 | 读取 | 写入 |
| --- | --- | --- |
| `im_af_example_play_ape_file` | `music.ape`（Monkey's Audio） | – |
| `im_af_example_play_file` | `mono_s16le_16000.pcm` | – |
| `im_af_example_play_file_rate` | `mono_s16le_8000.pcm`、`mono_s16le_16000.pcm`、`mono_s16le_48000.pcm` 之一 | – |
| `im_af_example_play_stream` | –（内存中生成） | – |
| `im_af_example_play_interrupt_resume` | `mono_s16le_16000.pcm`、`wozai.wav` | – |
| `im_af_example_play_mix` | `mono_s16le_16000.pcm`、`wozai.wav` | – |
| `im_af_example_play_mp3_file` | `music.mp3` | – |
| `im_af_example_play_mp3_stream` | `music.mp3` | – |
| `im_af_example_play_mp3_mix` | `story.mp3`、`wozai.wav` | – |
| `im_af_example_play_opus_file` | `music.opus`（Ogg Opus） | – |
| `im_af_example_play_opus_stream` | `music.opus`（Ogg Opus） | – |
| `im_af_example_play_opus_mp3_interrupt` | `music.opus`、`wozai.mp3` | – |
| `im_af_example_cap_without_3a` | – | – |
| `im_af_example_cap_with_3a` | 来自 resource fs 的 `voxa.ini` | – |
| `im_af_example_cap_record` | – | `im_af_cap_s16le_16k.pcm` |
| `im_af_example_cap_encode_opus_file` | – | `im_af_cap_opus_16k.opus` |
| `im_af_example_play_and_cap` | –（内存中生成） | – |
| `im_af_example_uac` | – | – |
| `im_af_example_uac_with_3a` | 来自 resource fs 的 `voxa.ini` | – |
| `im_af_example_play_cap_3a_record` | `mono_s16le_16000.pcm`、来自 resource fs 的 `voxa.ini` | `3a/im_af_cap_raw_s16le_16k.pcm`、`3a/im_af_loopback_s16le_16k.pcm`、`3a/im_af_cap_3a_s16le_16k.pcm` |

APE 文件示例启用 IMAF 格式转换，并输出 16 kHz 单声道 S16LE。它会将支持的 APE 采样率、单声道/立体声输入以及 8/16/24 位整数 PCM 转换为 Player 输出。示例 defconfig 启用 MediaTek APE 解码器和 IMAF 格式转换。当前 Monkey's Audio 版本仍写入文件版本 3990（3.99），与编码器应用的 13.x 版本不同。IMAF 解析器还接受官方 SDK 已识别的 4110 变体。内置 `music.ape` 是 48 kHz 立体声 24 位样本，因此示例会实际验证播放过程中的采样率、声道数和采样位宽转换。

除非另有说明，示例使用 16 kHz、单声道、有符号 16 位 PCM。`im_af_example_play_file_rate` 通过 `example/player/im_af_example_play_file_rate.c` 顶部的 `IM_AF_EXAMPLE_PLAY_FILE_8K/16K/48K` 宏之一选择采样率（默认 48 kHz）。它将 Player 输出设为文件采样率而不是转换，因此卡中只需放匹配的文件。

`im_af_example_play_interrupt_resume` 播放背景文件，并每五秒用 `wozai.wav` 中断一次。未启用混音时，提示音独占播放，背景在停止位置继续。`im_af_example_play_mix` 则使用独立提示任务与背景 PCM 文件混音；提示音通过共享混音器压低背景。

`im_af_example_play_mp3_stream` 分块读取文件，将编码字节送入 `im_af_player_open_stream`，为每个流使用独立 libmad 上下文解码，并在退出前排空已解码 PCM。`im_af_example_play_mp3_file` 使用 `im_af_player_open_file` 和 `IM_AF_PLAYER_FILE_TYPE_MP3` 直接打开文件；Player 内部选择 MP3 解码器。

`im_af_example_play_opus_file` 使用 `IM_AF_PLAYER_FILE_TYPE_OPUS` 打开标准 Ogg Opus 文件；Opus 解码器以 48 kHz 运行，Player 转换器将其适配到配置的 16 kHz 输出，因此 Opus defconfig 会启用 `IMAF_FORMAT_CONVERT`。`im_af_example_play_opus_stream` 以 2048 字节块读取同一文件，并使用 `IM_AF_PLAYER_STREAM_TYPE_OPUS` 和 Ogg 分帧送入。`im_af_example_play_opus_mp3_interrupt` 将 `music.opus` 作为背景音乐播放，然后让 `wozai.mp3` 中断；两个任务都未启用混音，因此提示任务通过任务优先级抢占背景，提示完成后背景重新启动并继续。

`im_af_example_cap_without_3a` 和 `im_af_example_cap_with_3a` 采集十秒，仅报告统计。`im_af_example_play_and_cap` 使用生成的 PCM 实时同时播放和采集。`im_af_example_uac` 将 USB Audio Class 1.0 扬声器和麦克风桥接到 Player 与原始 Cap。`im_af_example_uac_with_3a` 将处理后的采集数据发送给主机，并使用 AIC 播放路径作为回环参考。两者一直运行到复位，使用 16 kHz 单声道 S16LE；分别选择 `imaf_uac_defconfig` 或 `imaf_uac_with_3a_defconfig` 构建。`im_af_example_cap_record` 录制十秒到卡中。`im_af_example_cap_encode_opus_file` 采集十秒，使用 Opus 编码器编码帧，封装为 Ogg 并写入结果。`im_af_example_play_cap_3a_record` 在采集麦克风音频的同时播放背景 PCM 文件，使用真实的 `aic-loopback` 环回应用 HPF/HDR/AEC/ANR/AGC，并将原始 cap、环回和处理后的 PCM 记录到 `3a/` 目录；该目录必须已在卡中存在。

3A 示例传入 `/fs/audio/config/voxa.ini`，由 resource fs 提供，因此调参不需要 SD 卡。`example/resource/voxa.ini` 是要打包到该目录的源副本。没有内置默认路径：`im_af_cap_start()` 在打开文件前检查路径，如果路径为空、过长或文件无法打开，会记录错误日志并失败。请确保 `/fs/audio/config/voxa.ini` 位于烧录镜像中。`audio_3a.ini_path` 是以 NUL 结尾的数组，不是借用指针。请在 `im_af_cap_cfg_default()` 之后由调用方设置；缓冲区容量为 `IM_AF_CAP_3A_INI_PATH_LEN_MAX` 字节（默认 96），包含终止符。`im_af_cap_init()` 会作为配置结构体的一部分复制该路径，没有单独的路径分配。启用 3A 时，空路径或未终止路径会被拒绝。

解析器从 VOXA SDK 默认值开始，然后应用文件中的设置，因此只有文件中出现的条目才会偏离默认值。

`im_af_example_cap_without_3a()` 是最小的冒烟测试，不需要文件系统。对于端到端 SD 卡路径，`im_af_example_cap_encode_opus_file()` 会验证采集、Opus 编码器、Ogg muxer 和卡写入器，`im_af_example_play_opus_file()` 会验证 Ogg demux、Opus 解码、格式转换和 PWMA 播放。两者都需要注册 SD 卡设备的 BSP。
