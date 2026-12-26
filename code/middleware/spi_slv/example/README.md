# SPI_SLV 中间件示例

[English](README.en.md) | 中文
本示例在同一颗芯片上使用 SPI1 作为主机、SPI_SLV1 作为从机，完成一次
64 帧、8 bit、IRQ 全双工传输。主机和从机使用不同的数据模式，传输结束后
分别校验两个方向的接收数据。

示例重点是演示 SPI_SLV 中间件的正确调用顺序：

1. 初始化并布防 SPI_SLV1；
2. 由 SPI1 拉低 CS 并提供 SCLK；
3. 等待 SPI_SLV1 完成；
4. 分别校验主机和从机的接收缓冲区。

## 目录结构

```text
example/
├── CMakeLists.txt
├── README.md
├── spi_slv_example_defconfig
└── main/
    ├── CMakeLists.txt
    └── main.c
```

`main/main.c` 是应用入口。构建时必须将 `SDK_APP_DIR` 指向本目录
`code/middleware/spi_slv/example`，不能指向中间件根目录
`code/middleware/spi_slv`。

## 测试环境

当前 defconfig 配置为：

| 项目 | 配置 |
| --- | --- |
| 板卡 | `G32S107_SK_FULL_8910` |
| 控制台 | UART0，115200 8N1 |
| 主机 | SPI1，`IRQ_SSI1` |
| 从机 | SPI_SLV1，`IRQ_SSLV1` |
| SCLK | 100 kHz |
| 帧格式 | 8 bit，CPOL=0，CPHA=0，MSB first |
| 传输长度 | 64 帧，全双工 |
| 传输模式 | 主机 IRQ，从机 IRQ |
| 主机片选 | PC01 软件片选，低有效 |

如果使用其他板卡，需要同时选择对应的板卡配置，并确认
[main.c](main/main.c) 中的实例、IRQ 和引脚宏与板级 pinmux 一致。

### 接线

先检查板级配置里是否将下述引脚配置成对应功能。

必须连接以下四根信号线：

| SPI1 主机 | 方向 | SPI_SLV1 从机 |
| --- | --- | --- |
| CLK PC00 | → | CLK PC04 |
| CS PC01 | → | CS PC05 |
| MOSI PC02 | → | DR PC07 |
| MISO PC03 | ← | DT PC06 |

板级启动流程通过 `bsp_pinmux_init()` 配置 PC00～PC07。中间件不负责
pinmux，也不会申请或释放这些引脚。

SPI1 的 PC01 在传输前会从 SPI 功能切换为 GPIO 输出，由示例控制片选。
从机在 CS 有效前已经完成布防，因此不会漏掉主机发送的开始时钟。

## 构建

在 SDK 工程根目录执行：

```sh
tools/imde/bin/imde use-defconfig \
  code/middleware/spi_slv/example/spi_slv_example_defconfig

tools/imde/bin/imde --no-preset -B build/spi_slv_example \
  -D SDK_APP_DIR=code/middleware/spi_slv/example \
  configure --fresh

tools/imde/bin/imde --no-preset -B build/spi_slv_example \
  build --no-configure
```

固件位于 `build/spi_slv_example/artifacts/`，使用板卡现有的下载流程烧录。
打开 UART0，波特率设置为 115200。

`SDK_APP_DIR` 只替换应用入口。平台启动仍然使用
`main/core_v1/init.c`，包括中断、时钟、控制台和板级 pinmux 初始化。

## 运行结果

正常运行时，日志顺序如下：

```text
SPI_SLV MID example: begin
SPI_SLV MID example: SPI_SLV1 armed, waiting for SPI1 clock
SPI_SLV MID example: transfer done
SPI_SLV MID example: SPI1 RX from SPI_SLV1 TX verify ok
SPI_SLV MID example: SPI_SLV1 RX from SPI1 TX verify ok
SPI_SLV MID example: done
```

判定标准：

- 出现 `armed`，说明从机已经完成布防。
- 出现 `transfer done`，说明 SPI_SLV1 已完成 64 帧传输。
- 两行 `verify ok` 说明两个方向的数据都正确。
- 最后出现 `done`，说明资源释放和整体流程正常结束。

## 示例流程

[main.c](main/main.c) 的主要流程如下：

1. 填充主机 TX 和从机 TX 的测试数据。
2. 初始化 SPI1 中间件，并配置 PC01 软件片选。
3. 初始化 SPI_SLV1 中间件，调用 `im_spi_slv_start()` 布防全双工传输。
4. 启动 SPI1 IRQ 传输，由主机提供 CS 和 SCLK。
5. 主机传输结束后调用 `im_spi_slv_wait()` 等待从机完成。
6. 校验 `SPI1 RX == SPI_SLV1 TX`。
7. 校验 `SPI_SLV1 RX == SPI1 TX`。
8. 关闭主机、从机和片选资源。

`main.c` 中标注为 `MASTER SUPPORT` 的部分只是片上联调辅助代码。
如果 SPI_SLV 连接的是外部主机，可以删除这部分，由外部主机完成 CS 和
SCLK 时序。

## SPI_SLV 中间件接口

本节整理 `im_spi_slv.h` 中示例使用到的中间件接口。寄存器、HAL 和 LL
接口请参阅
[SPI_SLV HAL/LL 接口文档](../../../../docs/sdk/api/spi-slv/hal.html)。

### 功能边界

SPI_SLV 是从设备，不能产生 SCLK。`im_spi_slv_start()` 和
`im_spi_slv_listen_start()` 只配置并使能从机，真正的数据移位由主机提供
CS 和 SCLK 后发生。

中间件负责：

- Polling、IRQ 和 DMA 数据通路；
- FIFO 数据搬运、TX 预填充和接收计数；
- IRQ/DMA 资源申请和释放；
- 传输状态、进度、超时和用户事件。

中间件不负责板级 pinmux、主机片选时序和主机启动。

### 启用与包含

本示例同时使用 SPI 主机和 SPI_SLV 中间件，需要：

```text
CONFIG_DRIVER_SPI=y
CONFIG_MIDDLEWARE_SPI=y
CONFIG_DRIVER_SPI_SLV=y
CONFIG_MIDDLEWARE_SPI_SLV=y
```

`CONFIG_MIDDLEWARE_SPI_SLV` 依赖 OS waiter 和完整 IRQ dispatcher，并自动
选择 `CONFIG_MIDDLEWARE_DMA`。

```c
#include "im_spi_slv.h"
```

完整类型和函数声明见
[im_spi_slv.h](../include/im_spi_slv.h)。

### 配置与生命周期

先初始化默认配置，再覆盖实例、传输模式和 IRQ：

```c
im_spi_slv_config_t config;

im_spi_slv_config_struct_init(&config);
config.instance = IM_SPI_SLV_INSTANCE_1;
config.transfer_mode = IM_SPI_SLV_TRANSFER_IRQ;
config.irq_id = IRQ_SSLV1;
config.callback = app_spi_slv_callback;
```

主要配置字段：

| 字段 | 说明 |
| --- | --- |
| `instance` | 逻辑实例，使用 `IM_SPI_SLV_INSTANCE_0` 或 `IM_SPI_SLV_INSTANCE_1` |
| `hal_config` | CPOL、CPHA、通道、位宽、端序和 FIFO 阈值 |
| `transfer_mode` | Polling、IRQ 或 DMA |
| `timeout_ms` | 等待接口超时，参数为 0 时使用该值 |
| `irq_id` | IRQ 模式使用的中断号 |
| `irq_name` | IRQ 注册名，NULL 时使用默认名称 |
| `manage_dma_cache` | DMA 模式下由中间件维护 cache，默认开启 |
| `callback` | 传输事件回调；Listen 模式必须提供 |
| `user_data` | 原样传给 callback 的用户上下文 |

默认值包括 Polling 模式、1000 ms 超时、IRQ 阈值 31 和自动 cache
维护。模式在 `im_spi_slv_init()` 时确定，切换模式需要先 deinit。

`im_spi_slv_deinit()` 会停止活动数据通路并释放 IRQ、DMA 和 HAL 资源。
如果需要通知上层当前传输被主动终止，应先调用 `im_spi_slv_abort()`。

### 传输模式

| 模式 | FIFO 推进方式 | 完成方式 |
| --- | --- | --- |
| `IM_SPI_SLV_TRANSFER_POLLING` | 调用线程轮询并搬运 FIFO | `im_spi_slv_wait()` |
| `IM_SPI_SLV_TRANSFER_IRQ` | SPI_SLV IRQ 搬运 FIFO | SPI_SLV IRQ |
| `IM_SPI_SLV_TRANSFER_DMA` | DMA 搬运 TX/RX 数据 | DMA 完成中断 |

IRQ 模式在 init 时注册 IRQ。DMA 通道在第一次 DMA 传输时按需申请。

### 传输对象

```c
typedef struct {
    const void *tx_buffer;
    void *rx_buffer;
    size_t frame_count;
} im_spi_slv_transfer_t;
```

方向由缓冲区是否为 `NULL` 决定：

| TX buffer | RX buffer | 方向 |
| --- | --- | --- |
| 非 NULL | NULL | TX-only |
| NULL | 非 NULL | RX-only |
| 非 NULL | 非 NULL | 全双工 |
| NULL | NULL | 非法参数 |

`frame_count` 表示帧数，不是字节数。每帧在内存中的大小如下：

| 位宽 | 每帧字节数 |
| --- | --- |
| 4～8 bit | 1 byte |
| 9～16 bit | 2 bytes |
| 17～32 bit | 4 bytes |

传输完成、失败或超时前，缓冲区必须保持有效。DMA 模式下每个非 NULL
缓冲区需要按 `IM_SPI_SLV_DMA_BUFFER_ALIGN` 对齐。中间件会在
`manage_dma_cache=true` 时处理 TX clean 和 RX clean/invalidate。

### 固定长度传输

典型顺序：

```c
im_spi_slv_transfer_t transfer = {
    .tx_buffer = slave_tx,
    .rx_buffer = slave_rx,
    .frame_count = 64U,
};

ret = im_spi_slv_start(&slave, &transfer);
if (ret == IM_OK) {
    /* SPI1 此时提供 CS 和 SCLK。 */
    ret = master_transfer();
}
if (ret == IM_OK) {
    ret = im_spi_slv_wait(&slave, 1000U);
}
```

`im_spi_slv_start()` 完成以下操作后立即返回：

1. 校验状态、方向、帧数和 DMA 对齐；
2. reset SPI_SLV，并在使能前配置 RXN/TXN；
3. 使能 RX/TX 数据通路；
4. 预填充 TX FIFO；
5. IRQ 模式配置传输中断；DMA 模式启动 RX DMA，再启动剩余 TX DMA。

`im_spi_slv_wait()` 等待固定长度传输结束。`timeout_ms=0` 时使用
`config.timeout_ms`。超时后停止硬件并返回 `IM_ERR_TIMEOUT`。

`im_spi_slv_transfer()` 是阻塞便利接口，等价于 `start + wait`。当同一
线程还需要启动本机 SPI 主机时，不应使用该接口，否则主机无法及时产生
SCLK。

### 持续接收

Listen 模式只支持 IRQ，并用于未知长度或长期等待主机数据的场景：

```c
im_spi_slv_listen_start(&slave, watermark_frames);
im_spi_slv_read_available(&slave, buf, capacity, &count);
im_spi_slv_listen_stop(&slave);
```

- `watermark_frames` 必须在 1 到 `HAL_SPI_SLV_FIFO_DEPTH` 之间。
- init 时必须选择 IRQ 模式并提供非 NULL callback。
- FIFO 达到 watermark 后产生 `IM_SPI_SLV_EVENT_RX_READY`。
- callback 应及时读取 FIFO，不能阻塞或长时间延迟。

### 中止与状态查询

| 接口 | 说明 |
| --- | --- |
| `im_spi_slv_abort()` | 中止 BUSY 或 LISTENING，发送 ABORTED 事件 |
| `im_spi_slv_get_state()` | 返回 RESET、READY、BUSY、LISTENING 等状态 |
| `im_spi_slv_get_last_status()` | 返回最近一次操作状态码 |
| `im_spi_slv_get_clock_info()` | 返回父时钟和有效模块时钟快照 |
| `im_spi_slv_get_progress()` | 返回软件 TX/RX 进度快照 |

常见状态：

| 状态 | 含义 |
| --- | --- |
| `IM_SPI_SLV_STATE_RESET` | 未初始化或已 deinit |
| `IM_SPI_SLV_STATE_READY` | 已初始化且空闲 |
| `IM_SPI_SLV_STATE_BUSY` | 固定长度传输进行中 |
| `IM_SPI_SLV_STATE_LISTENING` | 持续接收已启动 |
| `IM_SPI_SLV_STATE_ERROR` | 最近一次操作失败 |
| `IM_SPI_SLV_STATE_TIMEOUT` | 最近一次等待超时 |

常见事件：

| 事件 | 含义 |
| --- | --- |
| `IM_SPI_SLV_EVENT_TRANSFER_DONE` | RX-only 或全双工接收完成 |
| `IM_SPI_SLV_EVENT_TX_QUEUED` | TX 数据已全部交给 FIFO/DMA |
| `IM_SPI_SLV_EVENT_TRANSFER_ERROR` | HAL、FIFO、IRQ 或 DMA 错误 |
| `IM_SPI_SLV_EVENT_TRANSFER_TIMEOUT` | 等待超时 |
| `IM_SPI_SLV_EVENT_TRANSFER_ABORTED` | 传输被 abort |
| `IM_SPI_SLV_EVENT_RX_READY` | Listen FIFO 达到 watermark |

IRQ 和 DMA callback 运行在中断上下文，不能阻塞、休眠、等待锁或执行
耗时日志。`TX_QUEUED` 也不表示数据已经全部出现在总线上。

### 常见返回值

| 返回值 | 典型原因 |
| --- | --- |
| `IM_OK` | 操作成功 |
| `IM_ERR_INVALID_PARAM` | NULL、非法模式、帧数、watermark 或 DMA 对齐错误 |
| `IM_ERR_BUSY` | 已有传输或 Listen 正在运行 |
| `IM_ERR_NOT_READY` | 尚未 init、状态不正确或缺少 callback |
| `IM_ERR_UNSUPPORTED` | 非 IRQ 模式请求 Listen |
| `IM_ERR_TIMEOUT` | 主机未提供足够时钟或传输未完成 |
| `IM_ERR_IO` | FIFO、HAL 或 DMA 错误 |

## 常见问题

只有 `begin`，没有 `armed`：

- 检查 `CONFIG_MIDDLEWARE_SPI_SLV` 和 `CONFIG_DRIVER_SPI_SLV` 是否启用。
- 检查 SPI_SLV1 初始化和 `IRQ_SSLV1` 是否成功。

已经显示 `armed`，但随后超时：

- 检查四根信号线是否全部连接且没有接反。
- 检查 SPI1 是否实际产生 SCLK，PC01 软件片选是否拉低。
- 检查目标板是否选择了正确的 pinmux 配置。

只有一个方向校验失败：

- 检查 MOSI/DR 和 MISO/DT 是否接反。
- 检查主机与从机的 CPOL、CPHA、位宽和端序是否一致。

切换到其他板卡后失败：

- 修改根目录 defconfig 或通过 `menuconfig` 选择正确板卡。
- 同步修改 `main.c` 中的 SPI 实例、IRQ、软件片选 GPIO 和引脚。
- 确认新板卡的 SPI1/SPI_SLV1 pinmux 与接线表一致。

更完整的回归测试请参阅 `test/g32s10/module/ssi_slv/README.md`（`test/` 未包含在公开仓库中）。

## 返回默认应用

构建目录会缓存 `SDK_APP_DIR`。返回默认应用时重新配置：

```sh
tools/imde/bin/imde --no-preset -B build/spi_slv_example \
  -D SDK_APP_DIR= configure --fresh
tools/imde/bin/imde --no-preset -B build/spi_slv_example \
  build --no-configure
```
