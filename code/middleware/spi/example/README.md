# SPI 中间件示例

[English](README.en.md) | 中文
## 示例功能

本示例演示如何通过与后端无关的 SPI 设备接口使用硬件 SPI。程序先将硬件 SPI 后端绑定并注册为总线 `1`，随后依次执行两笔 DMA 全双工传输：

1. **硬件片选传输**：板级启动流程已经将 CS 引脚配置为 SPI 复用功能。示例选择硬件片选 `0`，由 SPI 控制器自动控制片选电平。
2. **软件片选传输**：示例将 CS 引脚切换为普通 GPIO 输出，由中间件在传输开始前和传输结束、出错或超时时调用示例提供的回调控制片选。

两笔传输均发送并接收 4 KiB 数据，使用不同的数据模式并校验接收结果。收发缓冲区采用静态、DMA 对齐的存储，不占用任务栈空间。

应用最终只通过以下统一设备接口完成传输：

```c
im_spi_device_open();
im_spi_device_transfer();
im_spi_device_close();
```

平台代码负责绑定硬件 SPI 或 GPIO SPI 后端，并通过 `im_spi_bus_register()` 分配总线编号。应用通过 `im_spi_device_config_t::bus_id` 选择后端；当某个总线编号改为绑定其他后端时，应用的传输代码不需要改变。

硬件片选、软件片选和禁用片选是独立于后端的设备配置。软件片选通常更加灵活，可以使用任意合适的 GPIO，也便于连接多个从设备；当引脚支持控制器片选功能且自动时序已经满足要求时，可以使用硬件片选。

## 使用说明

### 测试环境

先检查“板级配置”里是否将下述引脚配置成对应功能，并检查spl。


| 项目 | 当前配置 |
| --- | --- |
| 调试串口 | `UART0`，115200 bps |
| SPI 控制器 | `SPI1` |
| 总线编号 | `1` |
| 传输模式 | DMA 全双工 |
| 传输长度 | 每笔 4096 字节 |
| SPI 模式 | 8 bit、Mode 0、MSB first；请求 100 kHz |
| 硬件 CS | CS0，高电平有效 |
| 软件 CS | `PC1`，高电平有效 |

以下为 G32S10 板级接线。示例采用 MOSI/MISO 回环校验，不需要外接 SPI 从机。运行前必须短接
**PC2（MOSI）和 PC3（MISO）**。PC0（CLK）、PC1（CS）可以接逻辑分析仪
观察波形，但不是完成回环测试的必要条件。

| 信号 | 引脚 | 连接 |
| --- | --- | --- |
| SPI1_CLK | PC0 | 可选接逻辑分析仪 |
| SPI1_CS / 软件 CS | PC1 | 可选接逻辑分析仪 |
| SPI1_DT（MOSI） | PC2 | 必须短接到 PC3 |
| SPI1_DR（MISO） | PC3 | 必须短接到 PC2 |

G32S10 示例板级配置将 PC0～PC3 配置为 SPI1 功能。
硬件 CS 阶段使用控制器产生的 CS0；软件 CS 阶段将 PC1 切换为 GPIO 输出，
由中间件在传输前后控制片选。

切换板卡或外设时，需要同步修改 `main/main.c` 中的控制器、IRQ、引脚和
片选配置，并确认板级 pinmux 以及 GPIO 引脚所有权与示例一致。

软件片选初始化后，CS 引脚仍保持 GPIO 模式。之后如果要重新使用硬件片选，应重新创建设备配置，并为 `im_spi_chip_select_hardware_config()` 提供能够将该引脚恢复为 SPI 复用功能的板级 `prepare` 回调：

```c
ret = im_spi_chip_select_hardware_config(&config.chip_select,
                                         APP_SPI_HARDWARE_CS_INDEX,
                                         APP_SPI_CS_ACTIVE_LEVEL,
                                         app_spi_cs_prepare,
                                         &app_spi_cs_context);
```

只有在 BSP 或其他平台代码已经把引脚配置为硬件 CS，并且之后没有执行过软件 CS 切换时，才可以把 `prepare` 和 `context` 都传为 `NULL`。

### 构建和运行

在 SDK 工程根目录执行。建议为示例使用独立构建目录，避免构建目录缓存
其他应用的 `SDK_APP_DIR`：

```sh
tools/imde/bin/imde use-defconfig code/middleware/spi/example/spi_example_defconfig

tools/imde/bin/imde --no-preset -B build/spi_example \
  -D SDK_APP_DIR=code/middleware/spi/example \
  configure --fresh

tools/imde/bin/imde --no-preset -B build/spi_example \
  build --no-configure
```

示例 defconfig 已启用 `CONFIG_DRIVER_SPI`、`CONFIG_DRIVER_DMA` 和
`CONFIG_MIDDLEWARE_SPI`。固件位于
`build/spi_example/artifacts/g32s10_v1.bin`，其中已经按当前配置前置 SPL。
通过板卡现有下载流程烧录后，打开 UART0（115200 bps）查看日志。

`SDK_APP_DIR` 会让构建系统使用本示例的 `main.c`，代替默认的 `main/core_v1/main.c`。平台启动代码仍然使用 `main/core_v1/init.c`。

### 运行结果

正常运行时，关键日志顺序如下：

```text
SPI MID example: begin
SPI MID example: hardware CS transfer begin
SPI MID example: hardware CS verify ok
SPI MID example: hardware CS transfer done
SPI MID example: software CS transfer begin
SPI MID example: software CS verify ok
SPI MID example: software CS transfer done
SPI MID example: done
```

看到最后的 `SPI MID example: done`，说明硬件 CS 和软件 CS 两笔 DMA
全双工传输均已完成，并且接收数据与发送数据一致。

### 常见问题

- `verify mismatch`：首先检查对应型号的两条数据线是否可靠短接，并确认探针没有
  接在错误引脚上。
- 传输失败或超时：确认没有其他驱动同时使用 SPI1，并检查板级 SPI1
  pinmux、时钟和 DMA 配置。
- 软件 CS 阶段失败：确认软件 CS 引脚没有被其他模块申请或占用。
- 配置时提示缺少 `CONFIG_MIDDLEWARE_SPI`：重新执行本示例的
  `use-defconfig`，不要在应用切换后的旧 `.config` 上继续构建。
- 没有日志：确认串口工具连接 UART0 且波特率为 115200。

### 恢复默认应用

构建目录会缓存 `SDK_APP_DIR`。使用同一个构建目录返回默认应用时，需要清除
该配置并重新构建：

```sh
tools/imde/bin/imde --no-preset -B build/spi_example \
  -D SDK_APP_DIR= configure --fresh
tools/imde/bin/imde --no-preset -B build/spi_example \
  build --no-configure
```

## API 说明

### 接口层次

SPI 中间件提供两组可以组合使用的接口：

| 接口层次 | 主要头文件 | 适用场景 |
| --- | --- | --- |
| 硬件 SPI 传输接口 | `im_spi.h` | 使用硬件 SPI，需要选择 Polling、IRQ 或 DMA 模式 |
| 统一总线和设备接口 | `im_spi_bus.h`、`im_spi_dev.h` | 希望应用传输代码不区分硬件 SPI 与 GPIO SPI 后端 |

硬件后端通过 `im_spi_bus_bind_hardware()` 接入统一总线。完成绑定和注册后，应用可以只使用 `im_spi_device_*` 接口。硬件总线的协议格式由绑定时传入的 `hal_config.frame_format` 决定，并在总线保持绑定期间固定不变，逻辑设备配置不会覆盖它；GPIO SPI 后端只支持标准 SPI 帧格式。

### 公共宏

| 宏 | 说明 |
| --- | --- |
| `IM_SPI_DEFAULT_TIMEOUT_MS` | timeout 参数为 `0` 时使用的默认超时时间，当前为 1000 ms |
| `IM_SPI_DMA_BUFFER_ALIGN` | DMA TX/RX 缓冲区要求的起始地址对齐值 |
| `IM_SPI_BUS_ID_INVALID` | 无效或尚未选择的总线编号 |
| `IM_SPI_BUS_REGISTRY_SIZE` | 静态总线注册表容量 |

### 传输模式

`im_spi_transfer_mode_t` 定义三种硬件 SPI 传输模式：

| 模式 | 推进方式 | `im_spi_start()` 返回时的含义 |
| --- | --- | --- |
| `IM_SPI_TRANSFER_POLLING` | 当前线程轮询并搬运 FIFO | 传输已经完成或失败 |
| `IM_SPI_TRANSFER_IRQ` | SPI TX/RX 水位中断读取 RX FIFO 并补充 TX FIFO | 传输已经成功启动，完成后由 callback 或 `im_spi_wait()` 获取结果 |
| `IM_SPI_TRANSFER_DMA` | TX/RX DMA 通道搬运数据 | 传输已经成功启动，完成后由 callback 或 `im_spi_wait()` 获取结果 |

默认模式为 Polling。IRQ 模式必须配置有效的 `irq_id`。DMA 要求 TX/RX 缓冲区都非空，且须满足 `IM_SPI_DMA_BUFFER_ALIGN` 对齐要求。

### 运行状态和事件

`im_spi_state_t` 表示硬件 SPI 中间件对象的运行状态：

| 状态 | 说明 |
| --- | --- |
| `IM_SPI_STATE_RESET` | 尚未初始化或已经反初始化 |
| `IM_SPI_STATE_READY` | 已初始化并且可以启动传输 |
| `IM_SPI_STATE_BUSY` | 当前有传输正在执行 |
| `IM_SPI_STATE_ERROR` | 最近一次操作或传输失败 |
| `IM_SPI_STATE_TIMEOUT` | 最近一次传输超时 |

`im_spi_callback_t` 可以收到以下事件：

| 事件 | 说明 |
| --- | --- |
| `IM_SPI_EVENT_TRANSFER_DONE` | 传输成功完成 |
| `IM_SPI_EVENT_TRANSFER_ERROR` | 传输发生错误 |
| `IM_SPI_EVENT_TRANSFER_TIMEOUT` | 等待传输完成时超时 |

IRQ 和 DMA 模式的 callback 可能运行在中断上下文，不能在其中阻塞、休眠或执行耗时操作。需要在线程中处理时，应在 callback 中投递事件。

### `im_spi_config_t`

调用 `im_spi_config_struct_init()` 后再修改所需字段：

| 字段 | 说明 |
| --- | --- |
| `hal_config` | SPI 实例、协议、时钟、帧宽、阈值、硬件片选等 HAL 配置 |
| `transfer_mode` | Polling、IRQ 或 DMA，默认 Polling |
| `timeout_ms` | `im_spi_start()` 在 Polling 模式下使用的超时时间 |
| `irq_id` | IRQ 模式使用的 SoC 中断编号 |
| `irq_name` | 可选中断注册名称，`NULL` 时使用中间件默认名称 |
| `chip_select` | 硬件、软件或禁用片选策略 |
| `dummy_data` | TX 缓冲区为 `NULL` 时发送的帧值 |
| `manage_dma_cache` | 是否由中间件维护 DMA 缓冲区缓存，默认开启 |
| `callback` | 可选传输事件回调 |
| `user_data` | 原样传给 callback 的应用上下文 |

初始化成功后，配置会复制到 `im_spi_t` 中。应用不应直接修改 `im_spi_t` 的内部运行字段。

### 传输描述 `im_spi_transfer_t`

```c
typedef struct {
    const void *tx_buffer;
    void *rx_buffer;
    size_t frame_count;
} im_spi_transfer_t;
```

- `frame_count` 表示帧数，不是字节数，必须大于 `0`。
- `tx_buffer` 为 `NULL` 时发送 `dummy_data`。
- `rx_buffer` 为 `NULL` 时丢弃接收数据。
- 两个缓冲区不能同时为 `NULL`。
- IRQ/DMA 异步传输完成前，缓冲区必须一直有效。
- DMA 要求两个缓冲区都非 `NULL`。

每帧在内存中的占用由 `bits_per_word` 决定：

| 帧宽 | 每帧内存占用 |
| --- | --- |
| 1 至 8 bit | 1 byte |
| 9 至 16 bit | 2 bytes |
| 17 至 32 bit | 4 bytes |

硬件 SPI HAL 实际支持的最小帧宽为 2 bit；统一设备配置允许的 1 bit 主要用于 GPIO SPI 后端。

### 硬件 SPI 接口

| 接口 | 说明 |
| --- | --- |
| `im_spi_config_struct_init()` | 填充硬件 SPI 中间件默认配置 |
| `im_spi_init()` | 初始化 HAL、所选 IRQ 资源和片选策略；DMA 通道按需申请 |
| `im_spi_set_clock()` | 在空闲状态修改串行时钟 |
| `im_spi_start()` | 按配置模式启动传输；Polling 会阻塞到结束，IRQ/DMA 启动后返回 |
| `im_spi_wait()` | 等待已经启动的 IRQ/DMA 传输完成，并负责超时收尾 |
| `im_spi_transfer()` | 同步便利接口；成功返回表示整笔传输已经结束 |
| `im_spi_deinit()` | 停止活动传输并释放 IRQ、DMA、HAL 等资源 |
| `im_spi_get_state()` | 获取当前运行状态 |
| `im_spi_get_last_status()` | 获取最近一次操作记录的状态码 |
| `im_spi_get_clock_info()` | 获取 HAL 保存的父时钟、模块时钟和计算出的 SCLK 快照 |
| `im_spi_bus_bind_hardware()` | 将硬件 SPI 中间件对象绑定为统一 SPI 总线后端 |

`im_spi_transfer()` 在 Polling 模式下直接执行轮询传输；在 IRQ/DMA 模式下等价于 `im_spi_start()` 后调用 `im_spi_wait()`。

### 片选接口

| 接口 | 说明 |
| --- | --- |
| `im_spi_chip_select_config_struct_init()` | 将通用片选策略初始化为禁用状态 |
| `im_spi_chip_select_hardware_config()` | 配置控制器硬件片选 |
| `im_spi_chip_select_software_config()` | 配置回调驱动的软件片选 |
| `im_spi_chip_select_disable()` | 禁用中间件片选控制 |
| `im_spi_hardware_cs_config()` | 在 `im_spi_config_t` 中配置硬件片选并同步 HAL 字段 |
| `im_spi_software_cs_config()` | 在 `im_spi_config_t` 中配置软件片选，并将 HAL 片选策略设为 NONE |
| `im_spi_cs_disable()` | 将 `im_spi_config_t` 中的片选策略设为 NONE |

`prepare` 回调负责板级 pinmux 或 GPIO 方向准备，`control` 回调只负责软件 CS 的有效和无效电平。中间件不保存具体 GPIO 端口和 pin mask，也不申请或释放平台拥有的引脚。

### 统一总线接口

| 接口 | 说明 |
| --- | --- |
| `im_spi_bus_struct_init()` | 清空通用总线对象 |
| `im_spi_bus_bind()` | 将操作表和后端上下文绑定到通用总线 |
| `im_spi_bus_configure()` | 把逻辑设备配置应用到后端 |
| `im_spi_bus_init()` | 初始化已经绑定的后端 |
| `im_spi_bus_transfer()` | 通过后端执行一笔同步传输 |
| `im_spi_bus_deinit()` | 反初始化后端 |

普通应用通常不直接调用上述 configure/init/transfer/deinit 接口，而是通过设备接口完成这些步骤。

### 统一设备接口

| 接口 | 说明 |
| --- | --- |
| `im_spi_device_struct_init()` | 初始化设备句柄 |
| `im_spi_device_config_struct_init()` | 填充与后端无关的设备默认配置 |
| `im_spi_bus_register()` | 将已经绑定的总线注册到指定总线编号 |
| `im_spi_bus_unregister()` | 注销空闲总线 |
| `im_spi_device_open()` | 根据 `bus_id` 找到后端，配置并初始化设备 |
| `im_spi_device_transfer()` | 通过已经打开的设备执行同步传输 |
| `im_spi_device_close()` | 反初始化后端并释放该总线的占用状态 |

统一设备接口当前限制同一条已注册总线同时只能打开一个逻辑设备。应用应按以下顺序使用：

```text
绑定后端 -> 注册总线 -> 初始化设备配置 -> 打开设备
        -> 执行一笔或多笔传输 -> 关闭设备 -> 注销总线
```
