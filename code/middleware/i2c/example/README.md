# I2C 中间件示例

[English](README.en.md) | 中文

本树内应用在 `I2C2` 上演示三条 I2C 中间件路径，目标为 7 位地址 `0x50` 的类 AT24Cxx EEPROM：

1. **目标探测**：注册 I2C 设备，并通过 `im_i2c_device_probe()` 验证目标应答。
2. **单消息写**：通过 `im_i2c_device_transfer()` 写入 16 位 EEPROM 内存地址和载荷。
3. **写-读传输**：在一个事务中写入 EEPROM 内存地址并读回载荷，保留 repeated START。

示例使用 HAL I2C 后端，并将总线注册、设备注册、传输加锁、超时处理和资源清理保留在中间件路径中。

## 板级配置

示例应用配置为：

- 控制器：`I2C2`
- SDA：`PC13`、`I2C2_SDA`、`FUNC2`
- SCL：`PC14`、`I2C2_SCK`、`FUNC2`
- EEPROM 地址：`0x50`
- 输入时钟：24 MHz
- 比特率：100 kHz 标准模式
- EEPROM 内存地址：16 位
- 控制台：UART0，115200 波特

BSP 对 `PC13` 和 `PC14` 保持默认的 `MSC1_D3`/`MSC1_D2` 分配。板级 pinmux 由板卡管理，因此用户运行示例前必须调整自己的板级 BSP 来路由所选 I2C 引脚。对于上述引脚，将 `PC13` 配置为 `I2C2_SDA`，将 `PC14` 配置为 `I2C2_SCK`，使用目标芯片包指定的功能号。如果板卡使用不同引脚，请同时更新示例 GPIO 配置和板级 BSP。

## 接线

按以下方式连接 EEPROM：

- EEPROM SDA 接 `PC13`
- EEPROM SCL 接 `PC14`
- EEPROM GND 接板卡 GND
- EEPROM `VCC` 接其支持的电源电压
- SDA 和 SCL 通过上拉电阻接板卡 I/O 电压
- 设置 EEPROM 地址引脚使其 7 位地址为 `0x50`（典型 AT24Cxx 将 A2/A1/A0 拉低）

示例从 EEPROM 内存地址 `0x0000` 开始写入 16 字节，然后读回。请勿对需要保留的 EEPROM 内容运行。

## 构建

在 SDK 工程根目录执行：

```sh
tools/imde/bin/imde use-defconfig code/middleware/i2c/example/i2c_example_defconfig
tools/imde/bin/imde -D SDK_APP_DIR=code/middleware/i2c/example configure
tools/imde/bin/imde build
```

defconfig 选择 `CONFIG_BOARD_G32S107_SK_FULL_8910=y`，启用 shell 和 I2C shell 命令，并前置：

```text
code/soc/g32s10/spl/g32s107ezqc-spl-sfcnand-800-250-uart0.bin
```

`SDK_APP_DIR` 选择本示例的 `main.c` 而非 `main/core_v1/main.c`。平台启动继续使用 `main/core_v1/init.c`。

完整烧录镜像为 `build/artifacts/spl_with_zero.bin`。`build/artifacts/g32s10_v1.bin` 仅包含应用载荷。

成功运行会打印类似：

```text
I2C MID example: begin bus=2 target=0x50 bitrate=100000
I2C MID example: probe succeeded
I2C MID example: single-message write
I2C MID example: write-read repeated-START transfer
I2C MID example: EEPROM write-read verify ok
I2C MID example: done
```

## 返回默认应用

构建目录会缓存 `SDK_APP_DIR`。返回默认应用前请清除选择：

```sh
tools/imde/bin/imde -D SDK_APP_DIR= configure
tools/imde/bin/imde build
```
