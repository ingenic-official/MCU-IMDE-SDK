# G32S103 Gimbal Board BSP

English | [中文](README.md)
Corresponds to schematic `hardware/G32S103_PD_GIMBAL_V1_0_20261014A.pdf` (Rev 1.0, 2026-10-14), chip G32S103CZQ7, QFN68 package. SoC pin descriptions are in `tools/imde/pinmux/g32s10/g32s103-qfn68.impx`.

## Board connections

| Function | Pin | Schematic net | Description |
| --- | --- | --- | --- |
| Power latch | PB21 | VSYS_CTL_PB21 | High enables Q2, pulls Q1 PMOS gate low, and maintains VSYS |
| Power button | PB22 | SW_CHECK_PB22 | R20 47K pull-up to 3V3; low when pressed |
| Battery voltage | PC15 | ADC_BAT_PC15 | VSYS divided by R16/R19 1M, ADC15, ratio 1:2 |
| Red LED | PC01 | BAT_UV_PC01 | Through R26 1K; high lights it |
| Green LED | PC00 | FACE_CHECK_PC00 | Through R27 1K; high lights it |
| Camera power | PA00 | CAM_PWR_PA00 | U8 ETA5055 EN; high enables; 100K pull-down |
| Camera PWDN | PA01 | CIM1_PD | High powers down; 100K pull-down |
| DVP data | PA02–PA09 | CIM1_D0–D7 | function 3 |
| DVP clock/sync | PA10–PA13 | CIM1_MCLK/PCLK/HSYNC/VSYNC | function 3 |
| Camera SCCB | PB24/PB25 | CIM1_SDA/SCK | Hardware I2C1, 4.7K pull-up to VCC_2V8 |
| Stepper motor | PB16–PB19 | PWM0–PWM3 | function 2, ULN2802 1B–4B |
| SPI NOR | PB00–PB05 | SFC_CLK/CE/D0–D3 | ZB25VQ128DSJG, 16 MiB |
| Boot selection | PB07 | BOOT_SEL1 | Board R1 100K/NC, internal pull-down, SFC boot |
| Debug serial | PD08/PD09 | UART0_RXD/TXD | 115200, 8N1 |

The charging status LEDs (BAT_CHG/BAT_FULL) are driven directly by the charger chip, not through the SoC.

## Power latch (important)

After the button is released, Q1 PMOS gate is pulled high by R18 and turns off; only PB21 outputting high can maintain power. `board_pinmux.c` configures PB21 as output high at startup, so the BSP must execute `bsp_pinmux_init()` as early as possible; `board_power_hold_enable()` is used to reassert the latch later.

## SPL

The SPL for this board is `code/soc/g32s10/spl/g32s103czq7-spl-sfcnor-800M-200M-uart0.bin` (CPU 800 MHz / PSRAM 200 MHz, SPI NOR, UART0). Note that it differs from the S103 SK_SLT `800M-250M` SPL and cannot be interchanged.

## Camera

CON1 is a 20-pin FPC with only 8-bit DVP, I2C, MCLK, and PWDN; it has no sensor reset. The BSP uses the CIM/ISP instance number as the camera index, so the only valid index on this board is `BOARD_CAMERA_INDEX_CIM1` (1); index 0 (CIM0) has no connector and calls return `IM_ERR_INVALID_PARAM`.

`board_camera_configure()` describes only the board ports (I2C1 address 0x21 + CIM1_PD + 24 MHz MCLK); sensor ops are selected by `board_camera_get_sensor_ops()` according to configuration, so the application does not need to know the specific model. The board module is GC032A; the corresponding driver is `code/devices/camera/gc032a/sensor_gc032a.c`, the multi-instance interface is `gc032a_dvp_get_sensor_ops()`, and the capture verification example is in `code/middleware/camera/example` (`camera_example_gc032a_defconfig`, `gc032a_YUV422_640_480_DVP_ISP1.c`).

## Stepper motor

`board_motor_get_port_config()` provides the PWM routing:

- phase A = group 0 P (PWM0/PB16)
- phase B = group 0 N (PWM1/PB17)
- phase C = group 1 P (PWM2/PB18)
- phase D = group 1 N (PWM3/PB19)

`app/app_smart_track` obtains this routing through `board_motor_get_port_config()` on this board instead of using group 3/4 from the test carrier board.

## Build

```sh
cd <SDK root>

tools/imde/bin/imde use-defconfig \
    app/config/smart_track_product_defconfig
tools/imde/bin/imde -D SDK_APP_DIR=<app directory> configure
tools/imde/bin/imde build
```

If `SDK_APP_DIR` is not supplied, only `code/` is built; the BSP itself also participates in the build and can be used to validate the BSP. Flash `build/artifacts/spl_with_zero.bin` (bare `g32s10_v1.bin` has no SPL and will not boot).
