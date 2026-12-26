# CAN Middleware 示例

[English](README.en.md) | 中文
本目录中的示例程序演示一次完整的 Classic CAN 传输：

```text
CAN0 TX  ->  CAN 总线与外部收发器  ->  CAN1 RX
```

两个控制器均使用 `IM_CAN_TRANSFER_IRQ` 模式。应用通过公开的同步接口
`im_can_transfer()` 和 `im_can_receive()` 完成收发，实际的 TX 完成处理和 RX
队列处理由 CAN 外设中断及 SoC IRQ handler 执行。示例以 1 Mbps 发送一个标准
8-byte 数据帧，由 CAN1 接收并校验标识符和 payload，最后反初始化两个控制器。

本文档说明可选的 CAN middleware 软件包。HAL 和 LL 接口说明见
`docs/sdk/api/can/hal.html`。

## 硬件要求

运行本示例需要满足以下条件：

- 所选板级配置已复用两组 CAN 控制器引脚；
- 每个 CAN 控制器均连接一个 CAN 收发器，或板上具备等效的 CAN 物理层电路；
- CAN0 与 CAN1 连接到同一条 CAN 总线，并正确连接 `CAN_H`、`CAN_L` 和共地；
- 总线两个物理端点均具有正确的 120-ohm 终端电阻；
- 板级 pinmux 未将 CAN 引脚分配给其他功能。

运行前应确认所选板卡、pinmux 和收发器接线正确。如果控制器没有正常工作的对端
或 ACK 路径，通常会报告总线错误，并最终可能进入 bus-off 状态。

## 编译与运行

在 SDK 工程根目录执行：

```sh
tools/imde/bin/imde use-defconfig code/middleware/can/example/g32s10_can_example_defconfig
tools/imde/bin/imde menuconfig
tools/imde/bin/imde -D SDK_APP_DIR=code/middleware/can/example configure
tools/imde/bin/imde build
```

示例 defconfig 会使能 `CONFIG_DRIVER_CAN` 和 `CONFIG_MIDDLEWARE_CAN`，但板级配置
仍由 `menuconfig` 选择。请根据待测硬件选择匹配的板级配置。

`SDK_APP_DIR` 会选择 `example/main/main.c`，替代默认的
`main/core_v1/main.c`；板级启动代码仍使用 `main/core_v1/init.c`。

如需恢复默认应用，清除缓存的应用目录后重新配置并编译：

```sh
tools/imde/bin/imde -D SDK_APP_DIR= configure
tools/imde/bin/imde build
```

## 软件包目录

```text
code/middleware/can/
├── CMakeLists.txt
├── Kconfig
├── include/im_can.h
├── src/im_can.c
├── src/im_can_dma.c
├── src/im_can_dma.h
├── src/im_can_protocol.c
├── src/im_can_protocol.h
└── example/
    ├── CMakeLists.txt
    ├── README.md
    ├── g32s10_can_example_defconfig
    └── main/
        ├── CMakeLists.txt
        └── main.c
```

`CONFIG_MIDDLEWARE_CAN` 依赖 `DRIVER_CAN`、`OS_API` 和 `DRIVER_IRQ`，并要求关闭
`IRQ_SIMPLE_DISPATCH`。该选项会自动选择 `MIDDLEWARE_DMA`；DMA middleware 再选择
底层 `DRIVER_DMA`。因此同一套 CAN middleware 可以同时提供 polling、IRQ 和 DMA
三种传输模式。

## 公开接口

公开接口声明在 `include/im_can.h` 中。

### 配置与生命周期

```c
im_can_config_struct_init();
im_can_clock_plan_get();
im_can_frame_struct_init();
im_can_filter_struct_init();
im_can_init();
im_can_deinit();
im_can_recover();
im_can_filter_config();
```

`im_can_clock_plan_get()` 可在初始化前单独查询指定 CANCLK 对应的父时钟、父时钟
频率、CANCLK 和 1..256 的 CAN 模块时钟分频比。该查询只读取时钟树，不修改任何
寄存器；`im_can_init()` 在 `use_clock_plan = true` 时仍会独立完成实际时钟规划。

### 收发与状态查询

```c
im_can_transfer();
im_can_receive();
im_can_get_state();
im_can_get_last_status();
im_can_get_rx_drop_count();
im_can_get_error_flags();
im_can_clear_error_flags();
im_can_get_stats();
```

当前公开接口不提供 `im_can_start()` 或 `im_can_wait_tx()`。
`im_can_transfer()` 负责一次完整的 TX 操作：校验并准备帧、启动所选传输后端、
在需要时等待完成，并返回最终结果。

## 最小配置

示例对每个控制器使用如下配置方式：

```c
im_can_config_t config;

im_can_config_struct_init(&config);
config.hal_config.instance = CAN0;
config.hal_config.module_clock_hz = 24000000U;
config.hal_config.fd_enable = false;
config.nominal_bitrate = 1000000U;
config.tx_mode = IM_CAN_TRANSFER_IRQ;
config.rx_mode = IM_CAN_TRANSFER_IRQ;
config.irq_name = "can0_example";
config.rx_queue = rx_queue;
config.rx_queue_count = RX_QUEUE_COUNT;

ret = im_can_init(&can, &config);
```

middleware 根据 `CAN0` 或 `CAN1` 自动确定 SoC IRQ；`irq_name` 仅作为调试和
IRQ 注册名称，不能用于选择其他 IRQ。IRQ RX 模式要求调用方提供 `rx_queue`，且
`rx_queue_count` 必须非零。队列存储空间在 `im_can_deinit()` 返回前必须始终有效。

当 `use_timing_table = true` 时，middleware 根据请求值或实际生效的
`hal_config.module_clock_hz` 查找 `nominal_bitrate`，CAN FD 模式还会查找
`data_bitrate`。设置 `use_timing_table = false` 后，调用方需要直接提供原始的
`hal_config.timing` 字段。时序表中不存在指定组合时，middleware 返回
`IM_ERR_UNSUPPORTED`。

当 `use_clock_plan = true`（真实硬件构建中 `im_can_config_struct_init()` 的
默认值；`CONFIG_CPM_ENABLE_STUB=y` 的 FPGA 构建里默认是 `false`，因为读不到
时钟树）时，
middleware 会先为 `hal_config.module_clock_hz` 选择 CAN 模块时钟的父时钟和
分频比，之后才查时序表。该模式会覆盖调用方已设置的
`hal_config.module_clock_parent`。候选父时钟按顺序精确匹配，第一个成功即采用：

1. EXCLK：`CANCLK <= EXCLK` 且 `EXCLK % CANCLK == 0`，分频比在 1..256；
2. 否则 MPLL 用同样的规则；
3. 否则 SCLK_A 用同样的规则，但 SCLK_A 只是 EXCLK 的副本时跳过。

三种父时钟都无法整除时返回 `IM_ERR_UNSUPPORTED`，不会就近降频；CPM 时钟树
读不回来（例如显式打开 stub 构建里的 `use_clock_plan`）时返回
`IM_ERR_NOT_READY`。
middleware 只写 CAN0CS/CAN0CDR，绝不会去改 APLL/MPLL 本身。设置
`use_clock_plan = false` 时使用调用方给的 `hal_config.module_clock_parent`，
由 HAL 按“不超过请求值”的方式取分频，此时 `hal_handle.module_clock_hz`
才是真实的 CANCLK。

### 使用指定父时钟

如需由调用方指定 CAN 模块时钟的父时钟，并采用 HAL 的就近分频，应在
`im_can_config_struct_init()` 后设置 `use_clock_plan = false`：

```c
im_can_config_struct_init(&config);
config.hal_config.module_clock_parent = HAL_CPM_ID_CLK_EXTAL;
config.hal_config.module_clock_hz = 24000000U;
config.use_clock_plan = false;
```

设置为 `true` 时，middleware 自动选择父时钟并覆盖
`hal_config.module_clock_parent`，同时要求 CANCLK 能被父时钟精确整除；无法
精确生成时 `im_can_init()` 返回 `IM_ERR_UNSUPPORTED`。本仓库 example 请求的
24 MHz 与 `EXTAL_CLOCK_HZ` 相同，可由 EXCLK 精确分频。

常用时序表覆盖范围如下：

| CAN 模块时钟 | Classic 仲裁域速率 | FD 数据域速率 |
| --- | --- | --- |
| 8 MHz | 50k, 100k, 125k, 250k, 500k, 1M | 50k, 100k, 125k, 250k, 500k, 1M |
| 12 MHz | 100k, 125k, 250k, 500k, 1M | 100k, 125k, 250k, 500k, 1M |
| 16 MHz | 500k, 1M | 500k, 1M |
| 24 MHz | 125k, 250k, 500k, 1M | 125k, 250k, 500k, 1M, 4M |
| 50 MHz | 500k, 1M | 500k, 1M, 2M, 5M |
| 80 MHz | 500k, 1M | 500k, 1M, 2M, 4M, 5M, 8M |
| 100 MHz | 500k, 1M | 500k, 1M, 2M, 4M, 5M, 10M |
| 125 MHz | 500k, 1M | 500k, 1M, 5M, 12.5M |

Classic CAN 会忽略 `data_bitrate`。CAN FD 要求仲裁域和数据域速率均能在当前
有效模块时钟对应的时序表中找到。

## 帧与 DLC 规则

发送时，`im_can_frame_t.len` 表示应用提供的 payload 长度；接收时表示解码后的
总线帧长度。对于数据帧，TX DLC 由 `len` 自动计算，调用方设置的 `dlc` 不会覆盖
该结果；RX 的 `dlc` 会记录实际收到的 DLC 编码。

标准映射（canonical）的线上 payload 长度如下：

| 帧类型 | 合法 payload 长度 |
| --- | --- |
| Classic 数据帧 | `0..8` |
| CAN FD 数据帧 | `0..8`, `12`, `16`, `20`, `24`, `32`, `48`, `64` |
| Classic 远程发送帧 | `len = 0`, `dlc = 0..8` |

对于 CAN FD 数据帧，middleware 还接受 0 到 64 byte 范围内的非标准映射长度，
并将其补零到下一个合法线上长度。例如，请求发送 9 byte 时，实际会按 12-byte
CAN FD 帧发送，接收端得到的 `len` 为 12。Classic CAN 帧最多携带 8 byte 数据。

在访问控制器前，middleware 会校验标识符范围、远程帧规则、FD/BRS 组合、
payload 长度以及当前配置是否支持 CAN FD。

## 传输模式

每个控制器可分别设置 `tx_mode` 和 `rx_mode`：

| 模式 | TX 路径 | RX 路径 | 应用额外提供的存储空间 |
| --- | --- | --- | --- |
| `IM_CAN_TRANSFER_POLLING` | 写入并请求发送，轮询状态 | 轮询状态并读取硬件帧镜像 | 无 |
| `IM_CAN_TRANSFER_IRQ` | 写入并请求发送，等待 TX IRQ | ISR 将帧读入 `rx_queue` | `im_can_frame_t` 队列 |
| `IM_CAN_TRANSFER_DMA` | memory DMA 搬运原始帧镜像，然后请求 CAN 发送 | cyclic DMA 填充 byte ring | 对齐的 RX DMA buffer |

示例的两个控制器均使用 IRQ 模式，但公开调用仍为同步接口：

```c
ret = im_can_transfer(&can0, &tx_frame, 1000U);
ret = im_can_receive(&can1, &rx_frame, 1000U);
```

IRQ 和 DMA TX 模式下，调用会启动硬件操作并等待 middleware completion waiter；
TX-complete IRQ 完成该操作并唤醒 waiter。一个 `im_can_t` 同一时间只允许存在一个
活动 TX；其他并发发送者会收到 `IM_ERR_BUSY`。

`timeout_ms` 属于当前公开的发送或接收调用。使用 `IM_TIMEOUT_NO_WAIT_MS` 可只检查
一次而不等待，使用 `IM_TIMEOUT_FOREVER_MS` 可无限期等待。有限超时到期或 no-wait
未命中时，middleware 会先终止活动 TX，再向调用方返回。

## IRQ RX 队列

当 `rx_mode` 为 `IM_CAN_TRANSFER_IRQ` 时，middleware 的 CAN ISR 会：

1. 读取 HAL 原始 RX 帧镜像；
2. 将其解码为 `im_can_frame_t`；
3. 释放硬件 RX buffer；
4. 将帧写入调用方提供的环形队列；
5. 唤醒正在等待的 `im_can_receive()`，并产生 `IM_CAN_EVENT_RX_READY` 事件。

队列已满时，最早且尚未读取的帧会被丢弃，`rx_drop_count` 和 overflow 统计值会
递增，同时产生 `IM_CAN_EVENT_RX_OVERFLOW`。按照一个 TX 调用者和一个 RX 消费者的
使用模型，队列控制操作和收发调用需要由应用在外部完成串行化。

## DMA RX 环形缓冲区

DMA RX 的要求如下：

- `rx_dma_buffer` 按 `IM_CAN_RX_DMA_BUFFER_ALIGN` 对齐；
- `rx_dma_buffer_size` 不小于 `IM_CAN_RX_DMA_MIN_BUFFER_SIZE`；
- buffer 大小为 `IM_CAN_RX_DMA_FRAME_BUDGET_SIZE` 的整数倍；
- 对应存储空间在 `im_can_deinit()` 返回前始终有效。

每个 CAN DMAI 表示一个完整接收帧已经可用。单个 cyclic descriptor 使用
`rx_dma_buffer_size / IM_CAN_RX_DMA_FRAME_BUDGET_SIZE` 作为每轮帧数；达到该帧数后，
硬件与 middleware 都回到 buffer 起始位置。每帧预留 128 byte，能够覆盖最大
72-byte CAN FD DMA 帧镜像，并避免不同长度的帧跨越 buffer 末尾。

如果 DMA 或 CAN RX release 失败，middleware 会唤醒等待中的接收者，递增
`stats.dma_errors`，产生 `IM_CAN_EVENT_ERROR`，并使接收接口返回 `IM_ERR_IO`。

未读帧数超过一个 descriptor cycle 时，middleware 会递增 `rx_drop_count` 和
`stats.dma_overflows`，产生 `IM_CAN_EVENT_RX_OVERFLOW`，并使等待中的接收者返回
一次 `IM_ERR_IO`。

TX DMA 不要求应用提供 TX DMA buffer。CAN middleware 会把帧编码到内部对齐的原始
帧镜像，并通过 `im_dma` 的普通 memory-DMA request 将该镜像搬运到 HAL TX 寄存器
窗口。CAN HAL 本身不申请或管理 DMA 通道。

## 错误与恢复

middleware 对外提供以下状态：

```c
IM_CAN_STATE_RESET
IM_CAN_STATE_READY
IM_CAN_STATE_BUSY
IM_CAN_STATE_ERROR
IM_CAN_STATE_TIMEOUT
IM_CAN_STATE_BUS_OFF
```

HAL 错误表示硬件观测结果；middleware 会记录 sticky 错误历史、更新统计值、
产生事件，并执行如下策略：

| 条件 | Middleware 行为 |
| --- | --- |
| 仲裁丢失 | 计数并产生 `IM_CAN_EVENT_ARBITRATION_LOST`；活动 TX 仍遵循控制器重试策略 |
| 错误警告 | 计数并产生 `IM_CAN_EVENT_ERROR_WARNING` |
| 错误被动 | 计数并产生 `IM_CAN_EVENT_ERROR_PASSIVE` |
| 总线错误 | 计数并产生 `IM_CAN_EVENT_BUS_ERROR` |
| RX overrun | 记为 RX overflow/drop，并产生 `IM_CAN_EVENT_RX_OVERFLOW` |
| Bus-off | 进入 `IM_CAN_STATE_BUS_OFF`、唤醒 waiter、终止活动 TX，并产生 `IM_CAN_EVENT_BUS_OFF` |

使用 `im_can_get_error_flags()` 获取 middleware sticky 错误历史，使用
`im_can_clear_error_flags()` 清除指定 bit，使用 `im_can_get_stats()` 获取详细统计值。

如果 `hal_config.auto_recovery` 已使能，后续发送或接收入口可以检测到硬件已经退出
bus-off，并将 middleware 恢复为 `READY`，同时递增恢复统计并产生
`IM_CAN_EVENT_RECOVERED`。如果关闭自动恢复，可在设备处于 `ERROR`、`TIMEOUT` 或
`BUS_OFF` 且当前不忙时调用 `im_can_recover()`。恢复过程会暂时关闭控制器和中断源、
复位硬件错误状态、重新启动已配置的 RX DMA、恢复中断 mask，并重新使能控制器。

## Callback 与并发规则

可选的 `im_can_callback_t` 可能在中断上下文或调用方上下文中执行：

- IRQ/DMA RX-ready、TX-done、CAN 错误和 DMA overflow 通常在 ISR 上下文执行；
- polling 完成/超时，以及显式恢复或状态同步恢复，可能在调用方上下文执行。

callback 必须简短且非阻塞，不能调用阻塞式 CAN 接口。建议只记录事件或唤醒工作任务。

每个 `im_can_t` 的预期使用模型为一个 TX 调用者和一个 RX 消费者。TX 启动路径会
阻止并发启动；filter 重配置、恢复和反初始化操作必须由应用与收发操作进行外部串行化。

## 验证与压力测试

`main/main.c` 中的最小应用用于第一阶段硬件冒烟测试，覆盖：

- 控制器初始化和反初始化；
- 1 Mbps Classic CAN 时序表查找；
- CAN0 IRQ TX 完成；
- CAN1 IRQ RX 队列接收；
- 精确标识符过滤；
- 接收帧标志、长度和 payload 校验。

更完整的发布示例 `code/examples/hal/can_hal_stress_example.c` 使用 CAN middleware
执行双向连续传输，并覆盖：

- CAN0 到 CAN1、CAN1 到 CAN0 两个方向；
- polling、IRQ，以及由示例宏控制是否启用的 DMA 模式；
- Classic CAN 8-byte 帧；
- canonical CAN FD 8、12、16 和 64-byte 帧；
- middleware 时序表和调用方显式提供的原始时序；
- 精确标准 ID filter，以及标识符、长度、帧标志和 payload 校验。

该示例要求两个控制器通过正常工作的 CAN 物理总线互连，并具有可用的 ACK 路径。
