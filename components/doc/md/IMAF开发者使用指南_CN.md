---
title: IMAF 开发者使用指南
auth：潘文康
date: 2026 年 11 月
---

# 前言

本文面向在 G32S10 / G32S107 平台接入 IMAF（IM_AF audio framework）的 C 开发者，读者需能读结构体、枚举与函数原型。接口以 `proj/components/imaf` 各模块 `include/` 的公开头文件为准，内部实现与驱动移植不在本文范围。

全书按「整体架构 → 播放 → 采集 → 最小接入 → 能力层 → 场景与排障」组织，完整示例在 `example/`，术语统一使用 Player、Cap、采样帧与周期。两处约定：标注 **当前限制** 的条目表示受实现约束，不是使用建议；示例是阻塞式前台验证程序，产品集成必须改为非阻塞、事件驱动结构。

## 术语与缩写

| 术语 | 含义 |
|---|---|
| Player | 播放 facade，管理播放任务与唯一的播放焦点 |
| Cap | 采集 facade，单会话、无句柄，通过回调交付数据 |
| 采样帧 | 所有声道的一次采样；16 kHz 单声道下 1 秒 = 16000 采样帧 |
| 周期 | 一次设备读写的时间片；Player 默认 10 ms，Cap 默认 320 采样帧 |
| CAP | Cap 输出：原始麦克风 PCM，受音量与静音影响 |
| LOOP | Cap 输出：Player 的 AIC 播放回路 PCM，作 AEC 参考，不受音量影响 |
| PROCESSED / PROCESSED_FOR_VI | Cap 输出：3A 处理后的语音 / 面向唤醒词与语音交互的辅助输出 |
| 3A | AEC 回声消除、NS 降噪、AGC 自动增益，由 VOXA 提供 |
| AIC / PWMA / ICOD | 板级音频控制器 / PWM 音频输出 / 内部 codec，按角色选用 |
| 播放焦点 | 同一时刻只属于一个非混音任务；高优先级任务可抢占 |
| 借用帧 | 回调传入的 `frame` 只在回调期间有效，保留必须复制 |
| IMOP | IMAF 私有 Opus 封装，仅 `open_stream` 可选，只解不封 |

## 一页结论

业务层只调用 Player 与 Cap 两个 facade，以采样帧交换数据，不直接调用设备层读写接口。Cap 回调收到的 `frame` 是借用指针，仅在回调期间有效；需要跨回调保留时必须复制 `frame->data` 指向的 `frame->bytes` 字节。

| 当前支持 | 条件支持 | 不提供 |
|---|---|---|
| 文件播放：PCM、WAV、MP3、Ogg Opus | 解码：需对应 `CONFIG_IMAF_*` 与第三方库 | seek 与 replay：终态只能 close 后重新 open |
| 实时流：PCM、MP3、Opus（Ogg 或 IMOP） | Opus 编码：需 `CONFIG_IMAF_OPUS_ENCODER` | 倍速播放 |
| Cap 四路输出：CAP、LOOP、PROCESSED、PROCESSED_FOR_VI，按 `cap_output_mask` 选择 | 3A：需 `loop_enabled=true`，且 Player 的 AIC playback 正在运行 | 多 Cap 会话：第二次 `im_af_cap_init()` 返回 `IM_AF_ERR_BUSY` |
| 格式转换、软件音量、混音与 ducking、抢占与恢复 | 混音：需 `mix.enable_mix`，输入 1 至 4 | 多 Player 输出格式：全局只有一套 `output_format` |
| MP3/Opus 解码、Opus 编码、Ogg 封装与解复用 | 格式转换：需 `enable_fmt_conv` 与 `CONFIG_IMAF_FORMAT_CONVERT` | 文件 I/O 与网络协议：只处理内存字节 |
| 单 Cap 会话，订阅者上限 8 | 板级角色：板级音频表须命中播放、采集、LOOP | 超过 2 声道的设备输出 |

纯 PCM 流启动阈值取全局 `stream_start_threshold_ms`，恢复取 `resume_threshold_ms`。功能须过 Kconfig、运行时 `cfg`、板级设备表三道门：未编入的能力由返回 `IM_AF_ERR_UNSUPPORTED` 的 static inline 桩替代，设备层须命中所需角色。3A 的硬约束是 16 kHz、单声道、16-bit S16LE、每包正好 320 采样帧，格式不符时 `im_af_cap_start()` 返回 `IM_AF_ERR_FORMAT`。

# 1. 整体架构

IMAF 把音频能力收成两层 facade，业务只与 Player 和 Cap 打交道，PCM 是唯一的数据契约。

## 1.1 分层与职责

![图 1-1 IMAF 的组成与三道门](figures/fig1_layers.png){width=15.5cm}

| 层 | 组成 | 业务怎么用 | 门控 |
|---|---|---|---|
| 业务应用 | 播放、录音、对讲 | 调 Player 与 Cap，需要时调能力层 | 不涉及 |
| facade | Player、Cap | Player 管 4 个播放任务与唯一焦点；Cap 单会话、无句柄，回调交付数据 | 运行时 `cfg` |
| 能力层 | MP3/Opus 解码、Opus 编码、Ogg 解复用与封装、格式转换、软件音量 | 可选、纯计算 | 编译期 Kconfig |
| 设备层 | `board_audio.c` 设备表 → AIC / PWMA / ICOD / ES8311 | 按角色匹配，业务不直接调用 | 板级设备表 |

三道门缺一不可：编译期未编入则能力层返回 `IM_AF_ERR_UNSUPPORTED`、Player/Cap 链接期缺符号；运行时开关未开则打开或初始化返回 `IM_AF_ERR_UNSUPPORTED`；板级未命中返回 `IM_AF_ERR_NOT_FOUND`（4.1—4.3）。

业务层不直接读写设备：Player 的 worker 写后端，Cap 的 worker 读设备并分发。

## 1.2 数据契约：格式、帧与标志位

### 1.2.1 音频格式

`im_af_pcm_format_t` 只描述内存采样布局，不描述文件容器、编码格式或设备角色。

| 字段 | 类型 | 取值与约束 |
|---|---|---|
| `sample_rate_hz` | `uint32_t` | 每秒采样帧数（Hz），必须大于 0 |
| `channels` | `uint16_t` | 交错声道数；通用校验 1..8，设备层只接受 1..2 |
| `bits_per_sample` | `uint16_t` | 有效位数，不是容器字节：S8LE=8、S16LE=16、S24LE=24、S32LE=20/24/32 |
| `sample_format` | `im_af_sample_format_t` | 容器：S8LE、S16LE、S24LE（packed 3 字节）、S32LE（4 字节容器） |

**S24LE 的坑：** `S24LE` 每采样 3 字节紧密排列，不能按 4 字节读取或步进。`S32LE` 是 4 字节容器，`bits_per_sample=24` 时仍占 4 字节，不能混用。

`bits_per_sample` 必须是格式允许值：S32LE 为 20/24/32，其余格式只有唯一合法位数，不匹配时 `im_af_pcm_format_valid()` 返回 false。该函数只做字段自洽检查，返回 true 不代表设备支持；`im_af_frame_bytes()` 非法时返回 0。

默认格式为 16 kHz、单声道、16-bit、S16LE，Player 与 Cap 相同。

### 1.2.2 帧与借用语义

帧是交错 PCM 块，`data` 按格式解释；`bytes` 必须是 `frame_bytes` 整数倍且应等于 `frame_count × frame_bytes`，`info` 只描述首帧：`sequence` 按采样帧计数，`timestamp_us` 单位为微秒，`frame_count` 是本块交错采样帧数而非字节数，`stream_generation` 变化时须重置连续性与时间轴状态。

换算：`frame_bytes = im_af_sample_bytes(sample_format) × channels`；16 kHz、单声道、S16LE 下 20 ms = 320 采样帧 = 640 字节。

Cap 回调帧是借用（borrowed）语义，记三条：

- 回调返回后 `frame` 与 `frame->data` 失效，worker 复用同一缓冲，下次分发覆盖。
- 保留数据须在返回前 `memcpy` `frame->bytes` 字节到自有缓冲。
- `frame->info` 一并复制，否则丢失时间戳、序号、标志位，无法判断溢出或不连续。

借用缓冲不能修改或释放；3A 的 PROCESSED、PROCESSED_FOR_VI 同样来自内部缓冲，按 `output_mask` 每个路由各回调一次。

![图 1-2 回调帧的借用与复制](figures/fig2_frame_borrow.png){width=13.5cm}

Player 侧相反：`im_af_player_write()` 整块接收或拒绝，对齐错误（不完整采样帧）、零字节、超容量均返回 `IM_AF_ERR_INVALID_PARAM`。`im_af_volume_apply()` 要求 `bytes` 为 `frame_bytes` 整数倍，不完整采样帧返回 `IM_AF_ERR_FORMAT`。

### 1.2.3 帧标志位

`info.status_flags` 是 `im_af_frame_flags_t` 的按位组合，可同时置多位，需逐位判断。

| 标志 | 含义 | 业务该怎么处理 |
|---|---|---|
| `IM_AF_FRAME_F_VALID` | 本块有效 | 正常处理，仍要复制，不存指针 |
| `IM_AF_FRAME_F_PARTIAL` | 帧数少于请求值 | 只按 `frame_count` 处理 |
| `IM_AF_FRAME_F_OVERRUN` | 溢出丢采样 | 容忍缺口，重置连续性与重采样、AEC 状态 |
| `IM_AF_FRAME_F_DISCONTINUITY` | 序号不连续 | 重置序号与时间轴 |
| `IM_AF_FRAME_F_RECOVERED` | 错误后恢复 | 数据可用，重置连续性状态并记恢复 |
| `IM_AF_FRAME_F_TIMESTAMP_ESTIMATED` | 时间戳为估算值 | 只用于粗粒度计时，不做严格 AEC 配对 |

设备层正常读取置 `VALID` 或 `OVERRUN`，可能附加 `TIMESTAMP_ESTIMATED`；`RECOVERED` 只出现在恢复后的首对 CAP/LOOP 帧及其派生输出（PROCESSED / PROCESSED_FOR_VI）。3A 配对只接受带 `VALID` 且不带 `PARTIAL`、`OVERRUN`、`DISCONTINUITY` 的 CAP/LOOP 帧。

## 1.3 线程、所有权与回调规则

Player 事件回调与 Cap 帧回调都在各自组件的 worker 上同步执行，使用 worker 的栈。回调阻塞时 worker 无法取数或写设备，导致欠载、溢出或 3A 失步。

| 不能在回调里做 | 应该怎么做 |
|---|---|
| 回调内退订、停止或销毁 Cap | 应用线程在回调后执行；等自己会死锁 |
| 写 SD 卡或文件 I/O | 复制到业务缓冲，应用线程落盘 |
| 跑长时间算法 | 只复制和投递，算法放应用线程 |
| 阻塞等待、睡眠或等锁 | 非阻塞入队，队列满按策略丢弃并计数 |
| 调 Player 阻塞写 `im_af_player_write()` | 投递到应用线程按超时策略写入 |
| 释放或改正在用的回调缓冲 | 只读；需保留时 `memcpy` 复制 |

Player 事件回调的 `user_data` 可跨事件用到任务关闭或终态事件。`im_af_cap_unsubscribe()` 返回后，已开始的回调可能未返回，`user_data` 须保留到其返回。

## 1.4 设备层格式约束

通用校验通过不等于设备可用，打开时限制更严。

| 项目 | 设备层规则 |
|---|---|
| 采样率 | 只接受 8000、12000、16000、24000、32000、44100、48000、96000 Hz |
| 声道 | 只接受 1..2 |
| 位深与采样格式 | 接受 S8LE=8、S16LE=16、S32LE=20/24/32；拒绝 packed S24LE |
| 缓冲 | `period_time_ms` 必须大于 0 且不大于 `buffer_time_ms`；周期数至少 2 |

违反采样率、声道或位深约束返回 `IM_AF_ERR_FORMAT`。Cap 的 `frames_per_period` 以采样帧计，默认 320 帧在 16 kHz 下为 20 ms，配合 `periods_per_buffer=5` 形成 100 ms 缓冲。Player 的 `output_format` 与 Cap 的 `format` 仍可能在打开设备时返回 `IM_AF_ERR_FORMAT`，初始化成功不代表格式可播。

多声道输入不能直接作设备输出格式，须先转换或降混。设备拒绝 packed S24LE 或超过 2 声道时可用 `im_af_format_convert`；2→4 等 N→M 转换不支持，返回 `IM_AF_ERR_UNSUPPORTED`。3A 另有 16000 Hz、单声道、16-bit S16LE、每包 320 采样帧的硬约束，见 3.4。

# 2. Player 数据流与接口

## 2.1 数据流全景

文件由库自己读，实时流由应用用 `im_af_player_write()` 写入队列，之后依次经过解码、格式转换、混音、音量，由后端写进设备。只有拿到焦点的任务能写后端。

![图 2-1 Player 数据流](figures/fig7_player_pipeline.png){width=15.5cm}

| 环节 | 什么时候经过 | 由什么打开 | 失败时的表现 |
|---|---|---|---|
| 解封装与解码 | 文件或流类型是 MP3、Opus | `enable_decoder=true`，并编入 `CONFIG_IMAF_DECODER` 与对应 codec | 打开返回 `IM_AF_ERR_UNSUPPORTED`；码流损坏进入 ERROR |
| 格式转换 | 输入格式与 `output_format` 不同 | `enable_fmt_conv=true`，并编入 `CONFIG_IMAF_FORMAT_CONVERT` | PCM 源打开返回 `IM_AF_ERR_UNSUPPORTED`；编码流进入 ERROR |
| 混音 | 多个任务要同时出声 | 全局与任务级 `mix.enable_mix=true` | `im_af_player_init()` 返回 `IM_AF_ERR_UNSUPPORTED` |
| 音量 | 每块数据都经过 | `im_af_player_set_volume()` / `set_mute()` | 不报错，只影响响度 |
| 后端 | 拿到播放焦点后 | `use_aic_path` 与板级角色 | 角色缺失 `IM_AF_ERR_NOT_FOUND`；连续写失败进入 ERROR |

未开启的环节整体跳过：纯 PCM 且格式一致时，数据从队列取出后直接按周期写给后端，代价只有一次拷贝。焦点与抢占规则见 2.7。

## 2.2 初始化与全局配置

`im_af_player_init()` 只生效一次：首次调用保存 `cfg`；已初始化时再次调用返回 `IM_AF_OK`，不应用新的 `cfg`。要改全局配置，必须先 `im_af_player_deinit()`（仍有任务时返回 `IM_AF_ERR_BUSY`）再重新初始化，`cfg` 传 NULL 等价于默认值。

`output_format` 是全局唯一的硬件输出 PCM 格式，所有任务共用，IMAF 不按格式切换后端，输入格式不同时由 format_convert 在任务内转换。`init` 只做通用校验，并要求 `output_period_time_ms <= output_buffer_time_ms`。初始化失败后不要继续打开任务：未初始化时 `open_file()` / `open_stream()` 返回 `IM_AF_ERR_BAD_STATE`。

| 字段 | 默认值 | 取值范围 / 何时改 |
|---|---|---|
| `output_format` | 16 kHz / 1 ch / 16-bit / S16LE | 须通过 1.2 的格式校验；全部任务共用的硬件格式；输入不同时需 `enable_fmt_conv` |
| `output_buffer_time_ms` | 100 | 0→100；须 ≥ `output_period_time_ms`；欠载或负载大时加大 |
| `output_period_time_ms` | 10 | 0→10；须 ≤ `output_buffer_time_ms`；减小降低延迟但唤醒更频繁 |
| `stream_buffer_ms` | 2000 | 0 合法，但仍保留至少 4 帧队列；频繁溢出或断续时加大 |
| `stream_start_threshold_ms` | 40 | 纯 PCM 流起播判据；派生值为 0 或超过容量时回退为容量 / 4 |
| `task_stack_size` | 8192 字节 | 非混音 worker 与混音 feeder 的栈，事件回调也在此栈；混音 worker 固定 8192，解码 worker 固定 128 KiB |
| `enable_decoder` | false | true 才可播放 MP3 / Opus；未编入 `CONFIG_IMAF_DECODER` 时 init 仍成功，打开编码格式返回 `IM_AF_ERR_UNSUPPORTED` |
| `enable_fmt_conv` | false | 关闭时输入与输出格式必须完全一致 |
| `use_aic_path` | false | true 时打开共享 AIC_PLAYBACK 供 LOOP / 3A 使用，板级须有该角色 |
| `mix.enable_mix` | false | 全局混音总开关，须与任务级同开；未编入 `CONFIG_IMAF_PLAYER_MIX` 时 init 返回 `IM_AF_ERR_UNSUPPORTED` |
| `mix.max_mix_inputs` | 4 | 0..4，0 归一为 4；> 4 返回 `IM_AF_ERR_INVALID_PARAM`（仅混音开启时校验） |
| `mix.mix_period_frames` | 0 | 0 表示按 10 ms 折算为采样率 / 100，不足 1 帧时取 1 |

周期采样帧数 = 采样率 × `output_period_time_ms` / 1000。

## 2.3 播放文件

`im_af_player_open_file()` 按 `file_cfg->file_type` 选择解析方式；`file_cfg` 传 NULL 等价于默认值（PCM、16 kHz、单声道、16-bit、S16LE）。

| 文件类型 | 格式来源 | 需要 `enable_decoder` | 需要 `enable_fmt_conv` |
|---|---|---|---|
| `IM_AF_PLAYER_FILE_TYPE_PCM` | `file_cfg` 的 `pcm_format` | 否 | 与 `output_format` 不同时需要 |
| `IM_AF_PLAYER_FILE_TYPE_WAV` | 文件头 `fmt ` chunk | 否 | 头中格式与 `output_format` 不同时需要 |
| `IM_AF_PLAYER_FILE_TYPE_MP3` | 首帧决定的采样率与声道 | 是 | 解码输出与 `output_format` 不同时需要 |
| `IM_AF_PLAYER_FILE_TYPE_OPUS` | OpusHead 与解码输出 | 是 | 通常需要（Opus 固定 48 kHz） |

PCM 与 WAV 打开后直接进入 READY，MP3/Opus 进入 BUFFERING 并等解码数据积累后参与焦点竞争；WAV 播放前应显式设置 `file_type`。

下面的代码播放 `/mscblk1p0/im_af_cap_s16le_16k.pcm`，使用默认输出格式，即 16 kHz、单声道、16-bit、S16LE。

```c
#include <os.h>
#include "im_af_player.h"
#define APP_PCM_PATH "/mscblk1p0/im_af_cap_s16le_16k.pcm"
int app_play_pcm_file(void)
{
    im_af_player_cfg_t cfg;
    im_af_player_task_cfg_t task_cfg;
    im_af_player_file_cfg_t file_cfg;
    im_af_player_handle_t handle = IM_AF_PLAYER_INVALID_HANDLE;
    im_af_player_task_state_t state = IM_AF_PLAYER_CREATED;
    int ret;
    ret = im_af_player_cfg_default(&cfg);
    if (ret != IM_AF_OK) return ret;
    ret = im_af_player_init(&cfg);
    if (ret != IM_AF_OK) return ret;

    ret = im_af_player_task_cfg_set_default(&task_cfg);
    if (ret != IM_AF_OK) goto out;
    task_cfg.name = "app_play_pcm";
    task_cfg.auto_close = false;   /* 句柄由本函数关闭 */

    ret = im_af_player_file_cfg_set_default(&file_cfg);
    if (ret != IM_AF_OK) goto out;
    file_cfg.file_type = IM_AF_PLAYER_FILE_TYPE_PCM;   /* 裸 PCM，无 WAV 头 */
    ret = im_af_player_open_file(APP_PCM_PATH, &file_cfg, &task_cfg, &handle);
    if (ret != IM_AF_OK) goto out;

    for (uint32_t i = 0u; i < 3000u; ++i) {   /* 最多等 30 秒 */
        ret = im_af_player_get_state(handle, &state);
        if (ret != IM_AF_OK) break;
        if (state == IM_AF_PLAYER_STOPPED || state == IM_AF_PLAYER_ERROR) ret = IM_AF_ERR_IO;
        if (ret != IM_AF_OK || state == IM_AF_PLAYER_COMPLETED) break;
        os_msleep(10u);
    }
    if (ret == IM_AF_OK && state != IM_AF_PLAYER_COMPLETED) ret = IM_AF_ERR_TIMEOUT;
out:
    (void)im_af_player_close(handle);
    (void)im_af_player_deinit();
    return ret;
}
```

- 播放是异步的：`open_file` 成功只说明任务已建立，播完要看状态或事件；`auto_start=false` 时还要显式调用 `im_af_player_start()`。
- 只有 COMPLETED 表示正常结束，STOPPED 与 ERROR 都按失败处理。
- `auto_close=false` 让终态后句柄仍有效，可查询最终状态再显式 `close()`；为 true 时终态后句柄可能立即失效。
- 裸 PCM 没有头，格式写错不报错只变速变调：单声道播立体声会两倍速，8 kHz 文件按 16 kHz 播会升调。
- 文件任务不支持 `im_af_player_write()` 和 `im_af_player_set_eos()`，调用返回 `IM_AF_ERR_BAD_STATE`；路径不存在返回 `IM_AF_ERR_NOT_FOUND`。
- WAV 忽略 `pcm_format`，只接受 PCM（format code 1），8/16/24/32-bit 映射为 S8/S16/S24/S32（20-bit 按 S32 容器）；缺 `fmt ` / `data` chunk 或非 PCM 编码返回 `IM_AF_ERR_FORMAT`。
- 未播完就 `close()` 会请求停止并丢弃剩余内容；`auto_close=false` 的句柄未关闭时 `deinit()` 返回 `IM_AF_ERR_BUSY`。

## 2.4 播放实时流

`im_af_player_open_stream()` 打开由应用喂数据的任务，`stream_cfg` 传 NULL 时取默认值（PCM、16 kHz 单声道 16-bit S16LE、OGG、BLOCK、SILENCE）。实时流打开后处于 BUFFERING，写够启动阈值才进入 READY。

- `IM_AF_PLAYER_STREAM_TYPE_PCM`：送入与 `pcm_input_format` 一致的整采样帧交错 PCM，内部不解码，三种溢出策略均可用。
- `IM_AF_PLAYER_STREAM_TYPE_MP3`：送入连续 MP3 码流字节，内部解码；`DROP_OLD` 不支持，选择后打开返回 `IM_AF_ERR_UNSUPPORTED`。
- `IM_AF_PLAYER_STREAM_TYPE_OPUS`：送入标准 Ogg 页或 IMOP 长度前缀包，内部解码；`DROP_OLD` 同样不支持，选择后打开失败。

```c
#include <os.h>
#include "im_af_player.h"
static void app_fill_tone(int16_t *pcm, uint32_t frames)
{
    static uint32_t phase;
    for (uint32_t i = 0u; i < frames; ++i) {
        pcm[i] = ((phase & 0x100u) != 0u) ? 12000 : -12000;
        phase += 14u;
    }
}
int app_play_pcm_stream(void)
{
    const im_af_pcm_format_t fmt = {
        .sample_rate_hz = 16000u, .channels = 1u,
        .bits_per_sample = 16u, .sample_format = IM_AF_SAMPLE_S16LE,
    };
    im_af_player_cfg_t cfg;
    im_af_player_task_cfg_t task;
    im_af_player_stream_cfg_t sc;
    im_af_player_handle_t h = IM_AF_PLAYER_INVALID_HANDLE;
    int16_t pcm[320];                       /* 320 帧 = 640 字节 */
    int ret;

    ret = im_af_player_cfg_default(&cfg);
    if (ret == IM_AF_OK) ret = im_af_player_init(&cfg);   /* 纯 PCM 起播看 stream_start_threshold_ms */
    if (ret == IM_AF_OK) ret = im_af_player_task_cfg_set_default(&task);
    if (ret == IM_AF_OK) ret = im_af_player_stream_cfg_set_default(&sc);  /* 默认 PCM、BLOCK、SILENCE */
    if (ret != IM_AF_OK) return ret;
    task.pri = IM_AF_PLAYER_PRI_HIGH;
    sc.stream_type = IM_AF_PLAYER_STREAM_TYPE_PCM;
    sc.pcm_input_format = fmt;
    sc.overflow_policy = IM_AF_PLAYER_OVERFLOW_BLOCK;

    ret = im_af_player_open_stream(&sc, &task, &h);
    for (uint32_t i = 0u; ret == IM_AF_OK && i < 100u; ++i) {
        app_fill_tone(pcm, 320u);           /* 业务自备的 PCM 源 */
        ret = im_af_player_write(h, pcm, sizeof(pcm), 1000u);
    }
    if (ret >= 0) ret = im_af_player_set_eos(h);   /* 已缓冲数据播完后进入 COMPLETED */
    (void)im_af_player_close(h);
    (void)im_af_player_deinit();
    return ret;
}
```

- 写入与超时：`im_af_player_write()` 成功返回写入的字节数而不是 0。`timeout_ms=0` 只尝试一次，放不下返回 `IM_AF_ERR_NOT_READY`；有限值到期返回 `IM_AF_ERR_TIMEOUT`；`UINT32_MAX` 无限等待，只有写入成功或 `set_eos()` 才返回，`stop()` 不会解除阻塞中的写入。
- 阈值：纯 PCM 流起播只看全局 `stream_start_threshold_ms`，编码流与混音流看 `stream_cfg.start_threshold_ms`（默认 1000 ms），欠载后按 `resume_threshold_ms`（默认 300 ms，0 表示沿用启动阈值）恢复。编码流的队列容量由 `input_buffer_bytes` 指定，0 表示默认 16 KiB；阈值超过队列容量时 `open_stream()` 返回 `IM_AF_ERR_INVALID_PARAM`。
- 背压与收尾：BLOCK 适合独立生产者线程，不要用在事件回调、中断或 UI 线程；`set_eos()` 之后任何写入都返回 `IM_AF_ERR_BAD_STATE`，已缓冲数据仍会播完并进入 COMPLETED，排空最长 1000 ms。
- `event_cb` 可以为空，但为空时无法感知 COMPLETE/ERROR，产品中应设置。

## 2.5 解码、格式转换与输出格式

- 解码：每个 MP3/Opus 任务有独立解码上下文与解码线程（128 KiB 栈），解出 PCM 后直接转换到全局 `output_format`，再放进该任务的 PCM 队列。编码流延迟由 `stream_buffer_ms` 与 `start_threshold_ms` 共同决定。
- 转换位置：目标永远是全局 `output_format`，编码流在解码线程完成，PCM 文件与 PCM 流在主 worker 写后端之前完成；两侧格式相同时只做一次 `memcpy`。
- 输入组合：PCM 同格式免转换，不同格式需 `enable_fmt_conv=true`；MP3 同率只需 `enable_decoder=true`，异率两者都要开；Opus 固定 48 kHz、默认输出 16 kHz，必须转换。

失败分三类：打开时返回 `IM_AF_ERR_UNSUPPORTED`（Kconfig 未编入或开关未开）；打开成功但任务进入 `IM_AF_PLAYER_ERROR`（码流损坏、解码失败）；能播但音调、速度不对（格式声明与内容不符）。

混音另有格式约束：只接受 S16LE 16-bit 输出，否则 `init` 返回 `IM_AF_ERR_FORMAT`。

## 2.6 混音、ducking 与音量

混音需要 `CONFIG_IMAF_PLAYER_MIX=y`、全局 `cfg.mix.enable_mix=true` 与任务级 `task_cfg.mix.enable_mix=true` 三个条件同时成立；未编入时初始化返回 `IM_AF_ERR_UNSUPPORTED`，全局未开而任务侧开启时打开返回 `IM_AF_ERR_UNSUPPORTED`。输出必须是 S16LE 16-bit，否则 `init` 返回 `IM_AF_ERR_FORMAT`，同时最多 4 路。任务槽共 4 个，文件、流、混音共用，槽满返回 `IM_AF_ERR_NO_RESOURCE`。

ducking 字段：`gain_q8_8` 默认 256（0 在打开时静默归一为 256）、`duckable`、`duck_background`、`duck_attenuation_db` 默认 12（范围 1..45，0 表示默认 -12 dB，不是不压低）、`duck_release_ms` 默认 200。`duck_active` 是全局状态，任意 `duck_background` 输入未排空时压低所有 `duckable` 输入，无法只压低某一路。混音不做余量预留，多路单位增益满幅会削波，应把 `gain_q8_8` 调小（如 200）；`duck_attack_ms` / `duck_release_ms` 默认 20 / 200 ms，暂停的输入贡献静音但不退出混音；必须先初始化全局混音再打开混音任务。独占任务取得焦点时混音输出被暂停且不产生事件，因此提示音也必须配置 `mix.enable_mix=true` 才能与背景同时可闻。`im_af_player_set_volume()` / `set_mute()` 作用于全部任务，范围 0..150，100 为原样，超过 100 时硬件音量按 100 下发、差额由软件增益补足且只对 S16LE 生效；任务级混音音量改用 `set_mix_volume()` / `set_mix_mute()`，范围 0..100，纯软件，对非混音任务返回 `IM_AF_ERR_UNSUPPORTED`。

## 2.7 状态、事件与抢占恢复

- `IM_AF_PLAYER_BUFFERING`：积累数据中，不参与焦点竞争；`pause()` 只记录请求。
- `IM_AF_PLAYER_READY`：输入就绪，等待焦点；可 `start`（幂等）、`write`、`set_eos`、`stop`。
- `IM_AF_PLAYER_RUNNING`：持有焦点并向后端写数据；可 `write`、`set_eos`、`pause`、`stop`。
- `PAUSED` / `INTERRUPTED`：主动暂停，或被更高优先级任务抢占；前者用 `resume`，后者等待自动恢复。
- `COMPLETED` / `STOPPED` / `ERROR`：终态，只能 `close()`，`start` 返回 `IM_AF_ERR_BAD_STATE`。

![图 2-2 Player 生命周期与状态](figures/fig3_player_state.png){width=15.5cm}

播放焦点全局唯一，只属于非混音任务；候选是 READY、RUNNING 或 INTERRUPTED 且未请求 stop/pause 的任务，优先级最高者取得，同优先级时持有者保持。优先级从 `PRI_LOW`（0）、`PRI_NORMAL`（50，默认）、`PRI_HIGH`（100）到 `PRI_URGENT`（255）。抢占在下一轮取数开始时执行，延迟约一个输出周期（默认 10 ms）；未达启动阈值的高优先级任务不会抢占。

- 被抢占：进入 INTERRUPTED，后端按 DROP 停止，已排队音频丢弃并回调 INTERRUPTED；不要重新 `start`，可继续 `write`。
- 抢占者完成或停止：自动重新取得焦点、重启后端，成功后回调 RESUMED。
- `pause()` 后 `resume()`：回到 READY 并重新取得焦点，不补发 RESUMED；只有从 RUNNING 发起的 `pause()` 才进入 PAUSED，PAUSED 下只能 `resume`、`stop`、`close`。
- 欠载：WAIT / SILENCE 保持 RUNNING 不产生事件，WAIT 不补静音、SILENCE 补静音；STOP 进入 STOPPED 并回调，不可恢复。

> **注意：** 事件在 Player worker 上同步回调，回调内不要阻塞、做文件操作或调用 `im_af_player_close()` / `im_af_player_deinit()`。停止用 `im_af_player_stop()`，`close()` 放到回调之外。

终态不可重启，重播需 `close()` 后重新 `open`；`auto_close=false` 时终态不释放槽位，必须显式 `close()`。未取得焦点的任务不会进入 PAUSED，`resume()` 返回 `IM_AF_ERR_BAD_STATE`。`auto_close=true` 的句柄被自动释放后，`get_state()` 返回 `IM_AF_ERR_NOT_FOUND`，轮询时应视为任务结束。

# 3. Cap 数据流与接口

Cap 是取麦克风与 AIC 播放回路的唯一入口，四路输出都来自同一次采集会话。3A 固定在 Cap 内部，参数只通过配置与 ini 下发。

## 3.1 数据流全景

![图 3-1 Cap 数据流](figures/fig8_cap_pipeline.png){width=15.5cm}

Cap 同时读 `AIC_CAP` 麦克风与 `AIC_LOOP` 播放回路，两路经帧同步对齐成每包 320 采样帧，音量只压 CAP 一路，再送 3A。Cap 只有一个会话、没有句柄，所有接口作用于当前会话，订阅者最多 8 个。回调在 Cap 的 worker 线程同步执行，`frame` 是借用指针，回调返回后随时被覆盖，必须复制。

| 环节 | 作用 | 前置条件 | 缺失时 |
|---|---|---|---|
| 采集 | 读麦克风 `AIC_CAP` | 板级命中 `AIC_CAP` 或 `CODEC_CAPTURE` | 打开设备返回 `IM_AF_ERR_NOT_FOUND` |
| 回路 | 读 Player 的 AIC playback | `loop_enabled=true`，Player 以 `use_aic_path=true` 打开且在 RUNNING | 没有 LOOP，也没有 3A |
| 帧同步 | 两路对齐成 320 采样帧一包 | 默认开启 | — |
| 音量 | 只作用于 CAP 路由 | `im_af_cap_set_volume()` / `set_mute()` | 不影响 LOOP |
| 3A | 回声消除、降噪、增益 | `audio_3a.enabled=true` 且 `loop_enabled=true` | 只投递 CAP 与 LOOP |
| 分发 | 按 mask 每路回调一次 | 已 `subscribe` | 收不到任何回调 |

## 3.2 生命周期与订阅

Cap 是单会话、无句柄的 facade，`im_af_cap_init()` 把 cfg 复制进会话，之后修改调用者结构体不再生效，cfg 传 NULL 表示全部用默认值。错误处理只能依赖返回值与 `im_af_cap_get_state()`。`im_af_cap_subscribe()` 在 start 之前或 RUNNING 中都能注册，新订阅者从下一包开始收到数据。

![图 3-2 Cap 生命周期](figures/fig4_cap_routes.png){width=14.5cm}

| API | 前置状态 | 需要处理的返回 |
|---|---|---|
| `im_af_cap_cfg_default` | 无 | cfg 为 NULL 时 `INVALID_PARAM` |
| `im_af_cap_init` | 无活动会话 | `BUSY`（旧会话未 deinit）、`UNSUPPORTED`（能力未编入） |
| `im_af_cap_subscribe` | 已 init，start 前后均可 | `BUSY`（重复注册）、`NO_RESOURCE`（订阅表已满） |
| `im_af_cap_unsubscribe` | 会话存在且该对已注册 | `NOT_FOUND`（未注册） |
| `im_af_cap_start` / `im_af_cap_stop` | start 需 `IM_AF_STREAM_INITED`，已在 RUNNING 时返回 OK；stop 需会话存在 | start：`BAD_STATE`、`FORMAT`、`IO`；stop：无会话时 `INVALID_PARAM` |
| `im_af_cap_deinit` / `im_af_cap_get_state` | 任意状态 / 会话存在 | deinit 无实际失败路径；get_state 无会话时 `INVALID_PARAM` |
| `im_af_cap_set_volume` / `get_volume` / `set_mute` | 已 init | `INVALID_PARAM`（未 init 或音量 > 150）；后端错误码原样返回 |

配置字段的默认值与取值范围：

| 字段 | 默认值 | 取值范围 / 归一化 |
|---|---|---|
| `format` | 16000 Hz / 1 ch / 16-bit / S16LE | 须通过 1.2 校验；3A 只接受这一组合 |
| `loop_enabled` | false | mask 含 LOOP / PROCESSED / VI 或开启 3A 时必须为 true |
| `frames_per_period` | 320 | 须 > 0；3A 运行期须恰为 320，否则同步器拒收并最终进入 ERROR |
| `periods_per_buffer` | 5 | 0→4；须 > 0；与 `frames_per_period` 的乘积不得溢出 uint32 |
| `cap_output_mask` | 0 | 0→CAP（3A 开启时→PROCESSED）；只接受四位组合 |
| `audio_3a.enabled` | false | 未编入 `CONFIG_IMAF_CAP_3A` 时 init 返回 `UNSUPPORTED`；开启时要求 `loop_enabled=true` |
| `audio_3a.loop_cap_diff_ms` | 60 | -1000..1000；仅 3A 开启时校验 |
| `audio_3a.sync_tolerance_us` | 2000 | 须 ≥ 1；填 0 会使 init 直接失败 |

- `im_af_cap_set_volume()` 取值范围 0..150，会话音量初值 100，超过 100 由软件增益补足；`set_mute()` 初值 false，未 start 也会立即下发设备。
- `im_af_cap_stop()` 只停数据流、不释放会话，stop 后再次 init 仍返回 `IM_AF_ERR_BUSY`；init 返回 BUSY 时先查上一会话是否漏了 deinit。
- 订阅上限 8 个；同一 callback 与 user_data 重复注册返回 `IM_AF_ERR_BUSY`，订阅表满返回 `IM_AF_ERR_NO_RESOURCE`，同一 callback 配不同 user_data 属于不同订阅。
- 拆除顺序 stop → unsubscribe → deinit，stop 返回后不会再有回调。

下面的完整示例订阅 CAP 路由并写入 SD 卡，采集 10 秒后拆除。

```c
#include <os.h>
#include <stdio.h>
#include "im_af_cap.h"
#define APP_CAP_PATH "/mscblk1p0/app_cap_s16le_16k.pcm"
static FILE *s_cap_file;
static void app_cap_cb(im_af_cap_output_t mask, const im_af_frame_t *frame,
                       void *user_data)
{
    (void)user_data;
    if (mask == IM_AF_CAP_OUTPUT_CAP && frame != NULL && frame->data != NULL)
        (void)fwrite(frame->data, 1u, frame->bytes, s_cap_file);
}
int app_record_pcm_file(void)
{
    im_af_cap_cfg_t cfg;
    int ret;
    s_cap_file = fopen(APP_CAP_PATH, "wb");
    if (s_cap_file == NULL) return IM_AF_ERR_IO;
    ret = im_af_cap_cfg_default(&cfg);
    if (ret == IM_AF_OK) {
        cfg.cap_output_mask = IM_AF_CAP_OUTPUT_CAP;
        cfg.loop_enabled = false;
        cfg.audio_3a.enabled = false;
        ret = im_af_cap_init(&cfg);
    }
    if (ret == IM_AF_OK) ret = im_af_cap_subscribe(app_cap_cb, NULL);
    if (ret == IM_AF_OK) ret = im_af_cap_start();
    if (ret == IM_AF_OK) os_msleep(10000u);
    (void)im_af_cap_stop();
    (void)im_af_cap_unsubscribe(app_cap_cb, NULL);
    (void)im_af_cap_deinit();
    fflush(s_cap_file);
    fclose(s_cap_file);
    return ret;
}
```

回调在 worker 线程同步执行，回调耗时直接推迟下一包采集；示例为简短直接在回调里 `fwrite()`，产品应复制到环形缓冲，由独立线程落盘（见 3.6）。

## 3.3 四路输出

四条路由是位标志，枚举名统一为 `IM_AF_CAP_OUTPUT_` 加下表的名字，用按位或组合，只接受这四个位，含其他位时 init 返回 `IM_AF_ERR_INVALID_PARAM`。四个路由由会话统一决定，订阅者无法各自裁剪，mask 应取所有消费者需要的并集。

| 路由 | 含义 | 依赖 | 典型用途 |
|---|---|---|---|
| `CAP` | 麦克风 PCM，按 `cfg.format` 输出，受音量与静音影响 | 无 | 录音、自有算法 |
| `LOOP` | Player 的 AIC playback 回路参考 PCM，不受音量影响 | `loop_enabled=true`；Player 以 `use_aic_path=true` 打开且在 RUNNING | AEC 参考、对齐排查 |
| `PROCESSED` | 3A 双工输出（HPF/HDR/AEC/ANR/AGC 之后） | `loop_enabled=true` 且 `audio_3a.enabled=true` | 上行语音、存文件 |
| `PROCESSED_FOR_VI` | 3A 面向 KWS/VI 的辅助输出，使用独立缓冲 | 同 PROCESSED | 唤醒词、语音交互 |

- `cap_output_mask` 默认值为 0，init 时自动替换：`audio_3a.enabled=true` 选 PROCESSED，否则选 CAP；替换结果没有 API 可以读回，需确定行为时直接写显式掩码。含 LOOP、PROCESSED、PROCESSED_FOR_VI 要求 `loop_enabled=true`，含 PROCESSED 或 VI 还要求 `audio_3a.enabled=true`，否则 init 返回 `IM_AF_ERR_INVALID_PARAM`。
- 同一订阅者按 mask 中每个路由各回调一次，一轮顺序固定为 CAP、LOOP、PROCESSED、VI；必须用 `output_mask` 区分，不能按回调次数推断。
- 音量与静音只作用于 CAP 路由，PROCESSED 与 VI 继承 CAP 的音量与静音状态。LOOP 不是独立设备，而是 Player 的 AIC playback 回路，Player 未在播放时 LOOP 没有数据，CAP 也会一起停。

## 3.4 LOOP 与 3A 前置条件

缺一条会在 init 或 start 失败，或者运行中永远不投递。

1. 编译期打开 `CONFIG_IMAF_CAP_3A`（依赖 `COMPONENT_ALGORITHM_VOXA`）；未编入时 `audio_3a.enabled=true` 的 init 返回 `IM_AF_ERR_UNSUPPORTED`。
2. `cfg.format` 必须是 16 kHz、单声道、16-bit、S16LE，同时 `frames_per_period=320`、`periods_per_buffer=5`，对应 20 ms 周期、100 ms 缓冲，不要改。每包必须正好 320 采样帧（640 字节），填成其他非 0 值时 init 与 start 都不报错，但同步器拒收、永远不投递，最终进入粘滞 ERROR。
3. `/mscblk1p0/voxa.ini` 必须存在且可解析，其中 `sample_rate_hz`、`frame_size`、`num_channels` 必须分别为 16000、160、1；VOXA 头文件版本与运行库版本必须一致。
4. `loop_enabled=true` 且 `audio_3a.enabled=true`；3A 在 `im_af_cap_start()` 内初始化，不在 init。
5. 板级要有 AIC_LOOP 角色，Player 用 `use_aic_path=true` 打开且真正在 RUNNING，AIC playback 才有数据。
6. 启动顺序：初始化 Player 并 open_file，轮询 `im_af_player_get_state()` 到 RUNNING，再 init Cap、subscribe、start；播放结束后收到 COMPLETE、STOPPED 或 ERROR 时同步停止 Cap。

![图 3-3 LOOP 与 3A 的数据依赖](figures/fig5_3a.png){width=15.0cm}

格式或 ini 三项不符时 start 返回 `IM_AF_ERR_FORMAT`；ini 缺失、解析失败或版本不一致返回 `IM_AF_ERR_IO`，两者都会把会话置为 ERROR，必须 deinit 后重建。LOOP 读失败或超时时整轮不投递，连 CAP 也收不到；LOOP 启动失败会直接进入 ERROR，AIC_CAP 不会启动。3A 固定在 Cap 内部且不做格式转换，上游只有 48 kHz 或多声道时只能改为无 3A 采集，再在业务侧用 format_convert（5.3）转换。

配对参数默认 `loop_cap_diff_ms=60`、`sync_tolerance_us=2000`；实测回路延迟偏差大时再调，`sync_tolerance_us` 填 0 会让 init 直接失败。

Player 的 RUNNING 早于后端真正打开，轮询到 RUNNING 后仍可能 start 失败，失败时先 deinit 再整体重试。`periods_per_buffer` 显式填 0 会被改为 4，缓冲从 100 ms 降到 80 ms。

> **注意：** EVB 上 AIC playback 使用外部 codec 配置，切到内部 codec 会使 LOOP 没有时钟，数据无效或为静音。拆除必须先 Cap（stop、unsubscribe、deinit）再关 Player，否则 SDK 拒绝关闭 playback 流。

## 3.5 3A 恢复行为

3A 持续返回 `IM_AF_ERR_NOT_READY` 时 Cap 会自动重置，重置期间不投递回调。连续 64 个包没有进展触发一次重置，最多 3 次，任意一次处理成功会清零计数，3 次用完仍失败则置 `IM_AF_STREAM_ERROR`，worker 退出。ERROR 粘滞：stop 不清除，start 返回 `IM_AF_ERR_BAD_STATE`，只能 deinit 后重新 init；回调静默停止、CAP 与 LOOP 同时停且没有通知，应用必须周期轮询 `im_af_cap_get_state()`。

## 3.6 采集到 Opus 到 Ogg 存文件

回调只做复制，编码与落盘放业务线程。

![图 3-4 采集到 Ogg 落盘的流水线](figures/fig6_opus_pipeline.png){width=15.0cm}

下面只是业务线程片段：`fmt`、`file`、`ogg_write_cb`、`biz_pop_pcm` 由应用提供。

```c
/* 业务线程：PCM 队列 → Opus 编码 → Ogg 页 */
im_af_opus_encoder_config_t ecfg = {0};
im_af_ogg_opus_muxer_config_t mcfg = {0};
im_af_encoder_t *enc;
im_af_ogg_muxer_t *mux;
uint8_t pcm[640], packet[4096];
uint32_t consumed, packet_bytes;

ecfg.input_format = fmt;                  /* 16 kHz / 1 ch / 16 bit / S16LE */
ecfg.frame_samples = 320;
ecfg.complexity = 3;
im_af_encoder_init(IM_AF_ENCODER_CODEC_OPUS, &ecfg, &enc);

mcfg.sample_rate_hz = 16000;
mcfg.channels = 1;
im_af_ogg_muxer_init(&mcfg, ogg_write_cb, file, &mux);  /* 写 OpusHead/OpusTags */

while (biz_pop_pcm(pcm, sizeof(pcm))) {   /* 每次正好 320 采样帧 */
    im_af_encoder_process(enc, pcm, sizeof(pcm), packet, sizeof(packet),
                          &consumed, &packet_bytes);
    im_af_ogg_muxer_write_packet(mux, packet, packet_bytes, 960, false);
}
im_af_ogg_muxer_finish(mux);              /* 补 EOS 页 */
im_af_ogg_muxer_deinit(mux);
im_af_encoder_deinit(enc);
```

- `im_af_encoder_process()` 每次必须给满 320 采样帧（640 字节），不足一帧要自行累积。
- muxer init 时同步写出 OpusHead 与 OpusTags；最后一包未标 EOS 时必须调用 `finish()` 补 EOS 页。
- Ogg 的 granule 按 48 kHz 计，320 采样帧对应 `sample_count=960`。文件在 Cap 停止后统一 flush 与关闭。
- 编入 `CONFIG_IMAF_CAP_3A` 时，示例 `im_af_example_cap_encode_opus_file` 会自动改用 PROCESSED 路由，因而额外需要 LOOP 与 `voxa.ini`；未编入时用 CAP 路由。

# 4. 最小接入

三道门见 1.1，这里给出符号、字段、板级前提与上机自检。

## 4.1 编译开关

`CONFIG_IMAF` 是总开关，依赖 `BUILD_CORE_V1`、`MIDDLEWARE_AUDIO_CORE`、`MIDDLEWARE_AUDIO_BOARD` 三项 middleware 同时为 `y`。`IMAF_PLAYER` 与 `IMAF_CAP` 默认 `y`，其余能力默认 `n`。

| 能力 | 编译期符号 | 运行时开关 | 缺一不可的后果 |
|---|---|---|---|
| PCM 播放 | `CONFIG_IMAF`、`CONFIG_IMAF_PLAYER` | 无 | 链接期缺少符号 |
| MP3 或 Opus 播放 | 上述再加 `CONFIG_IMAF_DECODER` 与对应 codec 符号，Opus 还需 `CONFIG_IMAF_FORMAT_CONVERT` | `enable_decoder=true`，Opus 另需 `enable_fmt_conv=true` | 打开返回 `IM_AF_ERR_UNSUPPORTED` |
| 格式转换 | `CONFIG_IMAF_FORMAT_CONVERT` | `enable_fmt_conv=true` | 格式不一致时打开返回 `IM_AF_ERR_UNSUPPORTED` |
| 混音 | `CONFIG_IMAF_PLAYER_MIX` | 全局与任务级 `mix.enable_mix=true` | `im_af_player_init()` 返回 `IM_AF_ERR_UNSUPPORTED` |
| 原始采集 | `CONFIG_IMAF`、`CONFIG_IMAF_CAP` | `cap_output_mask` 含 CAP，`loop_enabled`、`audio_3a.enabled` 均为 `false` | 链接期缺少符号 |
| 3A 采集 | 再加 `CONFIG_IMAF_CAP_3A` | `audio_3a.enabled`、`loop_enabled`、`use_aic_path` 均为 `true`，mask 含 PROCESSED | `im_af_cap_init()` 返回 `IM_AF_ERR_UNSUPPORTED` |
| Opus 编码 | `CONFIG_IMAF_ENCODER`、`CONFIG_IMAF_OPUS_ENCODER` | 无运行时开关，直接调用能力层 | 未编入时 `im_af_encoder_init()` 等返回 `IM_AF_ERR_UNSUPPORTED` |

MP3 解码依赖 `THIRD_PARTY_LIBMAD`，Opus 编解码依赖 `THIRD_PARTY_OPUS`，格式转换依赖 `THIRD_PARTY_AF_RESAMPLE`，3A 依赖 `COMPONENT_ALGORITHM_VOXA`。

```text
CONFIG_BUILD_CORE_V1=y
CONFIG_MIDDLEWARE_AUDIO_CORE=y
CONFIG_MIDDLEWARE_AUDIO_BOARD=y
CONFIG_IMAF=y
CONFIG_IMAF_PLAYER=y
CONFIG_IMAF_CAP=y
```

上述最小集合只够 PCM 播放与原始采集，不含编解码与格式转换。依赖不满足时对应 defconfig 行会被 Kconfig 静默丢弃。构建示例在 SDK 根目录执行：

```bash
tools/imde/bin/imde use-defconfig components/imaf/example/defconfigs/imaf_examples_defconfig
tools/imde/bin/imde -D SDK_APP_DIR=components/imaf/example configure
tools/imde/bin/imde build
```

`CONFIG_IMAF_BUILD_EXAMPLES` 允许 `example/` 作为应用目录，由 `example/main.c` 调用一个入口，同一时刻只能运行一个示例。

## 4.2 运行时开关

| 字段 | 默认值 | 打开方式 |
|---|---|---|
| `enable_decoder` | `false` | init 前置 `true` |
| `enable_fmt_conv` | `false` | init 前置 `true` |
| `use_aic_path` | `false` | init 前置 `true`，需要 `AIC_PLAYBACK` 角色 |
| `mix.enable_mix` | `false` | 全局与任务级同时置 `true` |
| `audio_3a.enabled` | `false` | `im_af_cap_init()` 前置 `true` |
| `loop_enabled` | `false` | mask 含 LOOP 时必须置 `true` |
| `cap_output_mask` | `0`，init 时补为 CAP，3A 打开时补为 PROCESSED | 显式赋需要的路由位 |

运行时开关只在对应的 init 或 open 之前生效。Player 重复 `im_af_player_init()` 返回 `IM_AF_OK` 并忽略新 `cfg`；Cap 会话已存在时二次 init 返回 `IM_AF_ERR_BUSY`。

`stream_cfg` 默认 PCM、16000 Hz、单声道 16-bit S16LE，溢出策略 BLOCK，欠载策略 SILENCE；`file_cfg` 默认同样是 PCM 与 16 kHz 单声道 S16LE。任务级 `pri` 默认 50，`auto_start` 与 `auto_close` 默认 `true`；`max_mix_inputs` 取 0 至 4，0 在 init 时归一为 4，大于 4 返回 `IM_AF_ERR_INVALID_PARAM`；`mix_period_frames` 默认 0，表示按 10 ms 折算。

起播阈值按流类型区分：纯 PCM 用全局 `stream_start_threshold_ms`（40 ms），编码流与混音流用 `stream_cfg.start_threshold_ms`（1000 ms），欠载后由 `resume_threshold_ms`（300 ms）恢复。

3A 另有硬格式：16 kHz、单声道、16-bit S16LE，每包正好 320 采样帧。`frames_per_period` 不是 320 时 init 与 start 都不报错，但同步器拒收全部数据，回调一直不来，最终进入粘滞错误。3A 配置来自 `/mscblk1p0/voxa.ini`，缺失或解析失败时 `im_af_cap_start()` 返回 `IM_AF_ERR_IO`。

## 4.3 板级前提

IMAF 按角色查板级设备表：direction 区分 PLAYBACK、CAPTURE 与 LOOP，表从前向后遍历，首个命中行生效。未命中返回 `IM_AF_ERR_NOT_FOUND`，不重试也不降级。

| 板卡 | 可解析的角色 | 缺失或限制 |
|---|---|---|
| G32S107 EVB | `PWMA`、`AIC_PLAYBACK`、`AIC_CAP`、`AIC_LOOP`、`CODEC_CAPTURE` | `CODEC_PLAYBACK` 返回 `IM_AF_ERR_NOT_FOUND`；播放走 PWMA，用 LOOP 或 3A 时先让 Player 运行 |
| SK full 8910，打开 ICOD 采集 | 同上五个 | `CODEC_PLAYBACK` 缺失，无需切表即可用 LOOP |
| SK full 8910，未打开 ICOD 采集 | 六个角色全部可解析，ES8311 行兼作 AIC 与 codec 设备 | 播放与采集都走 ES8311 |
| 其它板 | 取决于 `board_audio.c` 的设备表 | 未命中的角色返回 `IM_AF_ERR_NOT_FOUND` |

播放前确认 `PWMA` 或 `AIC_PLAYBACK` 至少存在一个，采集前确认 `AIC_CAP` 或 `CODEC_CAPTURE` 存在，用 LOOP 或 3A 前确认 `AIC_LOOP` 与 `AIC_PLAYBACK` 同时存在。

EVB 的 AIC 播放必须用外部 codec：AIC TX 作为时钟主设备，ICOD 的 DAC 未配置。改成内部 codec 会让 AIC TX 失去时钟，LOOP 与 3A 采集到的数据无效。

## 4.4 上机自检清单

| 检查点 | 期望现象 | 不满足先查什么 |
|---|---|---|
| 编译前置 | `.config` 中三项 middleware 均为 `y` | 菜单里看不到 IMAF |
| 链接 | 无 undefined reference | `CONFIG_IMAF` 或子系统符号未打开 |
| `im_af_player_init()` 或 `im_af_cap_init()` | 返回 0 | 格式非法、周期大于缓冲、混音或 3A 未编入 |
| `open_file` | 返回 0，句柄非 0 | 路径与挂载、`pcm_format`、4 个任务槽是否已满、是否已 init |
| 播放状态 | 依次经过 READY 或 BUFFERING、RUNNING、COMPLETED | 一直 BUFFERING 查数据与阈值；ERROR 查后端与 EVB 外部 codec |
| 声音 | 音调与时长正确 | 采样率、声道与 `pcm_format` 不符；静音或音量为 0 |
| 采集回调 | 1 秒内明显增长，`frame_count` 为 320 | 是否订阅；mask 与 `loop_enabled`、`audio_3a.enabled` 是否匹配 |
| `deinit` 与重复运行 | 返回 0，再次 init 也返回 0 | 仍有任务未 close；上次会话没有真正释放 |

失败时先看日志前缀：`im_af device:`、`im_af backend:`、`im_af cap:`、`im_af cap 3a:`。反复运行同一示例时观察堆是否回到基线，漏掉 close 或 unsubscribe 会持续泄漏。

# 5. 能力层

能力层做纯计算，不做 I/O、不建线程、不加锁，文件与互斥由应用负责。Kconfig 关闭时是返回 `IM_AF_ERR_UNSUPPORTED` 的 static inline 桩；软件音量没有开关，始终可用。

## 5.1 MP3 解码与 Opus 解码

解码器共用同一组 API，以 `decoder_type` 区分。四个函数为 `init`、`process`、`get_output_format`、`deinit`，签名见附录 B.3。循环调用 `process` 喂输入，`consumed` 只表示已收进内部 FIFO，不代表已解码；`get_output_format()` 要等第一次 `produced != 0` 之后再查，之前返回 `IM_AF_ERR_NOT_READY` 属正常。

```c
im_af_decoder_config_t cfg = {0};          /* 传 &cfg；config 指针不得为 NULL */
im_af_decoder_t *dec = NULL;
uint32_t consumed = 0u;
uint32_t produced = 0u;
int ret;

ret = im_af_decoder_init(IM_AF_DECODER_TYPE_MP3, &cfg, &dec);
ret = im_af_decoder_process(dec, in + off, len - off, input_eos,
                            pcm, (uint32_t)sizeof(pcm),
                            &consumed, &produced);
off += consumed;                        /* 只表示已收进内部 FIFO */
if (produced != 0u) { /* 写盘或继续处理 */ }
if (ret == IM_AF_DECODER_COMPLETE) { /* 结束，勿再喂输入 */ }
```

- 输入读完后必须再调用一次并置 `input_eos=true`：MP3 靠它解出最后一帧，Opus 靠它裁剪尾部，缺 EOS 会丢失末尾音频。
- 返回 0 表示有进展，1 表示还需继续喂输入，2 表示 EOS 后已处理完，负值查附录 A。输出缓冲至少容纳一个完整采样帧，不足时返回 0 且 `output_bytes=0`。
- 缓冲建议：MP3 解码 8 KiB，Opus 解码 24 KiB，Ogg demuxer packet 64 KiB，Opus 编码 packet 4 KiB。
- 内部 FIFO 满或还在输出上一帧剩余 PCM 时，`consumed_bytes` 可以为 0，这不代表输入有误；`input` 可为 NULL，但仅当 `input_bytes==0`；MP3 下 `output_capacity` 小于 2 字节、Opus 下为 0 时返回 `IM_AF_ERR_INVALID_PARAM`。
- Opus 解码原生输出固定 48 kHz、S16LE、1~2 声道，与源采样率无关；绕过 Player 使用时必须自行重采样，否则变速变调。
- `im_af_decoder_config_t.opus_framing` 无默认值，零初始化即为 `IM_AF_OPUS_FRAMING_OGG`；只有 OPUS 解码读取该字段，MP3 忽略。

Ogg 输入由解码器内部解复用，按字节顺序喂入即可。自行解复用时，用 `im_af_ogg_demuxer_init/process/deinit`，每次最多取回一个完整 packet；`packet_capacity` 不足返回 `IM_AF_ERR_OVERFLOW`，packet 仍留在内部。demuxer 不做重同步，校验不一致返回 `IM_AF_ERR_FORMAT`，只能从流开头重新喂入。

> **注意：** 只有 `open_stream()` 且 `stream_type=OPUS` 的流可在 `opus_framing` 中改选 `IM_AF_OPUS_FRAMING_CUSTOM`（IMOP）；只解不封，通用播放器打不开。

## 5.2 Opus 编码与 Ogg 封装

编码器一次只处理一个完整采样帧，`input_format` 为 S16LE、16-bit、1~2 声道，`frame_samples` 不能为 0。编码器与 muxer 都没有 `*_default()`，配置须逐字段填写；零初始化的字段按下表取值。

| 配置字段 | 默认值 | 取值范围 / 说明 |
|---|---|---|
| 编码 `input_format` | 无 | 采样率 8000 / 12000 / 16000 / 24000 / 48000 Hz；1~2 声道；16-bit S16LE |
| 编码 `frame_samples` | 无 | ≥ 1；实际帧长还须被 libopus 接受（2.5~120 ms） |
| 编码 `application` | 0（即 `OPUS_APPLICATION_AUDIO`） | 0 或 libopus 合法值；非法值使 init 返回 `IM_AF_ERR_NO_RESOURCE` |
| 编码 `bitrate` | ≤ 0（即 libopus 默认） | > 0 时生效，由 libopus 钳到 500..750000 × 声道数 |
| 编码 `complexity` | 0（即 libopus 默认 9） | 0..10；> 10 返回 `IM_AF_ERR_INVALID_PARAM` |
| muxer `sample_rate_hz` | 无 | ≥ 1；0 返回 `IM_AF_ERR_INVALID_PARAM` |
| muxer `channels` | 无 | 1..2 |
| muxer `pre_skip` | 无 | 0..65535，作为 granule 起点 |
| muxer `serial` | 0→1 | 任意 uint32 |
| muxer `vendor` | NULL→`"IMAF"` | NULL 或 NUL 结尾字符串 |

| 函数 | 要点 |
|---|---|
| `im_af_encoder_init(IM_AF_ENCODER_CODEC_OPUS, &ecfg, &enc)` | 只支持 8000/12000/16000/24000/48000 Hz，其他返回 `IM_AF_ERR_INVALID_PARAM` |
| `im_af_encoder_process(enc, pcm, pcm_bytes, packet, cap, &consumed, &packet_bytes)` | `pcm_bytes` 必须等于 `frame_samples × 每帧字节` |
| `im_af_ogg_muxer_init(&mcfg, write_cb, user, &muxer)` | 返回前已写出 OpusHead（BOS）和 OpusTags 两页 |
| `im_af_ogg_muxer_write_packet(muxer, packet, bytes, sample_count, eos)` | 一包一写；`sample_count` 按 48 kHz 换算 |
| `im_af_ogg_muxer_finish(muxer)` | 最后一包未标 EOS 时补 EOS 页，幂等 |

- 编码器不缓冲：多一字节、少一字节都返回 `IM_AF_ERR_INVALID_PARAM`；包缓冲不足返回 `IM_AF_ERR_FORMAT`，不是 `IM_AF_ERR_OVERFLOW`，建议 4 KiB。
- `sample_count` 是每声道采样数，granule 时间轴固定 48 kHz，必须按 `采样数 × 48000 ÷ 输入采样率` 换算；`write_cb` 同步执行，data 仅在回调期间有效；`deinit()` 不补 `finish()`。

## 5.3 格式转换与软件音量

格式转换用 `im_af_format_convert_init(&in, &out, &conv)` 创建，`im_af_format_convert_process(conv, in, in_bytes, &consumed, out, cap, &out_bytes)` 处理，`deinit()` 释放；`get_input_capacity()` 按输出块反查输入。位宽四种格式任意互转；声道只支持恒等、1→N、N→1（N≤8）；采样率可任意非 0 值互转；两侧都不是单声道的 N→M（如 2→4）返回 `IM_AF_ERR_UNSUPPORTED`，需拆成两步。

`input_bytes` 必须是输入采样帧的整数倍，否则返回 `IM_AF_ERR_FORMAT`；`process()` 全有或全无，失败时 `consumed_bytes` 与 `output_bytes` 都为 0。没有 flush 接口，`deinit()` 会丢弃重采样器尾部，结束前需喂静音推出尾部。容量不足与乘法溢出都返回 `IM_AF_ERR_OVERFLOW`。

`im_af_volume_apply(&fmt, data, bytes, volume, muted)` 原地处理交错 PCM，支持 S8LE、S16LE、packed S24LE、S32LE，取值 0~150，100 为原样，0 或 `muted` 清零。超过 150 返回 `IM_AF_ERR_INVALID_PARAM`。它只作用于传入缓冲，不改变 Player/Cap 的全局音量。

# 6. 场景图与排障

## 6.1 场景调用图

### 6.1.1 播放文件

![图 6-1 播放一个文件](figures/scn1_file_play.png){width=11.5cm}

open 后不必再管数据，等终态即可。

### 6.1.2 播放实时流

![图 6-2 播放实时流](figures/scn2_stream_play.png){width=11.5cm}

数据送完后调用 `set_eos()`，不要直接 `stop()`，否则缓冲尾部会被丢掉。

### 6.1.3 混音与提示音 ducking

![图 6-3 混音与提示音 ducking](figures/scn3_mix_ducking.png){width=11.5cm}

两个任务都要开启混音，否则退化为抢占。

### 6.1.4 高优先级抢占与自动恢复

![图 6-4 高优先级抢占与自动恢复](figures/scn4_interrupt_resume.png){width=11.5cm}

抢占不与混音叠加；被抢占的任务自动恢复，应用不要重新 `start()`。

### 6.1.5 播放 + 3A 采集

![图 6-5 播放 + 3A 采集](figures/scn5_play_cap_3a.png){width=11.5cm}

等 Player 进入 RUNNING 再启动 Cap，拆除时先停 Cap 再停 Player。

### 6.1.6 边播放边采集三路输出

![图 6-6 边播放边采集三路输出](figures/scn6_cap_record.png){width=11.5cm}

三路共用一个回调，回调里只做复制。

## 6.2 场景索引

示例由 `CONFIG_IMAF_BUILD_EXAMPLES=y` 编译，在 `example/main.c` 中调用入口，均为阻塞式前台程序，一次只跑一个。

| 场景 | 入口函数（前缀 `im_af_example_`） | 关键配置 |
|---|---|---|
| 播放 PCM / WAV / MP3 / Opus 文件 | `play_file`、`play_file_rate`、`play_mp3_file`、`play_opus_file` | `file_type` 与 `pcm_format`；编码文件开 `enable_decoder`、`enable_fmt_conv` |
| 实时 PCM / MP3 / Opus 流播放 | `play_stream`、`play_mp3_stream`、`play_opus_stream` | `stream_type`；整采样帧写入；写完 `set_eos` |
| 混音与提示音 ducking | `play_mix`、`play_mp3_mix` | 两层 `mix.enable_mix` 同开；`duckable`/`duck_background` |
| 高优先级抢占并自动恢复 | `play_interrupt_resume`、`play_opus_mp3_interrupt` | 两个任务都不开混音；提示任务 `pri` 更高 |
| 采集计数（无 3A） | `cap_without_3a` | mask 保持默认（init 归一为 CAP）；先 `subscribe` 再 `start` |
| 采集 10 秒存 PCM | `cap_record` | 回调内 `fwrite` 到 `/mscblk1p0`；按完整采样帧写入 |
| 3A 采集 | `play_cap_3a_record` | `loop_enabled=true`；`audio_3a.enabled=true`；`frames_per_period=320` |
| 3A 长稳压测与同步恢复 | `play_cap_3a_record_stress`、`play_cap_3a_sync_recover` | 同 3A 采集 |
| 采集 → Opus 编码 → Ogg 存文件 | `cap_encode_opus_file` | `frame_samples=320`；`complexity=3`；拆除前 `im_af_ogg_muxer_finish()` |
| 边播放边采集 | `play_and_cap` | `cap_output_mask`；LOOP/3A 等 Player RUNNING 再 `cap_start` |
| USB 音频播放与原始采集 | `uac` | `USB_GADGET_UAC`；主机播放送 Player，CAP 输出送主机；16 kHz 单声道 S16LE |
| USB 音频播放与 3A 采集 | `uac_with_3a` | UAC 额外开 `IMAF_CAP_3A`；AIC 播放提供 LOOP 参考，PROCESSED 输出送主机 |

## 6.3 常见问题

排查先看状态与返回码，再看日志；同名错误码查附录 A。

| 现象 | 原因 | 处理 |
|---|---|---|
| Player 一直停在 BUFFERING | 未达启动阈值；解码器无输出；短文件未置 EOS | 补足预填充；确认已 `set_eos` |
| 流播放断续、欠载 | 写入慢于实时；回调里做重活 | 提高 `stream_buffer_ms`；回调只置标志 |
| 写入返回 OVERFLOW | `DROP_NEW` 策略；消费停滞 | 改 BLOCK 或 `DROP_OLD`（编码流不支持）；拆小块 |
| 返回 UNSUPPORTED | Kconfig 未编入；运行时开关未开 | 逐项检查 Kconfig 与 `enable_decoder`/`enable_fmt_conv`/`mix.enable_mix` |
| Opus 播放变调 | 输出 16 kHz 未开转换 | 开 `enable_fmt_conv` 或输出 48 kHz |
| Cap 回调不触发 | 未 subscribe 或未 start；mask 不含路由 | 先 subscribe 再 start；核对 mask |
| 只收到 CAP 收不到 LOOP | mask 未含 LOOP；`loop_enabled=false`；Player 的 AIC 通路未运行 | mask 加 LOOP 且 `loop_enabled=true`；等 Player RUNNING |
| 混音无声或 ducking 不生效 | 两层 `mix.enable_mix` 未同开；`duckable`/`duck_background` 未设；把 0 当成关闭 | 两层同开；补齐 duck 字段；0 实为默认约 -12 dB |
| Cap start 返回 IO 或 FORMAT | voxa.ini 缺失或版本不符；格式非 16 kHz 单声道 S16LE | 部署 ini；改 format_convert；会话置 ERROR 后须 deinit 重建 |
| 3A 一直 NOT_READY 最终 ERROR | 帧数不是 320 或 160；LOOP 无有效参考 | 保持 320 与 160；ERROR 后只能 deinit/init |
| 拆除报错或 AIC 播放流关不掉 | 顺序颠倒；Cap 未退订 | `cap_stop` → `unsubscribe` → `cap_deinit` → Player |

## 6.4 日志与定位

IMAF 无独立调试接口，日志只补时间和错误上下文。先按前缀缩小到模块，再看 `sequence`、`timestamp_us`、`status_flags`、`stream_generation`：序列连续、时间差稳定、generation 不变说明采集侧健康；日志有缓冲和级别，不能精确对应某一帧，逐帧定位以 `frame->info` 与落盘 PCM 为准。

| 日志前缀 | 覆盖模块 | 典型关键词 |
|---|---|---|
| `im_af device:` | 设备：角色、格式、读写、音量 | `role=%d not found`、`unsupported pcm format` |
| `im_af backend:` | Player 后端：PWMA/AIC 启动、写、排空 | `PWMA start failed`、`drain timeout` |
| `im_af cap:` | Cap facade 与采集 worker | `init failed`、`no free subscriber slot` |
| `im_af cap 3a:` | VOXA 3A 版本、ini、格式 | `ini parse failed`、`version mismatch` |
| `im_af cap sync:` | 3A 帧同步与恢复 | `recover reason`、`recover complete`（INFO 级，级别须含 INFO） |
| `im_af decoder:` | 解码 worker | `output format unavailable`、`input stalled` |

# 附录 A 错误码速查

以返回值为准，枚举见 `im_af_types.h`。

## A.1 错误码与恢复

| 值 | 枚举 | 可原地重试 | 恢复动作 |
|---|---|---|---|
| 0 | `IM_AF_OK` | — | 继续 |
| -1 | `IM_AF_ERR_INVALID_PARAM` | 否（改参数） | 修正指针、范围、对齐、帧长后重调；init 失败重 init |
| -2 | `IM_AF_ERR_NO_RESOURCE` | 是 | 关闭无用任务、释放内存后重试；仍失败重启 |
| -3 | `IM_AF_ERR_NOT_FOUND` | 否（改参数） | 改句柄、路径、注册对；角色缺失查 `board_audio.c` 重启 |
| -4 | `IM_AF_ERR_BAD_STATE` | 否（重建对象） | close/deinit 后重新 open/init，勿复用终态 |
| -5 | `IM_AF_ERR_BUSY` | 是 | 释放占用者：关任务、Cap 先 deinit、取消订阅 |
| -6 | `IM_AF_ERR_TIMEOUT` | 是 | 确认消费端/后端运行；延长 `timeout_ms` 或改非阻塞写 |
| -7 | `IM_AF_ERR_FORMAT` | 否（改参数） | 码流损坏换输入或重建；包缓冲不足加大 `packet_capacity` 重试同帧 |
| -8 | `IM_AF_ERR_UNSUPPORTED` | 否（改参数） | 改用支持格式/策略，或开 Kconfig 重编译重启 |
| -9 | `IM_AF_ERR_IO` | 是（修复环境） | 检查文件系统、`voxa.ini`、设备、回调；仍失败重启子系统 |
| -10 | `IM_AF_ERR_OVERFLOW` | 视情况 | 扩大缓冲或等待消费；demuxer 用更大非 NULL 缓冲，`input=NULL, input_bytes=0` |
| -11 | `IM_AF_ERR_NOT_READY` | 是 | 稍后重试；先驱动数据就绪，勿忙等 |
| -12 | `IM_AF_ERR_UNDERFLOW` | 否（重建对象） | 公开 API 不直接返回；STOPPED 后重新 open 预填充 |

> **注意：** Player 4 个任务槽满时 `open_file`/`open_stream` 返回 `NO_RESOURCE` 而非 `BUSY`。

> **注意：** Cap 3A 格式不符（采样率、声道、位宽或 ini 的 `sample_rate_hz`/`frame_size`/`num_channels` 非 16000/160/1）返回 `FORMAT`；ini 缺失、解析失败或版本不符返回 `IO`。

# 附录 B API 速查表

签名逐字取自头文件（换行已合并）。"默认"指 `*_cfg_default()` / `*_set_default()` 写入的值，"0→"指 init/open 时的归一化；未标注表示该参数没有默认值、没有额外范围限制，格式仍须通过 1.2 的公共校验与 1.4 的设备约束。完整语义见 include 注释，时序见第 2、3、5 章。

## B.1 Player API

`im_af_player.h`。`int` 返回 0 成功、负值为 `im_af_err_t`；`im_af_player_write()` 成功返回写入字节数。

| 函数签名 | 关键参数（默认值 / 取值范围） | 返回要点 |
|---|---|---|
| `int im_af_player_cfg_default(im_af_player_cfg_t *cfg)` | `cfg`：输出参数，非 NULL；写入值见 B.1.1 | NULL 返回 `IM_AF_ERR_INVALID_PARAM` |
| `int im_af_player_task_cfg_set_default(im_af_player_task_cfg_t *cfg)` | `cfg`：输出参数；写入值见 B.1.1 | 同上 |
| `int im_af_player_stream_cfg_set_default(im_af_player_stream_cfg_t *cfg)` | `cfg`：输出参数；写入值见 B.1.1 | 同上 |
| `int im_af_player_file_cfg_set_default(im_af_player_file_cfg_t *cfg)` | `cfg`：输出参数；写入值见 B.1.1 | 同上 |
| `bool im_af_player_is_initialized(void)` | — | 已初始化 `true`，否则 `false` |
| `int im_af_player_init(const im_af_player_cfg_t *cfg)` | `cfg`：NULL=内置默认；已初始化后再次调用忽略新 `cfg`；`output_buffer_time_ms` / `output_period_time_ms` 为 0 时归一为 100 / 10，随后要求 period ≤ buffer | 幂等 `IM_AF_OK`；格式非法、period > buffer 或混音开启且 `max_mix_inputs` > 4 返回 `IM_AF_ERR_INVALID_PARAM`；能力未编入 `IM_AF_ERR_UNSUPPORTED`；设备初始化失败 `IM_AF_ERR_IO` |
| `int im_af_player_deinit(void)` | — | 仍有任务 `IM_AF_ERR_BUSY`；未初始化 `IM_AF_OK` |
| `int im_af_player_open_file(const char *path, const im_af_player_file_cfg_t *file_cfg, const im_af_player_task_cfg_t *cfg, im_af_player_handle_t *handle_out)` | `path` / `handle_out`：非 NULL；`file_cfg`：NULL=默认 PCM 16 kHz / 1 ch / 16-bit；`cfg`：NULL=默认任务配置 | 参数或 PCM 格式非法 `IM_AF_ERR_INVALID_PARAM`；类型 / 解码器 / 转换不支持 `IM_AF_ERR_UNSUPPORTED`；槽满 `IM_AF_ERR_NO_RESOURCE`；未初始化 `IM_AF_ERR_BAD_STATE` |
| `int im_af_player_open_stream(const im_af_player_stream_cfg_t *stream_cfg, const im_af_player_task_cfg_t *cfg, im_af_player_handle_t *handle_out)` | `stream_cfg` / `cfg`：NULL=默认（见 B.1.1）；`handle_out`：非 NULL；`start_threshold_ms` 换算后不得超过队列容量 | 参数或策略非法 `IM_AF_ERR_INVALID_PARAM`；类型 / 解码器不支持 `IM_AF_ERR_UNSUPPORTED`；未初始化 `IM_AF_ERR_BAD_STATE` |
| `int im_af_player_close(im_af_player_handle_t handle)` | `handle`：任意值；未知或过期句柄视为已关闭 | 恒为 `IM_AF_OK` |
| `int im_af_player_start(im_af_player_handle_t handle)` | 未知句柄 `IM_AF_ERR_NOT_FOUND`；终态不可启动 | 已运行幂等 `IM_AF_OK`；终态 `IM_AF_ERR_BAD_STATE`；线程创建失败 `IM_AF_ERR_NO_RESOURCE` |
| `int im_af_player_pause(im_af_player_handle_t handle)` | 仅 RUNNING 进入 PAUSED；BUFFERING 只记录请求；PAUSED 幂等 | 已有句柄 `IM_AF_OK`（异步生效）；未知句柄 `IM_AF_ERR_NOT_FOUND`；其它状态 `IM_AF_ERR_BAD_STATE` |
| `int im_af_player_resume(im_af_player_handle_t handle)` | 仅 PAUSED 有实际恢复动作，回到 READY；RUNNING 幂等 | 其它状态 `IM_AF_ERR_BAD_STATE` |
| `int im_af_player_stop(im_af_player_handle_t handle)` | 任意状态；异步停止 | 终态幂等；受理 `IM_AF_OK` |
| `int im_af_player_set_eos(im_af_player_handle_t handle)` | 仅实时流任务可用；文件任务返回 `IM_AF_ERR_BAD_STATE` | 排空后进入 `COMPLETED` |
| `int im_af_player_get_state(im_af_player_handle_t handle, im_af_player_task_state_t *state)` | `state`：输出参数，非 NULL | 未知句柄 `IM_AF_ERR_NOT_FOUND`；NULL `IM_AF_ERR_INVALID_PARAM` |
| `int im_af_player_write(im_af_player_handle_t handle, const void *data, uint32_t bytes, uint32_t timeout_ms)` | `bytes`：整采样帧且不超过源队列容量；`timeout_ms`：0=不等待、`UINT32_MAX`=无限等待、其余为毫秒上限 | 成功返回写入字节数；DROP_NEW 拒绝 `IM_AF_ERR_OVERFLOW`；无空间 `IM_AF_ERR_NOT_READY`；等待超时 `IM_AF_ERR_TIMEOUT` |
| `bool im_af_player_is_interrupted(void)` | — | 任一任务被抢占返回 `true` |
| `int im_af_player_set_volume(uint32_t volume)` | `volume`：0..150，初值 100；> 100 仅 S16LE 输出有软件增益补足 | > 150 `IM_AF_ERR_INVALID_PARAM`；未初始化 `IM_AF_ERR_BAD_STATE` |
| `int im_af_player_set_mute(bool mute)` | `mute`：初值 false | 未初始化 `IM_AF_ERR_BAD_STATE` |
| `int im_af_player_set_mix_volume(im_af_player_handle_t handle, uint32_t volume)` | `volume`：0..100，初值 100（Q8.8 256） | > 100 `IM_AF_ERR_INVALID_PARAM`；非混音任务 `IM_AF_ERR_UNSUPPORTED`；未知句柄 `IM_AF_ERR_NOT_FOUND` |
| `int im_af_player_set_mix_mute(im_af_player_handle_t handle, bool mute)` | `mute`：false/true | 非混音任务 `IM_AF_ERR_UNSUPPORTED`；未知句柄 `IM_AF_ERR_NOT_FOUND` |
| `int im_af_player_get_output_format(im_af_pcm_format_t *format)` | `format`：输出参数，非 NULL | 不可用 `IM_AF_ERR_INVALID_PARAM` |

### B.1.1 配置结构默认值与范围

**`im_af_player_cfg_t`**

| 字段 | 默认值 | 取值范围 / 说明 |
|---|---|---|
| `output_format` | 16000 Hz / 1 ch / 16-bit / S16LE | 公共校验见 1.2，设备层另限见 1.4；混音开启时须 S16LE 16-bit |
| `output_buffer_time_ms` | 100 | 0→100；归一化后须 ≥ `output_period_time_ms` |
| `output_period_time_ms` | 10 | 0→10；须 ≤ `output_buffer_time_ms` |
| `stream_buffer_ms` | 2000 | 实时流队列容量；0 合法但仍保留至少 4 帧 |
| `stream_start_threshold_ms` | 40 | 纯 PCM 流起播阈值；派生值为 0 或超过容量时回退为容量 / 4 |
| `task_stack_size` | 8192 字节 | 仅非混音 worker 与混音 feeder 使用；混音 worker 固定 8192，解码 worker 固定 128 KiB |
| `use_aic_path` | false | 打开共享 AIC_PLAYBACK 供 LOOP / 3A 使用，需板级有该角色 |
| `enable_decoder` | false | 未编入 `CONFIG_IMAF_DECODER` 时 init 仍成功，打开编码格式返回 `IM_AF_ERR_UNSUPPORTED` |
| `enable_fmt_conv` | false | 关闭时输入与输出格式必须完全一致 |
| `mix.enable_mix` | false | 全局混音总开关；未编入 `CONFIG_IMAF_PLAYER_MIX` 时 init 返回 `IM_AF_ERR_UNSUPPORTED` |
| `mix.max_mix_inputs` | 4 | 0..4；0→4；> 4 返回 `IM_AF_ERR_INVALID_PARAM`（仅混音开启时校验） |
| `mix.mix_period_frames` | 0 | 0→采样率 / 100（默认 10 ms，不足 1 帧时取 1） |

**`im_af_player_task_cfg_t`**

| 字段 | 默认值 | 取值范围 / 说明 |
|---|---|---|
| `name` | NULL | NULL 或空串→`"im_af_player"`；最多 31 个字符 |
| `pri` | 50（`PRI_NORMAL`） | 0..255，数值越大越优先；同优先级保持当前焦点 |
| `event_cb` | NULL | NULL 表示不回调；在 worker 线程同步执行 |
| `user_data` | NULL | 原样传给 `event_cb` |
| `auto_start` | true | open 后自动起播 |
| `auto_close` | true | 终态后自动释放句柄；需要查询终态时置 false |
| `mix` | 见下表 | 任务级混音与 ducking 参数 |

**`im_af_player_task_mix_cfg_t`**

| 字段 | 默认值 | 取值范围 / 说明 |
|---|---|---|
| `enable_mix` | false | 全局混音关闭时打开返回 `IM_AF_ERR_UNSUPPORTED` |
| `gain_q8_8` | 256 | 0→256；256 为单位增益 |
| `duckable` | false | 允许被提示音压低 |
| `duck_background` | false | 作为提示音压低其他 duckable 输入 |
| `duck_attenuation_db` | 12 | 1..45；0 为固定 1/4 增益（约 -12 dB），≥ 46 按 45 处理 |
| `duck_attack_ms` | 20 | 0→20 |
| `duck_release_ms` | 200 | 0→200 |

**`im_af_player_stream_cfg_t`**

| 字段 | 默认值 | 取值范围 / 说明 |
|---|---|---|
| `stream_type` | PCM(0) | PCM / MP3 / OPUS；其它值打开返回 `IM_AF_ERR_UNSUPPORTED` |
| `pcm_input_format` | 16000 Hz / 1 ch / 16-bit / S16LE | 仅 PCM 流使用；须通过 1.2 校验 |
| `opus_framing` | OGG(0) | OGG / CUSTOM；仅 OPUS 流使用 |
| `input_buffer_bytes` | 0 | 0→16 KiB；仅编码流使用，PCM 流忽略 |
| `start_threshold_ms` | 1000 | 0→全局 `stream_start_threshold_ms`；换算值超过队列容量返回 `IM_AF_ERR_INVALID_PARAM` |
| `resume_threshold_ms` | 300 | 0→沿用启动阈值 |
| `overflow_policy` | BLOCK(0) | BLOCK / DROP_NEW / DROP_OLD；DROP_OLD 仅 PCM，编码流选择后打开失败 |
| `underflow_policy` | SILENCE(1) | WAIT / SILENCE / STOP；仅 PCM，编码流固定 WAIT |

**`im_af_player_file_cfg_t`**

| 字段 | 默认值 | 取值范围 / 说明 |
|---|---|---|
| `file_type` | PCM(0) | PCM / WAV / MP3 / OPUS；其它值打开返回 `IM_AF_ERR_UNSUPPORTED` |
| `pcm_format` | 16000 Hz / 1 ch / 16-bit / S16LE | 仅 PCM 文件使用；WAV 读文件头，MP3 / Opus 忽略 |

`auto_start=true` 时 open 后自动起播；`auto_close=true` 的任务在终态后句柄可能失效，需要最终状态时置 false。`write()` 只接受完整块；任务槽共 4 个，文件、流与混音任务共用。

## B.2 Cap API

`im_af_cap.h`。Cap 为单会话接口，函数均不带 handle。

| 函数签名 | 关键参数（默认值 / 取值范围） | 返回要点 |
|---|---|---|
| `int im_af_cap_cfg_default(im_af_cap_cfg_t *cfg)` | `cfg`：输出参数，非 NULL；写入值见 B.2.1 | NULL 返回 `IM_AF_ERR_INVALID_PARAM` |
| `int im_af_cap_init(const im_af_cap_cfg_t *cfg)` | `cfg`：NULL=默认；`cap_output_mask` 为 0 时按 3A 开关补为 PROCESSED 或 CAP；`periods_per_buffer` 为 0 时补为 4 | 已存在会话 `IM_AF_ERR_BUSY`；参数非法 `IM_AF_ERR_INVALID_PARAM`；3A 未编入 `IM_AF_ERR_UNSUPPORTED`；内存不足 `IM_AF_ERR_NO_RESOURCE` |
| `int im_af_cap_start(void)` | 需已 init 且状态为 INITED | 已 RUNNING 幂等；未 init `IM_AF_ERR_INVALID_PARAM`；其它状态 `IM_AF_ERR_BAD_STATE`；3A / 后端错误原样返回并置 ERROR |
| `int im_af_cap_stop(void)` | 任意会话状态 | 未 init `IM_AF_ERR_INVALID_PARAM`；否则 `IM_AF_OK`；停止后回 INITED，ERROR 保留 |
| `int im_af_cap_subscribe(im_af_cap_frame_cb callback, void *user_data)` | `callback`：非 NULL；`user_data`：可为 NULL，作为配对键；订阅表上限 8 个 | 未 init 或 callback NULL `IM_AF_ERR_INVALID_PARAM`；重复注册 `IM_AF_ERR_BUSY`；槽位满 `IM_AF_ERR_NO_RESOURCE` |
| `int im_af_cap_unsubscribe(im_af_cap_frame_cb callback, void *user_data)` | `callback` / `user_data`：须与注册时一致 | 未 init `IM_AF_ERR_INVALID_PARAM`；无匹配 `IM_AF_ERR_NOT_FOUND` |
| `int im_af_cap_get_state(im_af_stream_state_t *state)` | `state`：输出参数，非 NULL | 未 init 或 NULL `IM_AF_ERR_INVALID_PARAM`；可观察 INITED / RUNNING / ERROR |
| `int im_af_cap_deinit(void)` | — | 恒为 `IM_AF_OK`，无会话也 OK |
| `int im_af_cap_set_volume(uint32_t volume)` | `volume`：0..150，会话音量初值 100；> 100 由软件增益补足 | 未 init 或 > 150 `IM_AF_ERR_INVALID_PARAM`；后端错误原样返回 |
| `int im_af_cap_get_volume(uint32_t *volume)` | `volume`：输出参数，非 NULL | 未 init 或 NULL `IM_AF_ERR_INVALID_PARAM` |
| `int im_af_cap_set_mute(bool mute)` | `mute`：初值 false；未 start 也立即下发设备 | 未 init `IM_AF_ERR_INVALID_PARAM`；后端错误原样返回 |

### B.2.1 配置结构默认值与范围

**`im_af_cap_cfg_t`**

| 字段 | 默认值 | 取值范围 / 说明 |
|---|---|---|
| `format` | 16000 Hz / 1 ch / 16-bit / S16LE | 公共校验见 1.2，设备层另限见 1.4；3A 仅接受 16000 / 1 ch / 16-bit / S16LE |
| `loop_enabled` | false | mask 含 LOOP / PROCESSED / PROCESSED_FOR_VI 或开启 3A 时必须为 true |
| `frames_per_period` | 320 | 须 > 0，且与 `periods_per_buffer` 的乘积不溢出 uint32；3A 运行期须恰为 320 |
| `periods_per_buffer` | 5 | 0→4；须 > 0；与 `frames_per_period` 的乘积不溢出 uint32 |
| `cap_output_mask` | 0 | 只接受 CAP / LOOP / PROCESSED / PROCESSED_FOR_VI 四位组合；0→CAP（3A 开启时→PROCESSED） |
| `audio_3a` | 见下表 | 3A 开关与帧配对参数 |

**`im_af_cap_3a_cfg_t`**

| 字段 | 默认值 | 取值范围 / 说明 |
|---|---|---|
| `enabled` | false | 未编入 `CONFIG_IMAF_CAP_3A` 时 init 返回 `IM_AF_ERR_UNSUPPORTED`；开启时要求 `loop_enabled=true` |
| `loop_cap_diff_ms` | 60 | -1000..1000；仅 3A 开启时校验 |
| `sync_tolerance_us` | 2000 | 须 ≥ 1；仅 3A 开启时校验，0 会使 init 失败 |

回调在 worker 线程同步执行，`frame` 为借用指针，返回后失效，必须复制；回调内不得 `unsubscribe()`。订阅表上限 8 个；3A 须 16000 Hz、单声道、16-bit，且 `frames_per_period` 运行期须恰为 320。

## B.3 能力层 API

`decoder/include`、`encoder/include`、`format_convert/include`、`volume/include`。能力层不加锁，同一实例须串行调用；编码器与 muxer 没有 `*_default()`，配置字段须全部填写。PCM 格式统一按 1.2 校验，设备相关限制见 1.4。

### B.3.1 解码与 Ogg 解复用

| 函数签名 | 关键参数（默认值 / 取值范围） | 返回要点 |
|---|---|---|
| `int im_af_decoder_init(im_af_decoder_type_t decoder_type, const im_af_decoder_config_t *config, im_af_decoder_t **decoder_out)` | `decoder_type`：MP3 / OPUS；`config` / `decoder_out`：非 NULL；OPUS 的 `opus_framing` 取 OGG / CUSTOM | NULL `IM_AF_ERR_INVALID_PARAM`；类型不支持或未编入 `IM_AF_ERR_UNSUPPORTED`；内存不足 `IM_AF_ERR_NO_RESOURCE` |
| `int im_af_decoder_process(im_af_decoder_t *decoder, const uint8_t *input, uint32_t input_bytes, bool input_eos, void *pcm_output, uint32_t output_capacity, uint32_t *consumed_bytes, uint32_t *output_bytes)` | `input`：仅 `input_bytes` 为 0 时可为 NULL；`output_capacity`：至少容纳一帧输出；两个计数指针非 NULL | 0 有进展、1 需继续输入、2 EOS 后完成；参数或容量不足 `IM_AF_ERR_INVALID_PARAM`；码流损坏 `IM_AF_ERR_FORMAT` |
| `int im_af_decoder_get_output_format(const im_af_decoder_t *decoder, im_af_pcm_format_t *format_out)` | 两个参数均非 NULL | 首帧或头解析前 `IM_AF_ERR_NOT_READY`，之后 `IM_AF_OK` |
| `void im_af_decoder_deinit(im_af_decoder_t *decoder)` | `decoder`：可为 NULL | 无返回值 |
| `int im_af_ogg_demuxer_init(im_af_ogg_demuxer_t **demuxer_out)` | `demuxer_out`：非 NULL | NULL `IM_AF_ERR_INVALID_PARAM`；内存不足 `IM_AF_ERR_NO_RESOURCE`；未编入 `IM_AF_ERR_UNSUPPORTED` |
| `int im_af_ogg_demuxer_process(im_af_ogg_demuxer_t *demuxer, const uint8_t *input, uint32_t input_bytes, bool input_eos, void *packet, uint32_t packet_capacity, uint32_t *consumed_bytes, uint32_t *packet_bytes, im_af_ogg_packet_info_t *packet_info)` | `input`：仅 `input_bytes` 为 0 时可为 NULL；`packet_capacity`：须容纳完整一包，不足时包留在内部；三个输出指针非 NULL | 0 取到完整包、1 需输入、2 EOS 后清空；容量不足 `IM_AF_ERR_OVERFLOW`；校验失败 `IM_AF_ERR_FORMAT` |
| `void im_af_ogg_demuxer_deinit(im_af_ogg_demuxer_t *demuxer)` | `demuxer`：可为 NULL | 无返回值 |

**`im_af_decoder_config_t`**

| 字段 | 默认值 | 取值范围 / 说明 |
|---|---|---|
| `opus_framing` | 无默认（零初始化为 OGG） | OGG / CUSTOM；仅 OPUS 校验，MP3 忽略 |

### B.3.2 编码与 Ogg 封装

| 函数签名 | 关键参数（默认值 / 取值范围） | 返回要点 |
|---|---|---|
| `int im_af_encoder_init(im_af_encoder_codec_t codec, const void *config, im_af_encoder_t **encoder_out)` | `codec`：OPUS(0)；`config`：非 NULL，指向 `im_af_opus_encoder_config_t`；`encoder_out`：非 NULL | NULL `IM_AF_ERR_INVALID_PARAM`；codec 不支持 `IM_AF_ERR_UNSUPPORTED`；内存不足 `IM_AF_ERR_NO_RESOURCE` |
| `int im_af_encoder_process(im_af_encoder_t *encoder, const void *pcm, uint32_t pcm_bytes, void *packet, uint32_t packet_capacity, uint32_t *consumed_bytes, uint32_t *packet_bytes)` | `pcm_bytes`：须恰为 `frame_samples × 每帧字节`；`packet_capacity`：须容纳一包，建议 4 KiB；两个计数指针非 NULL | 参数或整帧不符 `IM_AF_ERR_INVALID_PARAM`；libopus 编码失败或包缓冲不足 `IM_AF_ERR_FORMAT` |
| `void im_af_encoder_deinit(im_af_encoder_t *encoder)` | `encoder`：可为 NULL；不隐含 flush | 无返回值 |
| `int im_af_ogg_muxer_init(const im_af_ogg_opus_muxer_config_t *config, im_af_ogg_muxer_write_cb write_cb, void *user_data, im_af_ogg_muxer_t **muxer_out)` | `config` / `write_cb` / `muxer_out`：非 NULL；`user_data`：可为 NULL | 参数非法 `IM_AF_ERR_INVALID_PARAM`；内存不足 `IM_AF_ERR_NO_RESOURCE`；回调失败 `IM_AF_ERR_IO` |
| `int im_af_ogg_muxer_write_packet(im_af_ogg_muxer_t *muxer, const void *packet, uint32_t packet_bytes, uint32_t sample_count, bool input_eos)` | `packet_bytes`：须 > 0；`sample_count`：每声道采样数，按 48 kHz 时间轴换算，0 合法但不推进 granule；已写过 EOS 后再写非法 | 参数非法或已 EOS `IM_AF_ERR_INVALID_PARAM`；granule 溢出 `IM_AF_ERR_OVERFLOW`；回调失败 `IM_AF_ERR_IO` |
| `int im_af_ogg_muxer_finish(im_af_ogg_muxer_t *muxer)` | `muxer`：非 NULL；幂等 | 成功（含已 EOS）`IM_AF_OK`；写失败 `IM_AF_ERR_IO` |
| `void im_af_ogg_muxer_deinit(im_af_ogg_muxer_t *muxer)` | `muxer`：可为 NULL | 无返回值；不自动补 EOS |

**`im_af_opus_encoder_config_t`**

| 字段 | 默认值 | 取值范围 / 说明 |
|---|---|---|
| `input_format` | 无默认 | 采样率 8000 / 12000 / 16000 / 24000 / 48000 Hz；1..2 声道；16-bit S16LE |
| `frame_samples` | 无默认 | ≥ 1（init 只拒绝 0）；实际帧长还须被 libopus 接受（2.5 / 5 / 10 / 20 / 40 / 60 / 80 / 100 / 120 ms） |
| `application` | 0（即 `OPUS_APPLICATION_AUDIO`） | 0 或 libopus 合法取值（2048 / 2049 / 2051 / 2052 / 2053）；其它值使 init 返回 `IM_AF_ERR_NO_RESOURCE` |
| `bitrate` | ≤ 0（即 libopus 默认） | > 0 时生效，由 libopus 钳到 500..750000 × 声道数 |
| `complexity` | 0（即 libopus 默认，9） | 0..10；> 10 返回 `IM_AF_ERR_INVALID_PARAM` |

**`im_af_ogg_opus_muxer_config_t`**

| 字段 | 默认值 | 取值范围 / 说明 |
|---|---|---|
| `sample_rate_hz` | 无默认 | ≥ 1；0 返回 `IM_AF_ERR_INVALID_PARAM` |
| `channels` | 无默认 | 1..2 |
| `pre_skip` | 无默认 | 0..65535，写入 OpusHead 并作为 granule 起点 |
| `serial` | 0→1 | 0 或任意 uint32 |
| `vendor` | NULL→`"IMAF"` | NULL 或 NUL 结尾字符串 |

### B.3.3 格式转换与软件音量

| 函数签名 | 关键参数（默认值 / 取值范围） | 返回要点 |
|---|---|---|
| `int im_af_format_convert_init(const im_af_pcm_format_t *input_format, const im_af_pcm_format_t *output_format, im_af_format_convert_t **converter_out)` | 三个参数均非 NULL；声道只支持恒等、1→N、N→1（N ≤ 8）；采样率可任意非 0 值互转 | 组合不支持 `IM_AF_ERR_UNSUPPORTED`；参数非法 `IM_AF_ERR_INVALID_PARAM`；内存或重采样器失败 `IM_AF_ERR_NO_RESOURCE` |
| `int im_af_format_convert_process(im_af_format_convert_t *converter, const void *input, uint32_t input_bytes, uint32_t *consumed_bytes, void *output, uint32_t output_capacity, uint32_t *output_bytes)` | `input_bytes`：须为输入整帧字节数整数倍；`output_capacity`：≥ 1；两个计数指针非 NULL | 全有或全无；容量不足或计数溢出 `IM_AF_ERR_OVERFLOW`；非整帧 `IM_AF_ERR_FORMAT` |
| `uint32_t im_af_format_convert_get_input_capacity(const im_af_format_convert_t *converter, uint32_t output_bytes)` | `converter` 非 NULL；`output_bytes` 须为输出整帧整数倍 | 返回所需输入字节数；参数错误返回 0 |
| `void im_af_format_convert_deinit(im_af_format_convert_t *converter)` | `converter`：可为 NULL；会丢弃重采样器尾部 | 无返回值 |
| `int im_af_volume_apply(const im_af_pcm_format_t *format, void *data, uint32_t bytes, uint32_t volume, bool muted)` | `format` / `data`：非 NULL；`bytes`：> 0 且为整帧整数倍；`volume`：0..150（100 为原样，0 为静音） | 参数或范围非法 `IM_AF_ERR_INVALID_PARAM`；不完整采样帧 `IM_AF_ERR_FORMAT` |

`im_af_ogg_muxer_deinit()` 不补 EOS，须先 `finish()`；`im_af_ogg_muxer_init()` 写 OpusTags 失败时 OpusHead 已写出，`*muxer_out` 仍为 NULL。
