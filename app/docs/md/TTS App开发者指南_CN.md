# TTS 开发者指南

> G32S10  /  离线语音合成 SDK 与桌面 App  ·  v1.0  ·  2026-11-27

## TTS App 全流程图：从选择文本到播放完成

```text
选择 TXT（/data/ 或 SD 卡）
    │ 等待 ENGINE_READY，提交播放
    ▼
HMI 服务 → App 工作线程
    │ im_tts_hmi_play_start()
    │ im_tts_text_read_chunk()：逐段读取 UTF-8
    ▼
TTS 算法库
    │ tts_process() → UraNUS / TNPU 推理
    ▼
PCM 回调
    │ audio_format_out() → im_tts_player_write()
    ▼
IMAF 播放器 → 扬声器
    │ TXT 读完，等待缓冲播完并关闭播放流
    ▼
PLAY_COMPLETE → UI 页面
```

打开「文本朗读」并等待引擎就绪，再选 TXT 开始播放。后台逐段读取文本，算法生成 PCM，播放器播完后将结果回传页面。

| 到了哪一步 | 可以确认什么 |
| --- | --- |
| `ENGINE_READY` | 引擎和模型已就绪，可以发起播放。 |
| HMI 入队返回 `0` | 播放请求已进入服务队列。 |
| `tts_process()` 正常返回 | 本段交付回调的 PCM 已被消费，后台可以继续处理下一段。 |
| `PLAY_COMPLETE` | 文件已读完，IMAF 已播完缓冲的 PCM，播放流已关闭。 |

**阅读路线。** 接算法依次看[算法接入准备](#算法接入准备)、[SDK 调用](#sdk-调用)和[PCM 出帧](#pcm-出帧)；改 App 看[软件架构](#app-软件架构)，交付前看[编译打包与上板](#编译打包与上板)。

<a id="算法接入准备"></a>

## 算法接入准备：源码、运行库和模型

两棵树都从 SDK 根目录 `proj/` 起算。先看 `tts/` 的公开头文件、静态库和模型，再到 `app_tts/` 看桌面如何调用。

```text
proj/components/algorithm/g32s10/TNPU/         # 算法包与共享运行库
├── tts/                                       # TTS 算法包
│   ├── include/                              # SDK 公共接口
│   │   ├── tts.h                             # 句柄、合成、取消和状态接口
│   │   ├── tts_type.h                        # 配置、PCM 帧和回调签名
│   │   └── version.h                         # 版本宏与 tts_get_version()
│   ├── lib/libtts.a                          # 引擎静态库，链接进固件
│   ├── model/                                # 独立打包的模型与资源
│   │   ├── tts_model.bin                     # Encoder、Decoder、Vocoder、音色
│   │   └── tts_resource.bin                  # 配套运行资源
│   ├── samples/                              # 独立 WAV 样例与板卡配置
│   │   └── sample_tts.c                      # TXT → TTS → SD 卡 WAV
│   └── README.md                             # 算法包版本与上板说明
└── public/                                    # 共享 UraNUS 运行时头文件和库
```

```text
proj/app/app_tts/                              # 桌面「文本朗读」
├── src/                                       # 播放会话与适配层
│   ├── im_tts_app.c                           # 会话生命周期、逐段合成
│   ├── im_tts_text_select.c                   # TXT 浏览、UTF-8 校验和分段
│   ├── im_tts_alg.c                           # 贯通 SDK 创建、合成与 PCM 交接
│   ├── im_tts_player.c                        # IMAF 写入、等待播完
│   └── im_tts_hmi.c                           # UI 命令与异步回执
├── ui/                                        # LVGL 页面、文件浏览与播放控件
├── include/                                   # App 侧接口
│   └── im_tts_hmi.h                           # HMI 命令、事件及参数
├── res/                                       # pic/ 放图标；text/ 放内置 TXT
├── CMakeLists.txt                             # 装配源码、SDK 头文件
├── Kconfig                                    # CONFIG_APP_TTS 与依赖
└── app_fs.cmake                               # 模型、图标、文本进入哪个分区
```

**编译时。** 启用 `CONFIG_COMPONENT_ALGORITHM_TTS`，组件链接 `libtts.a` 并依赖 `algorithm_public`（UraNUS）；业务目标加入 `tts/include/`。

**运行时。** 先确保 `tnpu_init()` 成功。两个模型文件使用同一个算法发布包；桌面从 `/fs/tts/models/` 读取，独立业务可在 `tts_config_t` 中指定路径。

<a id="sdk-调用"></a>

## 算法调用：一个会话，逐段合成

运行环境和模型就绪后，在业务线程创建并初始化一次句柄，再逐段调用 `tts_process()`。接口见 [tts.h](../../../components/algorithm/g32s10/TNPU/tts/include/tts.h) 和 [tts_type.h](../../../components/algorithm/g32s10/TNPU/tts/include/tts_type.h)。

```text
tts_handle_create(&cfg)
    │ 创建句柄
    ▼
tts_get_memory_size(h, &n)
    │ 分配并保留工作区
    ▼
tts_init(h, &mem, &p)
    │ 初始化一次
    ▼
tts_process(h, text, bytes)
    │ 同一句柄逐段复用，重复此步
    │ 所有段完成或取消退出后
    ▼
tts_deinit(h)
    │ 反初始化
    ▼
tts_handle_destory(h)
    └─ 销毁句柄，再释放工作区
```

### 创建句柄

```c
tts_handle_create(&cfg)
```

`cfg` 填 `model_path`、`res_path`、`audio_format`、`audio_format_out`；`cache_frame_count` 取 1–16。路径字符串保留到销毁。失败返回 `NULL`。

### 分配工作区并初始化

```c
tts_get_memory_size(h, &n)
tts_init(h, &mem, &p)
```

查询工作区的字节数 `n`，分配后填 `mem.addr` 和 `mem.size`。工作区保留到销毁后。初始参数 `p` 包含 `speed`、`pitch`、`volume_dbfs`、`voice_id`。

### 逐段合成

```c
tts_process(h, text, bytes)
```

`bytes` 是 UTF-8 字节数，不含结尾 NUL。句柄可复用，保留本段文本到函数返回。成功返回 `0`；非 `0` 时走出错或取消处理。

### 查询与设置参数

```c
tts_get_param(h, &p)
tts_set_param(h, &p)
```

两者操作 `tts_params_t`。推荐在两段之间改参数；合成中调用 `tts_set_param()` 会等本段结束。

### 查询状态与取消

```c
tts_get_state(h)
tts_cancel(h)
```

前者返回 `tts_state_t`；取消由回调外的线程发起，等 `tts_process()` 返回后再复用或释放。

### 反初始化与销毁

```c
tts_deinit(h)
tts_handle_destory(h)
```

合成退出后反初始化、销毁，再释放工作区。`destory` 是 SDK 的实际拼写，函数返回 `void`。

**参数何时生效。** 当前配套模型的 `voice_id` 为 0 女声、1 男声。App 在下一段合成前更新语速与音色；`volume_dbfs` 是合成增益，设备播放音量由播放器设置。

**失败时如何收尾。** 句柄创建成功但工作区分配或初始化失败时，销毁句柄并释放已分配的工作区；已初始化的句柄先反初始化。可参照 [im_tts_alg.c](../../app_tts/src/im_tts_alg.c)，它在创建前先用 `tts_get_version()` 核对 `TTS_SDK_VERSION`。

<a id="pcm-出帧"></a>

## 算法输出：接收 PCM，验证出帧

回调类型为 `tts_audio_frame_out_t`，由 SDK 消费线程调用：

```c
void callback(void *user_data, tts_audio_frame_t *frame)
```

输出为 **16 kHz、单声道、S16LE**，满帧 512 个采样（1,024 字节）；实际长度以 `frame->size` 为准。

```text
SDK 消费线程 → audio_format_out()
    │ 同步消费或复制 PCM
    ├─ 已消费或复制
    │   └─ frame->is_busy = false
    │       └─ 异步任务随后读取副本
    └─ 业务队列满
        └─ 保持 busy，本次不入队
            └─ 约 32 ms 后，SDK 重投同一帧
```

### 同步交给播放器

消费或确认丢弃该帧后置 `frame->is_busy = false`。App 的 `im_tts_alg_output_cb()` 调 `im_tts_player_write()` 时传采样数；底层 `im_af_player_write()` 收字节数。

### 异步播放或写盘

有空位时复制 `frame->data` 的 `frame->size` 字节，入队成功再清 busy。回调返回后只读副本。

### 业务队列满

保持 busy，SDK 约 32 ms 后按 FIFO 重投同一帧。该次不要入队或累计字节。

**避免死锁。** 回调里不要调用 `tts_process()`、`tts_get_param()`、`tts_set_param()`、`tts_deinit()` 或 `tts_handle_destory()`。通过 `audio_format_out_user_data` 传入的上下文须在回调执行期间有效。

### 独立验证：检查算法是否出帧

把下方的 `tts_probe.c` 编入业务固件，按[算法接入准备](#算法接入准备)配置运行环境和模型。上板后，在业务线程调用探针；**返回 0 且 PCM 字节数大于 0** 即通过。

```c
size_t bytes = 0;
int rc = tts_probe(&bytes);  /* 验证 rc == 0 && bytes > 0 */
```

**未通过时。** 初始化失败先查 TNPU、模型路径和 SDK 版本；已有帧但合成一直不返回，先确认回调有无漏清 busy，或下游队列是否一直满。要验证 WAV 输出，参照 [sample_tts.c](../../../components/algorithm/g32s10/TNPU/tts/samples/sample_tts.c)。

#### 探针完整实现：`tts_probe.c`

```c
#include <stdlib.h>
#include "tts.h"

static void count_pcm(void *user, tts_audio_frame_t *frame)
{
    if (frame == NULL) return;
    if (frame->data != NULL) *(size_t *)user += frame->size;
    frame->is_busy = false;
}

int tts_probe(size_t *bytes)
{
    static const char text[] = "你好。";
    if (bytes == NULL) return -1;
    *bytes = 0;
    const tts_config_t cfg = {
        .model_path = "/fs/tts/models/tts_model.bin",
        .res_path = "/fs/tts/models/tts_resource.bin",
        .audio_format = { .sample_rate_hz = 16000, .bit_depth = 16,
                          .channels = 1, .frame_samples = 512 },
        .cache_frame_count = 1, .audio_format_out = count_pcm,
        .audio_format_out_user_data = bytes
    };
    const tts_params_t p = {
        .speed = 1.0f, .pitch = 1.0f, .volume_dbfs = 0.0f, .voice_id = 0
    };
    tts_handle_t *h = tts_handle_create(&cfg);
    if (h == NULL) return -1;
    tts_meminfo_t mem = {0};
    int rc = -1;
    if (tts_get_memory_size(h, &mem.size) == 0 && mem.size > 0)
        mem.addr = malloc(mem.size);
    if (mem.addr != NULL && tts_init(h, &mem, &p) == 0) {
        rc = tts_process(h, text, sizeof(text) - 1);
        if (tts_deinit(h) != 0) rc = -1;
    }
    tts_handle_destory(h);
    free(mem.addr);
    return rc == 0 && *bytes > 0 ? 0 : -1;
}
```

<a id="app-软件架构"></a>

## App 软件架构：模块和线程怎么协作

LVGL 投递命令，HMI 校验并分派，App 工作线程持有算法句柄，SDK 消费线程通过 PCM 回调把音频交给 IMAF。UI 根据异步回执更新状态。

```text
LVGL 线程（ui/）
    │ 页面提交播放、浏览和控制命令
    ▼
HMI 服务线程（im_tts_hmi.c）
    │ 复制请求、浏览和控制
    ▼
App 工作线程（im_tts_app.c）
    │ 读取文本、更新参数、逐段合成
    ▼
SDK 消费线程（im_tts_alg.c）
    │ PCM 回调
    ▼
IMAF 播放器（im_tts_player_write()）

状态回执：HMI / App → UI 事件队列 → LVGL 页面
```

### UI 与 HMI

LVGL 调 `im_tts_ui_send_msg_to_service(cmd, request)`，`0` 只表示请求已入队；HMI 拷贝请求。用 [im_tts_hmi.h](../../app_tts/include/im_tts_hmi.h) 定义消息，界面从 `im_tts_ui_hmi_handler()` 收回执。

### 文件浏览与分段

HMI 用 `im_tts_text_select_browse()` 处理 `BROWSE`；换目录或来源时按 `browse_id` 丢弃旧批次。工作线程用 `im_tts_text_read_chunk()` 校验 UTF-8、优先按句末切分。当前 App 以 60 字节为分段目标，确保不切断字符。

### 会话与合成

`im_tts_app_init()` 创建工作线程；引擎就绪后回 `ENGINE_READY`。收到 `PLAY` 后，`im_tts_app_play_file()` 读取完整路径指向的 TXT；每段前应用语速和音色，再调用 `im_tts_alg_process()`。

### 暂停、停止与退出

`PAUSE`／`RESUME`／`STOP`／`DEINIT` 不带数据。等 `PLAY_PAUSED`／`PLAY_RESUMED` 确认切换、等 `PLAY_STOPPED` 确认收尾；失败回 `PLAY_CONTROL_ERROR`。退出等 `EXIT_APP` 后再打开页面。

**播放命令怎么填。** `request.play.src` 选 `IM_TTS_SRC_FROM_FLASH` 或 `IM_TTS_SRC_FROM_SD`，`request.play.path` 填 `/data/` 或 `/mscblk1p0/` 下的完整 TXT 路径。自然播完回 `PLAY_COMPLETE`，失败回 `ERROR`。常用事件在此省略 `IM_TTS_UI_CMD_` 前缀。

**播完一篇 TXT。** TXT 读完后，`im_tts_player_drain()` 用 `im_af_player_set_eos()` 通知播放器，等 `IM_AF_PLAYER_EVENT_COMPLETE`，关闭播放流后才回 `PLAY_COMPLETE`。独立接算法时，输出队列由业务自行收尾。

<a id="编译打包与上板"></a>

## App 交付：编译、打包到上板试听

准备 **Python 3.10+、CMake、Ninja、Ingenic RISC-V 交叉工具链**。工具链可放在 `tools/toolchains/`，或把其 `bin/` 加入 `PATH`。从 `proj/` 执行以下命令；`config tts` 读取 `app/config/tts_app_defconfig`，启用 `CONFIG_APP_TTS=y`，默认输出到 `proj/build/`。Windows 在 PowerShell 里将 `./build.sh` 换为 `.\build.cmd`，参数相同。

```text
./build.sh config tts
    │ 选择 TTS 配置
    ▼
./build.sh
    │ 编译 V1 固件：g32s10_v1.bin
    ▼
./build.sh pack
    ├─ 启动镜像：spl_with_zero.bin
    ├─ 资源分区：fs.yaffs2
    └─ 数据分区：data.yaffs2
```

**SPL 路径报错时。** 若旧的 `…_withoutHS.bin` 不存在，核对 `code/soc/g32s10/spl/` 下的 `…-uart0.bin` 是否匹配实际硬件。更新 `app/build.py` 中当前板卡的 `BOARDS` → `spl` 后重跑配置。

```bash
cd app
./build.sh config tts
./build.sh status   # 确认 Application: tts，并核对 Board
./build.sh         # 只编译，生成 g32s10_v1.bin
./build.sh pack    # 打包全部；也可分别用 pack fw、pack fs、pack data
```

| `proj/build/artifacts/` | 内容与用途 |
| --- | --- |
| `spl_with_zero.bin` | SPL 与原始 V1 固件拼接后的启动镜像；`g32s10_v1.bin` 是中间产物。 |
| `fs.yaffs2` | 资源分区。模型进 `/fs/tts/models/`，图标进 `/fs/tts/pic/`。 |
| `data.yaffs2` | 初始数据分区。内置 TXT 来自 `app_tts/res/text/`，上板在 `/data/`。 |

**改完怎么出包。** 改 C 源码先重新编译，再执行 `pack fw`；仅换模型或图标执行 `pack fs`；仅改 `app/app_tts/res/text/` 里的 TXT 执行 `pack data`。改过配置要重新编译；改过预设或 SPL 路径先重新运行 `config tts`。

### 上板听第一句

按实际分区表用 Burner 写启动镜像和 `fs`，初次部署再写 `data`。默认 NAND 镜像的 YAFFS2 页大小为 2,048 字节；覆盖已有 `data` 前先备份。

启动后进入「文本朗读」，等「引擎就绪」，在「存储来源」选 `data`，选 `01_中文短句.txt` 并点「开始播放」。听到声音且页面提示「播放完成」即通过；也可查串口日志 `tts_app: playback complete`。
