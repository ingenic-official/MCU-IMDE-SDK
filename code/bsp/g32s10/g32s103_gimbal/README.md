# G32S103 gimbal 云台板 BSP

[English](README.en.md) | 中文
对应原理图 `hardware/G32S103_PD_GIMBAL_V1_0_20261014A.pdf`（Rev 1.0，
2026-10-14），芯片 G32S103CZQ7，QFN68 封装。SoC 引脚描述见
`tools/imde/pinmux/g32s10/g32s103-qfn68.impx`。

## 板级连接

| 功能 | 引脚 | 原理图网络 | 说明 |
| --- | --- | --- | --- |
| 电源锁存 | PB21 | VSYS_CTL_PB21 | 高电平使能 Q2，拉低 Q1 PMOS 栅极，维持 VSYS |
| 电源按键 | PB22 | SW_CHECK_PB22 | R20 47K 上拉到 3V3，按下为低 |
| 电池电压 | PC15 | ADC_BAT_PC15 | VSYS 经 R16/R19 1M 分压，ADC15，比例 1:2 |
| 红 LED | PC01 | BAT_UV_PC01 | 经 R26 1K，高电平点亮 |
| 绿 LED | PC00 | FACE_CHECK_PC00 | 经 R27 1K，高电平点亮 |
| 摄像头电源 | PA00 | CAM_PWR_PA00 | U8 ETA5055 EN，高电平使能，100K 下拉 |
| 摄像头 PWDN | PA01 | CIM1_PD | 高电平掉电，100K 下拉 |
| DVP 数据 | PA02–PA09 | CIM1_D0–D7 | function 3 |
| DVP 时钟/同步 | PA10–PA13 | CIM1_MCLK/PCLK/HSYNC/VSYNC | function 3 |
| 摄像头 SCCB | PB24/PB25 | CIM1_SDA/SCK | 硬件 I2C1，4.7K 上拉到 VCC_2V8 |
| 步进电机 | PB16–PB19 | PWM0–PWM3 | function 2，ULN2802 1B–4B |
| SPI NOR | PB00–PB05 | SFC_CLK/CE/D0–D3 | ZB25VQ128DSJG，16 MiB |
| 启动选择 | PB07 | BOOT_SEL1 | 板上 R1 100K/NC，内部下拉，SFC 启动 |
| 调试串口 | PD08/PD09 | UART0_RXD/TXD | 115200，8N1 |

充电状态 LED（BAT_CHG/BAT_FULL）由充电芯片直接驱动，不经过 SoC。

## 电源锁存（重要）

按键松开后，Q1 PMOS 栅极会被 R18 拉高而关断，只有 PB21 输出高电平才能
维持供电。`board_pinmux.c` 在启动时直接把 PB21 配成输出高，因此 BSP 必须
尽早执行 `bsp_pinmux_init()`；`board_power_hold_enable()` 用于之后重新
拉高锁存。

## SPL

本板的 SPL 是 `code/soc/g32s10/spl/g32s103czq7-spl-sfcnor-800M-200M-uart0.bin`
（CPU 800 MHz / PSRAM 200 MHz，SPI NOR，UART0）。注意它与 S103 SK_SLT 的
`800M-250M` SPL 不同，不能混用。

## 摄像头

CON1 是 20-pin FPC，只有 8-bit DVP、I2C、MCLK 和 PWDN，没有 sensor reset。
BSP 以 CIM/ISP 实例号作为 camera index，因此本板唯一合法索引是
`BOARD_CAMERA_INDEX_CIM1`（1）；索引 0（CIM0）没有插座，调用会返回
`IM_ERR_INVALID_PARAM`。

`board_camera_configure()` 只描述板级端口（I2C1 地址 0x21 + CIM1_PD +
24 MHz MCLK）；传感器 ops 由 `board_camera_get_sensor_ops()` 按配置选型，
应用不必知道具体型号。
本板模组为 GC032A，对应的驱动是
`code/devices/camera/gc032a/sensor_gc032a.c`，多实例接口为
`gc032a_dvp_get_sensor_ops()`；采集验证例程见
`code/middleware/camera/example`（`camera_example_gc032a_defconfig`，
`gc032a_YUV422_640_480_DVP_ISP1.c`）。

## 步进电机

`board_motor_get_port_config()` 给出 PWM 路由：

- phase A = group 0 P（PWM0/PB16）
- phase B = group 0 N（PWM1/PB17）
- phase C = group 1 P（PWM2/PB18）
- phase D = group 1 N（PWM3/PB19）

`app/app_smart_track` 在本板上通过 `board_motor_get_port_config()` 取这份
路由，不再使用测试载板的 group 3/4。

## 构建

```sh
cd <SDK 根目录>

tools/imde/bin/imde use-defconfig \
    app/config/smart_track_product_defconfig
tools/imde/bin/imde -D SDK_APP_DIR=<应用目录> configure
tools/imde/bin/imde build
```

`SDK_APP_DIR` 不传时只编译 `code/`，BSP 本身也会参与编译，可用于验证 BSP。
烧录用 `build/artifacts/spl_with_zero.bin`（裸 `g32s10_v1.bin` 没有 SPL，
板子起不来）。
