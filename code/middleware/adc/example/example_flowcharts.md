# ADC MID Example Flowcharts

本文档用 Mermaid 流程图说明 ADC MID 示例的调用顺序、线程/ISR 分工和资源释放流程。对应源码位于当前目录的 `main/` 子目录。

## 1. 示例选择入口

`main.c` 通过两个宏选择 ADC 实例和示例类型。GPIO 模拟复用由所选镜像和 board pinmux 在 `main()` 前完成。

```mermaid
flowchart LR
    U[用户输入/可配置<br/>IM_ADC_EXAMPLE_INSTANCE<br/>IM_ADC_EXAMPLE_SELECTION] --> A[系统启动]
    A --> B[镜像/defconfig 完成 board pinmux]
    B --> C[进入 main]
    C --> D[读取实例和示例选择]
    D --> E{选择示例}
    E -->|Polling SINGLE/FINITE| F[调用 im_adc_example_polling_*_run]
    E -->|IRQ SINGLE/FINITE| G[调用 im_adc_example_irq_*_run]
    E -->|DMA SINGLE/FINITE| H[调用 im_adc_example_dma_*_run]
    E -->|DMA CONTINUOUS| I[调用 im_adc_example_dma_continuous_run]
    E -->|DMA CONTINUOUS STRESS| J[调用 im_adc_example_dma_continuous_stress_run]
    E -->|FUNCTIONAL TEST| K[调用 im_adc_example_functional_test_run]
```

用户需要选择 ADC 实例 `IM_ADC_INSTANCE_0/1`，以及一个与运行模式匹配的采集示例。
GPIO 模拟复用由镜像和 defconfig 完成，示例代码不再重复调用 `hal_gpio_init()`。

## 2. 公共对象生命周期

所有应用示例都遵循 `init -> request -> start/read -> result -> deinit`。只有初始化成功后，才需要保证退出路径调用 `im_adc_deinit()`。

`CONTINUOUS` 收到 `FRAME_READY` 后仍保持 `BUSY`，因为 DMA 会继续循环覆盖缓冲区；
只有应用在线程上下文调用 `im_adc_stop()` 后才回到 `READY`。

```mermaid
stateDiagram-v2
    [*] --> RESET
    RESET --> READY: im_adc_init() == IM_OK
    RESET --> RESET: im_adc_init() 失败，内部自动回滚
    READY --> BUSY: im_adc_start()/im_adc_read()
    BUSY --> READY: 成功完成，im_adc_finish(IM_OK)
    BUSY --> ERROR: 错误/超时，im_adc_finish(error)
    BUSY --> READY: 应用调用 im_adc_stop()
    ERROR --> READY: im_adc_stop() 成功
    READY --> RESET: im_adc_deinit()
    ERROR --> RESET: im_adc_deinit() 成功
    BUSY --> RESET: im_adc_deinit()，先 stop 再释放
```

职责区别：

- `im_adc_finish()`：MID 内部的一次采样请求终结操作，负责原子仲裁、停止 sequence、记录最终状态、发送事件、唤醒 waiter 和释放请求字段。
- `im_adc_stop()`：应用主动取消当前请求，BUSY 时发送 `IM_ADC_EVENT_STOPPED`，成功后对象仍为 READY。
- `im_adc_deinit()`：释放 HAL、IRQ、waiter 和 ADC 实例占用，成功后对象为 RESET。

## 3. Polling SINGLE

源码：[im_adc_example_polling_single.c](main/im_adc_example_polling_single.c)

Polling 模式由调用线程同步完成，`im_adc_read()` 返回时样本已经写入缓冲区，不需要额外等待。

```mermaid
sequenceDiagram
    participant U as 用户输入
    participant T as 调用线程
    participant M as ADC MID
    participant H as ADC HAL
    participant B as sample_buffer

    U->>T: 配置 instance、run_mode=Polling、mode=SINGLE<br/>channels、sample_buffer、capacity、timeout
    T->>M: im_adc_config_struct_init()
    T->>M: im_adc_request_struct_init()
    T->>M: im_adc_init()
    M->>H: hal_adc_handle_init()
    M->>H: hal_adc_init()
    H-->>M: READY
    T->>M: im_adc_read(SINGLE)
    M->>M: im_adc_start()
    M->>H: hal_adc_start()
    M->>H: hal_adc_poll_for_conversion()
    M->>H: hal_adc_data_get()
    H-->>M: 一帧数据
    M->>B: 写入 channel_count 个 12-bit 样本
    M-->>T: IM_OK
    T->>B: 输出/处理样本
    T->>M: im_adc_deinit()
```

## 4. Polling FINITE

源码：[im_adc_example_polling_finite.c](main/im_adc_example_polling_finite.c)

`sample_capacity` 必须是 `channel_count` 的整数倍。MID 在线程中重复执行一帧 Polling，直到缓冲区填满。

```mermaid
sequenceDiagram
    participant U as 用户输入
    participant T as 调用线程
    participant M as ADC MID
    participant H as ADC HAL
    participant B as sample_buffer

    U->>T: 配置 instance、run_mode=Polling、mode=FINITE<br/>channels、buffer、capacity=N×channel_count、timeout
    T->>M: im_adc_read(FINITE)
    M->>M: im_adc_start()
    M->>M: 选择 SEQ2
    loop 每帧，直到 sample_capacity 填满
        M->>H: hal_adc_start()
        M->>H: hal_adc_poll_for_conversion()
        M->>H: hal_adc_data_get()
        H-->>M: 当前帧数据
        M->>B: 写入下一帧 channel_count 个样本
    end
    M->>M: im_adc_finish(IM_OK)
    M-->>T: IM_OK，state = READY
    T->>B: 输出/处理完整有限采样缓冲区
    T->>M: im_adc_deinit()
```

## 5. IRQ SINGLE / FINITE

源码：

- [im_adc_example_irq_single.c](main/im_adc_example_irq_single.c)
- [im_adc_example_irq_finite.c](main/im_adc_example_irq_finite.c)

IRQ 模式中，调用线程负责启动和等待，ADC ISR 负责处理完成事件。FINITE 每帧完成后由 MID 重新启动下一帧，直到容量填满。

```mermaid
sequenceDiagram
    participant U as 用户输入
    participant T as 调用线程
    participant M as ADC MID
    participant I as ADC ISR
    participant H as ADC HAL
    participant W as waiter

    U->>T: 配置 instance、run_mode=IRQ、mode=SINGLE/FINITE<br/>channels、buffer、capacity、timeout、可选 callback
    T->>M: im_adc_start(SINGLE/FINITE)
    M->>M: im_adc_irq_open()
    M->>H: hal_adc_start_it()
    H-->>M: 启动成功
    M-->>T: IM_OK
    T->>M: im_adc_wait(timeout)
    M->>W: 阻塞等待
    loop SINGLE 一次；FINITE 重复直到容量填满
        H-->>I: SEQ 完成 IRQ
        I->>H: hal_adc_irq_handler()
        H->>M: completion callback
        M->>M: 读取数据/更新 sample_count
        alt FINITE 仍有剩余帧
            M->>M: 设置 irq_finite_restart_pending
            I->>H: 清理 IRQ 快照后重新 start_it
        else SINGLE 或 FINITE 已填满
            M->>M: im_adc_finish(IM_OK)
            M->>W: wakeup
        end
    end
    W-->>T: 返回最终状态
```

## 6. DMA SINGLE / FINITE

源码：

- [im_adc_example_dma_single.c](main/im_adc_example_dma_single.c)
- [im_adc_example_dma_finite.c](main/im_adc_example_dma_finite.c)

DMA SINGLE/FINITE 使用 SEQ2。ADC HAL 处理 `SEQ2_DMA_FIN` 时先维护 DMA 缓冲区
cache，再调用 MID 完成回调；MID 在 ISR 中解包并在完成后唤醒 `im_adc_wait()`。

```mermaid
sequenceDiagram
    participant U as 用户输入
    participant T as 调用线程
    participant M as ADC MID
    participant H as ADC HAL
    participant P as DMA controller
    participant B as caller buffer
    participant W as waiter

    U->>T: 配置 instance、run_mode=DMA、mode=SINGLE/FINITE<br/>channels、4-byte aligned buffer、capacity、timeout
    T->>M: im_adc_start(SINGLE/FINITE)
    M->>M: 选择 SEQ2
    M->>H: 配置 ADC 序列和 DMA descriptor
    M->>M: 打开 ADC IRQ（不注册 PDMA IRQ）
    M->>H: 启动 ADC + DMA
    M-->>T: IM_OK
    T->>M: im_adc_wait(timeout)
    M->>W: 阻塞等待
    loop SINGLE 一次；FINITE 重复直到容量填满
        H->>P: FIFO DMA request
        P->>H: DMA 完成当前帧
        H->>M: ADC HAL SEQ2_DMA_FIN callback
        M->>M: 读取 packed DMA words/缓冲区
        M->>B: 保留低 12-bit 并写入 uint32_t 输出项
        alt FINITE 仍有剩余帧
            M->>H: 停止并配置下一帧 DMA 偏移
            M->>H: 重新 start_it
        else SINGLE 或 FINITE 已填满
            M->>M: im_adc_finish(IM_OK)
            M->>W: wakeup waiter
        end
    end
    W-->>T: 返回最终状态
```

## 7. DMA CONTINUOUS

源码：[im_adc_example_dma_continuous.c](main/im_adc_example_dma_continuous.c)

连续模式固定使用 `SEQ1 + continuous + cyclic DMA`。DMA 目标是调用方提供的完整缓冲区。
`SEQ1_DMA_FIN` 只是 ADC FIFO/DMA 的进度通知，不代表调用方缓冲区已经完成一整圈；HAL
处理 DMA_FIN 时先维护 DMA 缓冲区 cache，再由 MID 读取 `SEQ1_DMA_RCNT`，用相邻计数器值的
差值累计已搬运字节。只有累计达到 `sample_capacity * sizeof(uint32_t)` 后，MID 才增加
`sample_count` 并发送一次 `FRAME_READY`。每次整缓冲区完成后状态仍为 `BUSY`，DMA 继续
下一周期，直到线程上下文调用 `im_adc_stop()`、`deinit()` 或发生运行期错误。

```mermaid
sequenceDiagram
    participant U as 用户输入
    participant T as 调用线程
    participant M as ADC MID
    participant A as ADC/SEQ1
    participant H as ADC HAL/ADC ISR
    participant D as cyclic DMA
    participant B as caller buffer
    participant C as FRAME_READY callback

    U->>T: 配置 DMA+CONTINUOUS、channels、4-byte buffer、capacity=N×channel_count、callback
    T->>M: im_adc_init()
    T->>M: im_adc_start(CONTINUOUS)
    M->>H: 配置 SEQ1 continuous + cyclic DMA，目标=B，长度=capacity×sizeof(uint32_t)
    M->>M: 读取 SEQ1_DMA_RCNT 建立进度基线
    M->>M: 暂时关闭 ADC IRQ 入口（不接管 PDMA IRQ）
    M->>H: hal_adc_start_it()
    M->>M: 启用 ADC IRQ 入口
    M-->>T: IM_OK，state=BUSY
    A->>D: FIFO DMA requests
    D->>B: 循环覆盖 caller buffer
    H->>H: 发现 SEQ1_DMA_FIN，清除事件并 invalidate caller buffer cache
    H-->>M: 调用 MID DMA_FIN 回调（单次 FIFO/DMA 进度通知）
    M->>M: 读取 SEQ1_DMA_RCNT，计算本次字节增量
    alt 累计进度未达到整缓冲区
        M->>M: 保存未完成的字节进度并返回
    else 累计进度达到一个或多个整缓冲区
        loop 每个已完成的整缓冲区
            M->>M: sample_count += sample_capacity（饱和）
            M-->>C: FRAME_READY(info snapshot)
            C-->>T: 投递消息/置位标志（不阻塞、不调用 MID API）
        end
    end
    D->>B: 继续下一周期，状态保持 BUSY
    T->>M: 在线程上下文 im_adc_stop()
    M->>H: 停止 SEQ1/cyclic DMA
    M-->>T: READY；读取停止时缓冲区内容（不保证是此前 FRAME_READY 时刻的历史副本）
    T->>M: im_adc_deinit()
```

回调运行在 ISR 约束下：不阻塞、不 sleep、不等待锁、不做大块解码或重日志，也不调用 `start/read/wait/stop/deinit`。`FRAME_READY` 与下一周期 DMA 可能紧邻，应用若不能及时消费，应在回调中投递复制任务或停止采样；缓冲区在 `im_adc_stop()` 返回前仍可能被覆盖。

启动时先记录 DMA 读计数基线，再让 HAL 在 ADC IRQ 入口暂时关闭的情况下启动。
HAL 返回后重新启用 ADC IRQ；此时挂起的中断可能立即执行，因此应用回调也可能发生在
`im_adc_start()` 返回之前。图中启动与事件部分按功能分段展示，不表示回调一定晚于返回。

当前示例使用 256 个样本、两个通道。首个完整缓冲区完成后，`FRAME_READY` 的
`sample_count` 应为 256；线程随后调用 `im_adc_stop()`，输出停止瞬间缓冲区中仍保留的
内容。该输出用于检查当前循环缓冲区的数据，不等价于回调触发时刻的历史帧；需要保留
数据时，应用可在回调中投递复制任务并在线程中及时复制，但仍需保证复制期间数据未被
覆盖。停止时如果 DMA 已进入下一圈，缓冲区也可能混合相邻两圈的数据；`stop()` 本身
不保证保留某个历史时刻的完整帧。

连续模式不接管 PDMA IRQ；`SEQ1_DMA_RCNT` 是 MID 用来计算 DMA 字节进度的 HAL 读数。实现依赖
32 位计数器差值的自然回绕，因此两次 ADC 进度通知之间不能跨越完整的 32 位计数范围。
如果一次通知间隔跨过多个完整缓冲区，MID 会为每个已完成缓冲区发送一个 `FRAME_READY`，但
循环缓冲区此时可能已经被后续 DMA 覆盖，应用只能消费停止前仍保留的最新内容。

## 8. DMA CONTINUOUS 压测

源码：[im_adc_example_dma_continuous_stress.c](main/im_adc_example_dma_continuous_stress.c)

压测版本只启动一次连续 DMA，默认无限运行。回调只更新原子计数和错误快照，线程每 1 ms 做轻量监控。

```mermaid
flowchart LR
    subgraph INPUT[用户输入/可配置]
        I1[instance: ADC0/ADC1]
        I2["channels[] 和 channel_count"]
        I3[4 字节对齐 sample_buffer_out]
        I4[sample_capacity = N × channel_count]
        I5[report_interval_ms]
        I6[no_frame_timeout_ms]
        I7[max_runtime_ms<br/>0 = 无限运行]
    end
    subgraph T[调用线程]
        A[im_adc_init]
        B{init 成功?}
        C[准备连续 DMA request]
        D[im_adc_start]
        E{start 成功?}
        F[记录 start 错误]
        G[进入长期监控循环]
        H[os_msleep 1 ms]
        TREAD[读取 frame_count/error_flags/state]
        J{出现运行期错误?}
        K[记录错误并退出循环]
        L{state 仍为 BUSY?}
        M[记录状态异常并退出循环]
        N{超过无帧超时?}
        O[记录无 FRAME_READY 并退出]
        P{到统计周期?}
        Q[输出 uptime/frames/samples]
        R[检查最终缓冲区 12-bit 范围]
        S[im_adc_stop]
        V[im_adc_deinit]
        Z[结束]
    end
    I1 --> A
    I2 --> A
    I3 --> A
    I4 --> A
    I5 --> P
    I6 --> N
    I7 --> G
    A --> B
    B -->|否| Z
    B -->|是| C --> D --> E
    E -->|否| F --> V
    E -->|是| G --> H --> TREAD --> J
    J -->|是| K --> S
    J -->|否| L
    L -->|否| M --> S
    L -->|是| N
    N -->|是| O --> S
    N -->|否| P
    P -->|是| Q --> G
    P -->|否| G
    S --> R --> V --> Z
```

正常通宵运行时，应观察：

- `state=2`，即 `IM_ADC_STATE_BUSY`。
- `frames` 持续推进，`samples` 持续递增直至饱和。
- `errors=0x00000000`，且没有 `no FRAME_READY`、`unexpected state` 或 `runtime error`。
- `callback_samples` 是最近一次 `FRAME_READY` 的样本计数快照；在 `frames` 尚未回绕且取数一致时，它等于 `min(frames * sample_capacity, UINT32_MAX)`（乘法按宽整数计算）。它与实时 `samples` 的少量差异可能来自分别取数的并发时序，不能仅据此判定丢样。

`sample_count` 表示本次 `start` 起已交付的有效样本数，连续模式累计到
`UINT32_MAX` 后饱和，不再回绕；因此长时间压测中 `samples` 可能保持在
`UINT32_MAX`，而 `FRAME_READY` 仍会继续产生。压测示例自己的 `frames` 计数是
`uint32_t` 统计值，极长运行后可能自然回绕，不能替代 MID 的饱和 `sample_count`。

## 9. 线程与 ISR 分工总览

```mermaid
flowchart LR
    U[用户输入<br/>instance/run_mode/mode<br/>channels/buffer/capacity/timeout] --> T[应用线程]
    T -->|init/start/read/wait/stop/deinit| M[ADC MID]
    M --> H[ADC HAL]
    H --> A[ADC registers]
    H --> P[DMA controller]
    A -->|IRQ: completion/error/AWD/DMA_FIN| I[ADC ISR]
    I --> M
    M -->|轻量事件快照| C[应用 callback]
    C -->|投递消息/置位标志| T
```

核心原则是：硬件上下文只做必要的状态推进和快照保存，线程上下文负责等待、停止、复制缓冲区、输出日志和错误处理。
