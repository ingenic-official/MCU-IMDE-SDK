# GPIO 模拟 SPI 示例

## 示例功能

本示例演示如何通过 GPIO 模拟 SPI 主机，并通过统一 SPI 设备接口完成传输。程序将 GPIO SPI 后端注册为总线 `10`，执行一笔 8 bit、SPI Mode 0 的全双工传输，然后校验接收数据。

正式传输前，示例还会先把 MOSI 拉低和拉高，读取 MISO 电平，用于检查
PC2 与 PC3 的回环线是否接通。随后发送 64 帧数据（共 64 字节），串行时钟
目标为 100 kHz，使用 PC1 作为低有效软件 CS。

对应用层而言，GPIO SPI 与硬件 SPI 使用相同的设备接口：

```c
im_spi_device_open();
im_spi_device_transfer();
im_spi_device_close();
```

具体使用哪一种实现由 `im_spi_device_config_t::bus_id` 对应的已注册后端决定，传输代码不需要了解底层是硬件控制器还是 GPIO 模拟。

## 使用说明

### 测试环境

先检查板级配置里是否将下述引脚配置成对应功能，并检查spl。


| 项目 | 当前配置 |
| --- | --- |
| 目标板卡 | `G32S107_SK_FULL_8910` |
| 调试串口 | `UART0`，115200 bps |
| GPIO SPI | 启用 |
| 硬件 SPI 驱动 | 关闭 |
| 总线编号 | `10` |
| 传输参数 | 8 bit、64 帧、100 kHz、Mode 0 |
| 软件 CS | `PC1`，低电平有效 |

### 接线

当前板卡的默认引脚映射如下：

| 信号 | 引脚 |
| --- | --- |
| CLK | PC0 |
| 软件 CS | PC1 |
| MOSI | PC2 |
| MISO | PC3 |

运行前需要将 **PC2（MOSI）与 PC3（MISO）直接短接**。CS 和 CLK 可以连接逻辑分析仪观察，但回环校验本身不要求连接到其他设备。

示例运行时申请 PC0 至 PC3，并临时切换为 GPIO 功能；完成传输或发生错误后，
会恢复各引脚原有功能并释放申请。当前 defconfig 关闭了
`CONFIG_DRIVER_SPI`，因此板级 pinmux 不会预先保留 PC0～PC3。不要在该示例中
同时启用硬件 SPI 驱动，除非已经调整板级引脚所有权，否则应用申请这些引脚
时可能得到 `IM_ERR_BUSY`。

在其他板卡上运行时，需要同时修改 `main/main.c` 中的引脚定义，并确认这些
引脚没有被 BSP 或其他驱动占用。

### 构建和运行

在 SDK 工程根目录执行。建议使用独立构建目录，避免构建目录缓存其他应用的
`SDK_APP_DIR`：

```sh
tools/imde/bin/imde use-defconfig code/middleware/spi/example/gpio_spi/gpio_spi_example_defconfig

tools/imde/bin/imde --no-preset -B build/gpio_spi_example \
  -D SDK_APP_DIR=code/middleware/spi/example/gpio_spi \
  configure --fresh

tools/imde/bin/imde --no-preset -B build/gpio_spi_example \
  build --no-configure
```

示例需要以下配置：

```text
CONFIG_DRIVER_GPIO_SPI=y
CONFIG_MIDDLEWARE_SPI=y
# CONFIG_DRIVER_SPI is not set
```

固件位于 `build/gpio_spi_example/artifacts/g32s10_v1.bin`，其中已经按当前
配置前置 SPL。通过板卡现有下载流程烧录后，打开 UART0（115200 bps）查看日志。

### 运行结果

正常运行时可以看到以下关键日志：

```text
GPIO SPI example: begin, connect PC2(MOSI) to PC3(MISO)
GPIO SPI example: wire check MOSI=0 -> MISO=0, MOSI=1 -> MISO=1
GPIO SPI example: transfer returned ret=0
GPIO SPI example: signal levels CLK=0(0) CS=1(0) MOSI=0(0) MISO=0(0)
GPIO SPI example: verify ok, frames=64
```

其中 `signal levels` 各字段依次表示引脚电平和 GPIO 读取返回值，括号内为
`0` 表示读取成功。判定测试通过的核心条件是：

- 回环线检查输出 `MOSI=0 -> MISO=0, MOSI=1 -> MISO=1`。
- 传输接口返回 `ret=0`。
- 最终输出 `verify ok, frames=64`。

### 常见问题

- 输出 `PC2-PC3 loopback wire does not follow`：检查 PC2 与 PC3 是否短接，
  以及短接线是否接触可靠。
- 引脚申请失败或出现 `IM_ERR_BUSY`：检查是否有其他驱动占用 PC0～PC3，
  尤其是是否误启用了 `CONFIG_DRIVER_SPI`。
- `verify mismatch`：检查回环线、时钟和 MOSI 波形；GPIO SPI 的名义
  时钟会受 GPIO 操作和中断开销影响，必要时降低 `clock_hz`。
- 配置时提示缺少 `CONFIG_DRIVER_GPIO_SPI` 或 `CONFIG_MIDDLEWARE_SPI`：
  重新执行本示例的 `use-defconfig`。
- 没有日志：确认串口工具连接 UART0 且波特率为 115200。

### 恢复默认应用

构建目录会缓存 `SDK_APP_DIR`。使用同一个构建目录返回默认应用时，需要清除
该配置并重新构建：

```sh
tools/imde/bin/imde --no-preset -B build/gpio_spi_example \
  -D SDK_APP_DIR= configure --fresh
tools/imde/bin/imde --no-preset -B build/gpio_spi_example \
  build --no-configure
```

## API 说明

### 接口层次

GPIO SPI 分为驱动和中间件适配两层：

| 层次 | 头文件 | 职责 |
| --- | --- | --- |
| GPIO SPI 驱动 | `im_gpio_spi.h` | GPIO 引脚、SPI 时序、帧收发、超时和运行状态 |
| SPI 中间件适配 | `im_gpio_spi_bus.h` | 把 GPIO SPI 接入统一 SPI 总线，并在传输前后管理软件片选 |
| 统一设备接口 | `im_spi_dev.h` | 根据总线编号打开设备并执行与后端无关的同步传输 |

底层 GPIO SPI 驱动不依赖 SPI 中间件，也不控制片选。直接使用底层驱动时，调用方需要自行在传输前后控制 CS；通过 `im_gpio_spi_bus_bind()` 接入中间件后，软件 CS 由通用片选回调管理。

### 公共宏

| 宏 | 说明 |
| --- | --- |
| `IM_GPIO_SPI_DEFAULT_CLOCK_HZ` | 默认名义串行时钟，当前为 100 kHz |
| `IM_GPIO_SPI_MAX_CLOCK_HZ` | 微秒延时后端可表示的最高名义时钟，当前为 500 kHz |
| `IM_GPIO_SPI_BITS_PER_WORD_MIN` | 最小帧宽，当前为 1 bit |
| `IM_GPIO_SPI_BITS_PER_WORD_MAX` | 最大帧宽，当前为 32 bit |

GPIO 翻转、函数调用和中断都会引入额外开销，因此配置值表示目标名义时钟，不保证引脚波形能够精确达到该频率。

### `im_gpio_spi_t`

`im_gpio_spi_t` 同时保存用户配置和驱动运行状态。调用 `im_gpio_spi_struct_init()` 后，用户可以配置：

| 字段 | 说明 |
| --- | --- |
| `clock` | 必需的 CLK GPIO 端口和单引脚 mask |
| `mosi` | 可选 MOSI；端口为 `NULL` 且 mask 为 `0` 表示不使用 |
| `miso` | 可选 MISO；端口为 `NULL` 且 mask 为 `0` 表示不使用 |
| `clock_hz` | 名义串行时钟 |
| `bits_per_word` | 每帧位数，范围 1 至 32 |
| `clock_polarity` | 时钟空闲极性 |
| `clock_phase` | 第一边沿或第二边沿采样 |
| `tx_bit_order` | 发送 MSB first 或 LSB first |
| `rx_bit_order` | 接收 MSB first 或 LSB first |
| `dummy_data` | TX 缓冲区为 `NULL` 时发送的帧值 |

`half_period_us`、`is_initialized` 和 `is_busy` 是驱动内部状态，应用不应直接修改。

CLK 必须配置；MOSI 和 MISO 可以分别省略，但不能同时省略。三个信号不能使用同一个 GPIO 引脚。

### 底层传输描述

```c
typedef struct {
    const void *tx_buffer;
    void *rx_buffer;
    size_t frame_count;
} im_gpio_spi_transfer_t;
```

- `frame_count` 是帧数，必须大于 `0`。
- `tx_buffer` 为 `NULL` 时发送 `im_gpio_spi_t::dummy_data`。
- `rx_buffer` 为 `NULL` 时丢弃接收帧。
- 两个缓冲区不能同时为 `NULL`。
- 配置了 TX 缓冲区时必须提供 MOSI；配置了 RX 缓冲区时必须提供 MISO。

每帧占用 1、2 或 4 byte，分别对应 1 至 8 bit、9 至 16 bit、17 至 32 bit 帧宽。

### GPIO SPI 驱动接口

| 接口 | 说明 |
| --- | --- |
| `im_gpio_spi_struct_init()` | 清空句柄并填充 100 kHz、8 bit、Mode 0、MSB first 等默认值 |
| `im_gpio_spi_init()` | 校验配置和引脚所有权，设置 GPIO 方向及空闲电平 |
| `im_gpio_spi_master_transfer()` | 同步生成时钟并完成一笔传输，`timeout_ms` 必须非 `0` |
| `im_gpio_spi_deinit()` | 将 CLK 和 MOSI 恢复到空闲电平并清除运行状态 |

驱动不会 request、release 或修改引脚 pinmux。BSP 或应用必须在初始化前把所有使用的引脚申请并配置为 GPIO 功能。重复初始化会返回 `IM_ERR_BUSY`；传输期间再次调用会返回 `IM_ERR_BUSY`。

直接使用底层接口的基本顺序如下：

```c
im_gpio_spi_t gpio_spi;
im_gpio_spi_transfer_t transfer;

im_gpio_spi_struct_init(&gpio_spi);
gpio_spi.clock.gpiox = GPIOC;
gpio_spi.clock.pin_mask = GPIO_PIN_0;
gpio_spi.mosi.gpiox = GPIOC;
gpio_spi.mosi.pin_mask = GPIO_PIN_2;
gpio_spi.miso.gpiox = GPIOC;
gpio_spi.miso.pin_mask = GPIO_PIN_3;

ret = im_gpio_spi_init(&gpio_spi);
if (ret == IM_OK) {
    /* 调用方在这里拉有效 CS。 */
    ret = im_gpio_spi_master_transfer(&gpio_spi, &transfer, 1000U);
    /* 调用方在这里释放 CS。 */
}
(void)im_gpio_spi_deinit(&gpio_spi);
```

### 中间件适配接口

```c
error_code_t im_gpio_spi_bus_bind(im_spi_bus_t *bus,
                                  im_gpio_spi_bus_t *gpio_bus,
                                  im_gpio_spi_t *gpio_spi);
```

该接口把已经填写引脚信息的 `im_gpio_spi_t` 绑定到通用 `im_spi_bus_t`。三个对象都由调用方提供存储，并且在总线使用期间必须保持有效。

绑定后按以下顺序使用统一设备接口：

```c
im_gpio_spi_struct_init(&gpio_spi);
/* 填写 CLK、MOSI、MISO。 */

im_spi_bus_struct_init(&bus);
ret = im_gpio_spi_bus_bind(&bus, &gpio_bus, &gpio_spi);
if (ret == IM_OK) {
    ret = im_spi_bus_register(APP_GPIO_SPI_BUS_ID, &bus);
}

im_spi_device_config_struct_init(&device_config);
device_config.bus_id = APP_GPIO_SPI_BUS_ID;
device_config.clock_hz = 100000U;
device_config.bits_per_word = 8U;
ret = im_spi_chip_select_software_config(&device_config.chip_select,
                                         IM_SPI_CS_ACTIVE_LOW,
                                         app_cs_prepare,
                                         app_cs_control,
                                         &app_cs_context);

im_spi_device_struct_init(&device);
if (ret == IM_OK) {
    ret = im_spi_device_open(&device, &device_config);
}
if (ret == IM_OK) {
    ret = im_spi_device_transfer(&device, &transfer, 1000U);
}
(void)im_spi_device_close(&device);
(void)im_spi_bus_unregister(APP_GPIO_SPI_BUS_ID);
```

GPIO SPI 后端不支持控制器硬件片选。设备配置选择 `IM_SPI_CS_MODE_HARDWARE` 时会返回 `IM_ERR_UNSUPPORTED`；应使用软件片选或禁用中间件片选控制。

统一设备接口的详细说明见上一级 SPI 示例目录中的 `README.md`。
