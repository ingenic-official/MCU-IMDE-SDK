# ADC MID Examples

[English](README.en.md) | 中文
本目录提供两类 ADC middleware (MID) 程序：面向应用的简洁采样示例，以及完整的 API 回归测试。入口 [main.c](main/main.c) 保持简短，只需选择 ADC 实例和一个示例即可运行。

各示例的调用顺序和线程/ISR 分工见[示例流程图](example_flowcharts.md)。

运行哪个示例由 [main.c](main/main.c) 中的 `IM_ADC_EXAMPLE_SELECTION` 决定。Polling 单帧示例每次运行都会输出已交付的 12-bit 样本值；样本 `index` 对应的通道为 `channels[index % channel_count]`。

内容导航：

- [连续 DMA 交付语义](#连续-dma-交付语义)——单帧示例与压测共用的交付规则；
- [选择示例](#选择示例)——如何切换到其它实例或示例；
- [示例做什么](#示例做什么)——各示例的主流程；
- [完整功能测试与实机验证](#完整功能测试与实机验证)；
- [硬件连接](#硬件连接)；
- [文件说明](#文件说明)；
- [连续 DMA 压力测试](#连续-dma-压力测试)；
- [构建](#构建)——FPGA/板测 defconfig 与可选 CPM 时钟。

## 连续 DMA 交付语义

`IM_ADC_EXAMPLE_DMA_CONTINUOUS` 与 `IM_ADC_EXAMPLE_DMA_CONTINUOUS_STRESS` 共用同一套
MID 交付语义；本节以单帧示例说明，`main.c` 当前默认运行的是压力测试版本（见下方
“连续 DMA 压力测试”）。正式 MID 驱动不包含历史启动追踪和阶段性诊断开关。正常路径仍在
HAL 启动期间暂时屏蔽本 ADC 的中断入口，HAL 返回后恢复，防止启动重入；这与诊断模式下
持续关闭入口的行为不同。单帧示例使用
`IM_ADC_RUN_MODE_DMA` 与 `IM_ADC_ACQUISITION_CONTINUOUS`，由 MID 配置 SEQ1
循环 DMA；ADC 的 `DMA_FIN` 只表示一次 FIFO/DMA 进度通知，MID 根据 DMA
字节进度计数累计搬运进度，累计达到整缓冲区后才增加 `sample_count` 并投递
`IM_ADC_EVENT_FRAME_READY`，状态继续保持 BUSY。

连续模式不注册或接管 PDMA IRQ。MID 通过 HAL 提供的 `SEQ1_DMA_RCNT` 读数，在每次
`DMA_FIN` 回调中计算无符号计数器差值并累计 DMA 字节进度；MID 内部按计数器的实际
宽度（掩码到 16 位）处理增量，因此两次进度通知之间不能跨过 64 KiB 的 DMA 进度，
否则该次进度会被误判为没有推进。一次通知若跨过多个完整缓冲区，MID 会逐个发送
`FRAME_READY`（单次服务最多 4 个，其余顺延；积压超过 8 个完整缓冲区时超出部分计入
`im_adc_get_dropped_frame_count()`）；由于目标是循环缓冲区，应用回调收到通知时
缓冲区可能已经被后续 DMA 覆盖，必须及时投递复制任务或停止采样。

`sample_count` 只统计已经按完整缓冲区交付的样本，并在 `UINT32_MAX` 饱和；ERROR
快照不额外计入尚未交付的部分帧。若一次通知跨过多个完整缓冲区，MID 会逐帧发送
`FRAME_READY`，因此回调必须保持轻量，不能用阻塞操作或长期屏蔽 ADC IRQ 的方式积攒帧。

当前内部配置如下：

| 配置 | 当前值 | 含义 |
| --- | --- | --- |
| 示例实例 / 选择 | `IM_ADC_INSTANCE_0` / `IM_ADC_EXAMPLE_DMA_CONTINUOUS` | 本节描述的单帧示例 |
| 通道/容量 | CH0、CH1 / 256 个 `uint32_t` | 1024 字节循环缓冲区 |
| 连续 DMA 描述符数 | `1U` | 覆盖整个调用方缓冲区 |
| `IM_ADC_CONTINUOUS_DRT` | `HAL_ADC_DRT_FIFO_GE_16` | FIFO 请求阈值，不是帧长度 |
| `IM_ADC_SEQ1_CONTINUOUS_INTERVAL` | `0x800U` | 保守的组间隔计数，不是毫秒值 |
| 历史诊断开关 | 不属于正式 MID 驱动 | 使用正常路径 |

上述组间隔和 FIFO 阈值是当前 FPGA 验证配置，不代表最大吞吐率。

示例线程等待首个 `FRAME_READY`，确认 `sample_count` 至少达到 256 后调用
`im_adc_stop()`，再输出停止时缓冲区中的通道交错样本，最后调用
`im_adc_deinit()`。回调只使用原子计数、最近样本计数和错误标志，不打印、不等待、不读取缓冲区；
缓存维护由 HAL 完成。连续模式没有自然 COMPLETE，示例也不调用同步
`im_adc_wait()` 或 `im_adc_read()`。

日志先显示 `stop` 再显示样本，是因为线程在停止成功后才遍历缓冲区。循环覆盖可能
已经进入下一圈，停止并不保证保留回调时那一帧的副本；日志中的 CH 标签按配置推导，
不是硬件打包的通道号。

预期日志应包含：

- `ADC MID DMA CONTINUOUS: start returned ret=0 state=2`；
- `wait finished ret=0`、`frames>=1`、`callback_samples>=256`、`state=2`、
  `samples>=256`、`errors=0x00000000`；
- `stop returned ret=0`、256 个 `sample[...] CH...` 输出；
- `deinit returned ret=0`，以及 main 的 `example completed successfully, passed`。

`frames` 统计 `FRAME_READY` 回调次数，不是 ADC IRQ 次数。线程可能在多帧之后才获得
执行权，所以不要求样本累计数恰好等于 256；运行中 `state=2` 表示 BUSY，停止成功后
`state=1` 表示 READY。连续请求的 `status=2` 是 `IM_ERR_NOT_READY` 初始状态，不能
仅凭它判定失败。

一次 FPGA 验证日志确认了首个完整缓冲区的交付和清理：`frames=1 callback_samples=256
samples=256`，256 个样本齐全，CH0 从 `0x400` 到 `0x47f`，CH1 从 `0x500` 到
`0x57f`，交错排列且连续递增。该递增模式是此次 FPGA 测试数据特征，并非真实模拟
输入必须遵循的规律；本次日志不覆盖多圈覆盖、长期压测、计数器回绕或样本计数饱和。

正式 MID 驱动已移除连续启动追踪、IRQ 窗口和限次 IRQ 等临时诊断代码；如需查阅排查过程，
请参考历史调试记录 `dma_continuous_debug_notes.md`（当前仓库快照未包含该文件）。应用侧无需设置任何 MID 诊断宏。

历史调试记录保存了当时的开关配置、日志判读和复现步骤，不是当前版本的可配置接口。

## 选择示例

当前 `main.c` 默认选择 ADC0 的连续 DMA 压力测试
（`IM_ADC_EXAMPLE_DMA_CONTINUOUS_STRESS`）。若要运行其他示例，在 [main.c](main/main.c) 中修改：

```c
#define IM_ADC_EXAMPLE_INSTANCE  IM_ADC_INSTANCE_0
#define IM_ADC_EXAMPLE_SELECTION IM_ADC_EXAMPLE_POLLING_SINGLE
```

示例选择项定义在 [im_adc_example.h](main/im_adc_example.h)。将 `IM_ADC_EXAMPLE_INSTANCE` 改为 `IM_ADC_INSTANCE_1` 即可在 ADC1 运行同一份示例；目前支持的有效组合如下：

| 实例 | Polling | IRQ | DMA |
| --- | --- | --- | --- |
| ADC0 | SINGLE, FINITE | SINGLE, FINITE | SINGLE, FINITE, CONTINUOUS |
| ADC1 | SINGLE, FINITE | SINGLE, FINITE | SINGLE, FINITE, CONTINUOUS |

例如，运行 ADC1 的 IRQ 有限采样：

```c
#define IM_ADC_EXAMPLE_INSTANCE  IM_ADC_INSTANCE_1
#define IM_ADC_EXAMPLE_SELECTION IM_ADC_EXAMPLE_IRQ_FINITE
```

或运行 ADC0 的连续 DMA：

```c
#define IM_ADC_EXAMPLE_INSTANCE  IM_ADC_INSTANCE_0
#define IM_ADC_EXAMPLE_SELECTION IM_ADC_EXAMPLE_DMA_CONTINUOUS
```

`CONTINUOUS` 只支持 DMA。这不是示例限制，而是当前 MID 的公开能力边界。选择 `IM_ADC_EXAMPLE_FUNCTIONAL_TEST` 可以运行完整 API 与硬件路径回归测试。选择 `IM_ADC_EXAMPLE_DMA_CONTINUOUS_STRESS` 可以运行连续 DMA 长时间压力测试；该测试默认无限运行，适合让设备持续运行一晚。

## 示例做什么

每个应用示例都固定采集两个通道：通道 0、通道 1。其主流程只有：

```text
im_adc_init -> (Polling SINGLE/FINITE: im_adc_read | IRQ/DMA SINGLE/FINITE: im_adc_start + im_adc_wait | DMA CONTINUOUS: im_adc_start + FRAME_READY + thread-side im_adc_stop) -> print/copy samples -> im_adc_deinit
```

Polling 的 SINGLE/FINITE 示例使用 `im_adc_read()`，因此在函数返回时样本已经可用。IRQ 和 DMA 的 SINGLE/FINITE 示例使用 `im_adc_start()` 后接 `im_adc_wait()`。连续 DMA 示例调用 `im_adc_start()` 后等待 `FRAME_READY` 通知，在线程上下文调用 `im_adc_stop()` 固定缓冲区内容后输出整帧，再调用 `im_adc_deinit()`。连续模式没有自然完成点，`im_adc_read()` 和 BUSY 状态下的 `im_adc_wait()` 均返回 `IM_ERR_UNSUPPORTED`；`FRAME_READY` 不唤醒 waiter，回调后状态仍为 `BUSY`。DMA 直接写入调用方的 4 字节对齐缓冲区，cache 维护由 HAL 完成。

连续 DMA 的事件回调只递增原子帧计数、保存最近样本计数或保存错误位，不打印日志、不阻塞、也不调用 ADC MID 控制 API。这符合回调通常位于 ISR 上下文的约束。

## 完整功能测试与实机验证

在 [main.c](main/main.c) 中选择：

```c
#define IM_ADC_EXAMPLE_SELECTION IM_ADC_EXAMPLE_FUNCTIONAL_TEST
```

功能测试使用 ADC0 的 CH0/CH1，并依次覆盖：

- MID 配置/请求初始化、空指针和非法参数检查；
- Polling SINGLE/FINITE；
- IRQ SINGLE/FINITE；
- DMA SINGLE/FINITE；
- DMA CONTINUOUS 的启动、首帧、状态检查和 stop；
- ADC MID 状态与 HAL 状态配对检查；
- 样本范围、完成事件、错误标志、DMA 路径和 deinit 清理。

状态配对检查的稳定预期为：

| 测试阶段 | MID 状态 | HAL 状态 | 活动序列 |
| --- | --- | --- | --- |
| 初始化完成 | `READY` | `READY` | 无 |
| SINGLE/FINITE 完成 | `READY` | `READY` | 无 |
| CONTINUOUS 启动/首帧 | `BUSY` | `BUSY` | `SEQ1` |
| CONTINUOUS stop 完成 | `READY` | `READY` | 无 |

测试成功时日志末尾应出现：

```text
ADC MID functional test passed
```

独立连续 DMA 示例已在 FPGA 上通过首帧验证；完整功能测试需单独选择并重新运行。Polling 超时和硬件错误的 MID/HAL 状态差异属于故障路径，
当前功能测试会在异常日志中记录两套状态，但不强制制造不可稳定复现的故障。

## 硬件连接

在 FPGA board 上，本示例的引脚复用与通道选择如下：

| 实例 | 通道 | 引脚 |
| --- | --- | --- |
| ADC0 | CH0, CH1 | GPIOC0, GPIOC1 |
| ADC1 | CH0, CH1 | GPIOC8, GPIOC9 |

引脚复用由镜像/BSP 负责：FPGA image5 的 BSP 没有 ADC pinmux 条目，除完整功能测试会显式把 PC0/PC1 配成 function 0 外，其余示例依赖这些引脚的复位默认 function 0；SK_SLT 板测镜像使用 `test/bsp/g32s10/g32s103_sk_slt/board_pinmux.c`，其中只显式配置了 PC0/PC1。运行前应向所选引脚接入有效模拟信号。日志中的每个样本仅为 `0..4095` 的 12-bit ADC 值，并非直接的电压单位。若要换通道，除了修改目标示例源文件中的 `channels` 数组，还要按原理图确认或补充对应引脚的 pinmux。

## 文件说明

| 文件 | 作用 |
| --- | --- |
| [main.c](main/main.c) | 选择实例和启动一个独立示例或完整回归测试。 |
| [im_adc_example.h](main/im_adc_example.h) | 示例选择枚举与各独立文件的入口声明。 |
| [im_adc_example_polling_single.c](main/im_adc_example_polling_single.c) | Polling + SINGLE 示例。 |
| [im_adc_example_polling_finite.c](main/im_adc_example_polling_finite.c) | Polling + FINITE 示例。 |
| [im_adc_example_irq_single.c](main/im_adc_example_irq_single.c) | IRQ + SINGLE 示例。 |
| [im_adc_example_irq_finite.c](main/im_adc_example_irq_finite.c) | IRQ + FINITE 示例。 |
| [im_adc_example_dma_single.c](main/im_adc_example_dma_single.c) | DMA + SINGLE 示例。 |
| [im_adc_example_dma_finite.c](main/im_adc_example_dma_finite.c) | DMA + FINITE 示例。 |
| [im_adc_example_dma_continuous.c](main/im_adc_example_dma_continuous.c) | DMA + CONTINUOUS 示例及 ISR 安全回调。 |
| [im_adc_example_dma_continuous_stress.c](main/im_adc_example_dma_continuous_stress.c) | DMA + CONTINUOUS 长时间压力测试。 |
| [im_adc_example_functional_test.c](main/im_adc_example_functional_test.c) | 从原 `main.c` 拆出的完整 MID API 功能测试与故障诊断。 |
| [im_adc_example_cpm.h](main/im_adc_example_cpm.h) | 可选 SADC 时钟配置接口、参数说明和便捷宏。 |
| [im_adc_example_cpm.c](main/im_adc_example_cpm.c) | 通过 CPM 选源、请求频率并打开 CGU/门控的实现，仅在 `IM_ADC_EXAMPLE_USE_CPM=1` 时编译。 |
| `dma_continuous_debug_notes.md` | 连续 DMA 历史诊断阶段、开关和日志判读记录（当前仓库快照未包含）。 |

应用示例的正常路径通过公共 `im_adc.h` API 工作；历史诊断分支和完整回归测试中的寄存器快照仅用于排障，不应复制到普通应用数据路径。

## 连续 DMA 压力测试

在 [main.c](main/main.c) 中选择：

```c
#define IM_ADC_EXAMPLE_INSTANCE  IM_ADC_INSTANCE_0
#define IM_ADC_EXAMPLE_SELECTION IM_ADC_EXAMPLE_DMA_CONTINUOUS_STRESS
```

压测只启动一次 `im_adc_start()`，不会周期性 stop/restart，从而持续覆盖同一块循环 DMA 缓冲区。回调中只做原子计数和错误快照，线程每 1 ms 检查一次运行状态。

默认行为：

- 缓冲区容量为 256 个 `uint32_t` 样本，通道为 CH0、CH1。
- 每 10 秒输出一次累计运行时间、`FRAME_READY` 次数和样本计数。
- 2 秒内没有新的 `FRAME_READY`、出现运行期错误，或设备不再处于 `BUSY` 时立即退出并清理。
- `IM_ADC_EXAMPLE_DMA_CONTINUOUS_STRESS_MAX_RUNTIME_MS` 默认为 `0U`，表示无限运行。
- 退出前调用 `im_adc_stop()`，检查最终缓冲区中的每个样本是否仍在 `0..4095`，最后调用 `im_adc_deinit()`。

长期运行时，重点观察日志中的 `errors=0x00000000`、`callback_errors=0`（错误事件次数）、持续递增的 `frames` 和 `samples`。如果测试异常退出，`end` 日志中的 `ret`、错误位和累计计数可用于判断是 ADC/DMA 错误、帧停止推进还是对象状态异常。由于 MID 不注册 PDMA IRQ，DMA 控制器自身的传输错误是否能形成运行期错误事件取决于 HAL/系统 DMA IRQ owner；ADC overrun、PHY 和 event 错误仍由 ADC IRQ 报告。

## 构建

本目录提供两份 defconfig：

| defconfig | 用途 | 关键配置 |
| --- | --- | --- |
| `adc_example_defconfig` | FPGA 镜像 | `CONFIG_BOARD_FPGA_IMAGE5=y`、UART1 750000、`CPM_ENABLE_STUB=y` |
| `adc_example_board_defconfig` | G32S103 SK_SLT 板测 | `CONFIG_BOARD_G32S103_SK_SLT=y`、UART1 115200、SPL 前置 `spl-pad-uart1.bin`、真实 CPM |

FPGA 镜像，在 SDK 根目录执行：

```sh
tools/imde/bin/imde use-defconfig code/middleware/adc/example/adc_example_defconfig
tools/imde/bin/imde -D SDK_APP_DIR=code/middleware/adc/example configure
tools/imde/bin/imde build
```

板测镜像（示例自己通过 CPM 建立 SADC 时钟）：

```sh
tools/imde/bin/imde use-defconfig code/middleware/adc/example/adc_example_board_defconfig
tools/imde/bin/imde -D SDK_APP_DIR=code/middleware/adc/example \
  -D IM_ADC_EXAMPLE_USE_CPM=1 configure --fresh
tools/imde/bin/imde build
```

板测固件是 `spl_with_zero.bin`（SPL + 应用整包），串口 UART1 115200 8N1；
`BSP_PINMUX` 会随 `CONFIG_BOARD_G32S103_SK_SLT` 和 `CONFIG_DRIVER_GPIO` 自动选中，
由镜像在 `main()` 之前完成 BSP 中列出的 ADC 引脚复用（当前为 PC0/PC1）。

SADC 时钟默认不由示例配置（`IM_ADC_EXAMPLE_USE_CPM=0`），保持 SPL/BSP 留
下的状态，因此同一镜像可以直接跑在 FPGA 上。板测需要示例自己建立时钟时：

| 变量 | 默认 | 说明 |
| --- | --- | --- |
| `IM_ADC_EXAMPLE_USE_CPM` | `0` | `1`=启动示例前通过 CPM 选源、请求频率并打开 SADC CGU/门控 |
| `IM_ADC_EXAMPLE_SADC_CLK_HZ` | `24000000` | `USE_CPM=1` 时请求的 SADC 模块时钟 |
| `IM_ADC_EXAMPLE_SADC_CLK_PARENT` | `EXTAL` | `KEEP`/`EXTAL`/`SCLK_A`/`MPLL` |

开启后日志会先打印一行
`ADC MID example: sadc clk instance=... parent=... requested=... achieved=...`。

### 在自己的示例里调用

时钟代码已经独立成一对文件，方便参考或复用：

- `main/im_adc_example_cpm.h`：接口声明、参数说明和便捷宏；
- `main/im_adc_example_cpm.c`：选父源、请求频率、开 CGU/门控并打印实际值。

```c
#include "im_adc_example_cpm.h"

error_code_t ret = im_adc_example_cpm_clock_config(
    ADC0,               /* ADC0/ADC1，决定 SADC0/SADC1 的 CGU 和门控 */
    "ADC MID example",  /* 日志前缀 */
    1U,                 /* 0=保持父源 1=EXTAL 2=SCLK_A 3=MPLL */
    24000000U);         /* 期望的 SADC 模块时钟 */
if (ret != IM_OK) {
    return (int)ret;
}
```

或者用便捷宏，失败时直接从当前函数返回：

```c
IM_ADC_EXAMPLE_CPM_CLOCK_CONFIG_OR_RETURN(ADC0, "ADC MID example",
                                          1U, 24000000U);
```

只有 `IM_ADC_EXAMPLE_USE_CPM=1` 时 `im_adc_example_cpm.c` 才会被编入镜像；
设为 0 时头文件、调用点和实现都不参与编译。

若使用其他目标或版本，文件名以实际构建输出为准。

构建目录会缓存 `SDK_APP_DIR`。恢复默认 `main/core_v1/main.c` 前执行：

```sh
tools/imde/bin/imde -D SDK_APP_DIR= configure
tools/imde/bin/imde build
```
